#include <limits.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "moonbit.h"
#include "quickjs.h"

typedef struct moonbit_quickjs_host_callback moonbit_quickjs_host_callback_t;

typedef struct {
  JSRuntime *runtime;
} moonbit_quickjs_runtime_t;

typedef struct {
  JSContext *context;
  moonbit_quickjs_runtime_t *runtime_owner;
  moonbit_quickjs_host_callback_t *host_callbacks;
  int32_t host_callback_count;
  int32_t host_callback_capacity;
} moonbit_quickjs_context_t;

typedef struct {
  JSValue value;
  moonbit_quickjs_runtime_t *runtime_owner;
} moonbit_quickjs_value_t;

typedef void *moonbit_quickjs_host_handler_t;

typedef moonbit_bytes_t (*moonbit_quickjs_host_dispatch_fn)(
  moonbit_quickjs_host_handler_t handler,
  moonbit_bytes_t name,
  moonbit_bytes_t args_json
);

typedef struct moonbit_quickjs_host_callback {
  char *name;
  moonbit_quickjs_host_dispatch_fn dispatch;
  moonbit_quickjs_host_handler_t handler;
} moonbit_quickjs_host_callback_t;

static JSRuntime *moonbit_quickjs_require_runtime(
  moonbit_quickjs_runtime_t *runtime
) {
  if (runtime == NULL || runtime->runtime == NULL) {
    abort();
  }
  return runtime->runtime;
}

static JSContext *moonbit_quickjs_require_context(
  moonbit_quickjs_context_t *context
) {
  if (context == NULL || context->context == NULL) {
    abort();
  }
  return context->context;
}

static moonbit_quickjs_runtime_t *moonbit_quickjs_require_runtime_owner(
  moonbit_quickjs_value_t *value
) {
  if (value == NULL || value->runtime_owner == NULL) {
    abort();
  }
  return value->runtime_owner;
}

static JSValueConst moonbit_quickjs_require_value(
  moonbit_quickjs_value_t *value
) {
  if (value == NULL) {
    abort();
  }
  return value->value;
}

static moonbit_bytes_t moonbit_quickjs_copy_cstring_len(
  const char *str,
  size_t len
) {
  moonbit_bytes_t bytes;

  if (len > (size_t)(INT32_MAX - 1)) {
    abort();
  }

  bytes = moonbit_make_bytes_raw((int32_t)(len + 1));
  if (len != 0) {
    memcpy(bytes, str, len);
  }
  bytes[len] = '\0';
  return bytes;
}

static moonbit_bytes_t moonbit_quickjs_value_to_bytes(
  JSContext *context,
  JSValueConst value
) {
  const char *text;
  size_t len = 0;
  moonbit_bytes_t bytes;

  text = JS_ToCStringLen2(context, &len, value, 0);
  if (text == NULL) {
    return moonbit_quickjs_copy_cstring_len("", 0);
  }

  bytes = moonbit_quickjs_copy_cstring_len(text, len);
  JS_FreeCString(context, text);
  return bytes;
}

static char *moonbit_quickjs_copy_cstring(const char *text) {
  size_t len;
  char *copy;

  if (text == NULL) {
    return NULL;
  }
  len = strlen(text);
  copy = malloc(len + 1);
  if (copy == NULL) {
    return NULL;
  }
  memcpy(copy, text, len + 1);
  return copy;
}

static void moonbit_quickjs_host_callback_release(
  moonbit_quickjs_host_callback_t *entry
) {
  if (entry == NULL) {
    return;
  }
  free(entry->name);
  if (entry->handler != NULL) {
    moonbit_decref(entry->handler);
  }
  memset(entry, 0, sizeof(*entry));
}

static JSValue moonbit_quickjs_host_args_to_json(
  JSContext *context,
  int argc,
  JSValueConst *argv
) {
  JSValue array = JS_NewArray(context);
  int index;

  if (JS_IsException(array)) {
    return array;
  }
  for (index = 0; index < argc; index++) {
    JSValue item = JS_DupValue(context, argv[index]);
    int status = JS_SetPropertyUint32(context, array, (uint32_t)index, item);
    if (status < 0) {
      JS_FreeValue(context, item);
      JS_FreeValue(context, array);
      return JS_EXCEPTION;
    }
  }
  JSValue result = JS_JSONStringify(context, array, JS_UNDEFINED, JS_UNDEFINED);
  JS_FreeValue(context, array);
  return result;
}

static JSValue moonbit_quickjs_set_global_path(
  JSContext *context,
  const char *path,
  JSValue func
) {
  char *copy = moonbit_quickjs_copy_cstring(path);
  JSValue target;
  char *cursor;

  if (copy == NULL) {
    return JS_ThrowOutOfMemory(context);
  }
  target = JS_GetGlobalObject(context);
  cursor = copy;

  for (;;) {
    char *dot = strchr(cursor, '.');
    if (dot != NULL) {
      *dot = '\0';
    }
    if (*cursor == '\0') {
      free(copy);
      JS_FreeValue(context, target);
      return JS_ThrowTypeError(context, "invalid host callback name");
    }

    if (dot == NULL) {
      int status = JS_SetPropertyStr(context, target, cursor, JS_DupValue(context, func));
      free(copy);
      JS_FreeValue(context, target);
      if (status < 0) {
        return JS_EXCEPTION;
      }
      return JS_UNDEFINED;
    }

    JSValue next = JS_GetPropertyStr(context, target, cursor);
    if (JS_IsException(next)) {
      free(copy);
      JS_FreeValue(context, target);
      return next;
    }
    if (JS_IsUndefined(next) || JS_IsNull(next)) {
      JS_FreeValue(context, next);
      next = JS_NewObject(context);
      if (JS_IsException(next)) {
        free(copy);
        JS_FreeValue(context, target);
        return next;
      }
      int status = JS_SetPropertyStr(context, target, cursor, JS_DupValue(context, next));
      if (status < 0) {
        JS_FreeValue(context, next);
        free(copy);
        JS_FreeValue(context, target);
        return JS_EXCEPTION;
      }
    } else if (!JS_IsObject(next)) {
      JS_FreeValue(context, next);
      free(copy);
      JS_FreeValue(context, target);
      return JS_ThrowTypeError(context, "host callback path is not an object");
    }

    JS_FreeValue(context, target);
    target = next;
    cursor = dot + 1;
  }
}

static JSValue moonbit_quickjs_host_call(
  JSContext *context,
  JSValueConst this_val,
  int argc,
  JSValueConst *argv,
  int magic
) {
  moonbit_quickjs_context_t *wrapper;
  moonbit_quickjs_host_callback_t *entry;
  JSValue args_value;
  const char *args_text;
  const char *result_text;
  moonbit_bytes_t args_json;
  moonbit_bytes_t name;
  moonbit_bytes_t result;

  (void)this_val;
  wrapper = JS_GetContextOpaque(context);
  if (wrapper == NULL || magic < 0 || magic >= wrapper->host_callback_count) {
    return JS_ThrowTypeError(context, "host callback is not registered");
  }
  entry = &wrapper->host_callbacks[magic];
  if (entry->dispatch == NULL || entry->handler == NULL || entry->name == NULL) {
    return JS_ThrowTypeError(context, "host callback is not registered");
  }

  args_value = moonbit_quickjs_host_args_to_json(context, argc, argv);
  if (JS_IsException(args_value)) {
    return args_value;
  }
  args_text = JS_ToCString(context, args_value);
  if (args_text == NULL) {
    JS_FreeValue(context, args_value);
    return JS_EXCEPTION;
  }
  args_json = moonbit_quickjs_copy_cstring_len(args_text, strlen(args_text));
  JS_FreeCString(context, args_text);
  JS_FreeValue(context, args_value);

  name = moonbit_quickjs_copy_cstring_len(entry->name, strlen(entry->name));
  result = entry->dispatch(entry->handler, name, args_json);
  result_text = (const char *)result;
  if (result_text == NULL) {
    return JS_ThrowTypeError(context, "host callback returned no result");
  }
  return JS_ParseJSON(context, result_text, strlen(result_text), "<host-callback>");
}

static void moonbit_quickjs_runtime_finalize(void *self) {
  moonbit_quickjs_runtime_t *runtime = self;

  if (runtime->runtime != NULL) {
    JS_FreeRuntime(runtime->runtime);
    runtime->runtime = NULL;
  }
}

static void moonbit_quickjs_context_finalize(void *self) {
  moonbit_quickjs_context_t *context = self;
  int32_t index;

  for (index = 0; index < context->host_callback_count; index++) {
    moonbit_quickjs_host_callback_release(&context->host_callbacks[index]);
  }
  free(context->host_callbacks);
  context->host_callbacks = NULL;
  context->host_callback_count = 0;
  context->host_callback_capacity = 0;

  if (context->context != NULL && context->runtime_owner != NULL &&
      context->runtime_owner->runtime != NULL) {
    JS_SetContextOpaque(context->context, NULL);
    JS_FreeContext(context->context);
  }
  context->context = NULL;
  if (context->runtime_owner != NULL) {
    moonbit_decref(context->runtime_owner);
    context->runtime_owner = NULL;
  }
}

static void moonbit_quickjs_value_finalize(void *self) {
  moonbit_quickjs_value_t *value = self;

  if (value->runtime_owner != NULL && value->runtime_owner->runtime != NULL) {
    JS_FreeValueRT(value->runtime_owner->runtime, value->value);
  }
  value->value = JS_UNDEFINED;
  if (value->runtime_owner != NULL) {
    moonbit_decref(value->runtime_owner);
    value->runtime_owner = NULL;
  }
}

static moonbit_quickjs_runtime_t *moonbit_quickjs_make_runtime(JSRuntime *runtime) {
  moonbit_quickjs_runtime_t *wrapped;

  if (runtime == NULL) {
    abort();
  }

  wrapped = moonbit_make_external_object(
    moonbit_quickjs_runtime_finalize,
    sizeof(moonbit_quickjs_runtime_t)
  );
  wrapped->runtime = runtime;
  return wrapped;
}

static moonbit_quickjs_context_t *moonbit_quickjs_make_context(
  JSContext *context,
  moonbit_quickjs_runtime_t *runtime_owner
) {
  moonbit_quickjs_context_t *wrapped;

  if (context == NULL || runtime_owner == NULL) {
    abort();
  }

  wrapped = moonbit_make_external_object(
    moonbit_quickjs_context_finalize,
    sizeof(moonbit_quickjs_context_t)
  );
  wrapped->context = context;
  wrapped->runtime_owner = runtime_owner;
  wrapped->host_callbacks = NULL;
  wrapped->host_callback_count = 0;
  wrapped->host_callback_capacity = 0;
  moonbit_incref(runtime_owner);
  JS_SetContextOpaque(context, wrapped);
  return wrapped;
}

static moonbit_quickjs_value_t *moonbit_quickjs_make_value(
  JSValue value,
  moonbit_quickjs_runtime_t *runtime_owner
) {
  moonbit_quickjs_value_t *wrapped;

  if (runtime_owner == NULL) {
    abort();
  }

  wrapped = moonbit_make_external_object(
    moonbit_quickjs_value_finalize,
    sizeof(moonbit_quickjs_value_t)
  );
  wrapped->value = value;
  wrapped->runtime_owner = runtime_owner;
  moonbit_incref(runtime_owner);
  return wrapped;
}

MOONBIT_FFI_EXPORT moonbit_quickjs_runtime_t *moonbit_quickjs_runtime_new(void) {
  return moonbit_quickjs_make_runtime(JS_NewRuntime());
}

MOONBIT_FFI_EXPORT int32_t moonbit_quickjs_runtime_destroy(
  moonbit_quickjs_runtime_t *runtime
) {
  moonbit_quickjs_runtime_finalize(runtime);
  return 0;
}

MOONBIT_FFI_EXPORT int32_t moonbit_quickjs_runtime_set_info(
  moonbit_quickjs_runtime_t *runtime,
  const char *info
) {
  JS_SetRuntimeInfo(moonbit_quickjs_require_runtime(runtime), info);
  return 0;
}

MOONBIT_FFI_EXPORT int32_t moonbit_quickjs_runtime_set_memory_limit(
  moonbit_quickjs_runtime_t *runtime,
  uint64_t limit
) {
  JS_SetMemoryLimit(moonbit_quickjs_require_runtime(runtime), (size_t)limit);
  return 0;
}

MOONBIT_FFI_EXPORT int32_t moonbit_quickjs_runtime_set_gc_threshold(
  moonbit_quickjs_runtime_t *runtime,
  uint64_t threshold
) {
  JS_SetGCThreshold(moonbit_quickjs_require_runtime(runtime), (size_t)threshold);
  return 0;
}

MOONBIT_FFI_EXPORT int32_t moonbit_quickjs_runtime_set_max_stack_size(
  moonbit_quickjs_runtime_t *runtime,
  uint64_t stack_size
) {
  JS_SetMaxStackSize(moonbit_quickjs_require_runtime(runtime), (size_t)stack_size);
  return 0;
}

MOONBIT_FFI_EXPORT int32_t moonbit_quickjs_runtime_update_stack_top(
  moonbit_quickjs_runtime_t *runtime
) {
  JS_UpdateStackTop(moonbit_quickjs_require_runtime(runtime));
  return 0;
}

MOONBIT_FFI_EXPORT int32_t moonbit_quickjs_runtime_set_can_block(
  moonbit_quickjs_runtime_t *runtime,
  int32_t can_block
) {
  JS_SetCanBlock(moonbit_quickjs_require_runtime(runtime), can_block);
  return 0;
}

MOONBIT_FFI_EXPORT int32_t moonbit_quickjs_runtime_run_gc(
  moonbit_quickjs_runtime_t *runtime
) {
  JS_RunGC(moonbit_quickjs_require_runtime(runtime));
  return 0;
}

MOONBIT_FFI_EXPORT int32_t moonbit_quickjs_runtime_is_job_pending(
  moonbit_quickjs_runtime_t *runtime
) {
  return JS_IsJobPending(moonbit_quickjs_require_runtime(runtime));
}

MOONBIT_FFI_EXPORT int32_t moonbit_quickjs_runtime_execute_pending_job(
  moonbit_quickjs_runtime_t *runtime
) {
  return JS_ExecutePendingJob(moonbit_quickjs_require_runtime(runtime), NULL);
}

MOONBIT_FFI_EXPORT moonbit_quickjs_context_t *moonbit_quickjs_context_new(
  moonbit_quickjs_runtime_t *runtime
) {
  JSRuntime *rt = moonbit_quickjs_require_runtime(runtime);
  return moonbit_quickjs_make_context(JS_NewContext(rt), runtime);
}

MOONBIT_FFI_EXPORT int32_t moonbit_quickjs_context_destroy(
  moonbit_quickjs_context_t *context
) {
  moonbit_quickjs_context_finalize(context);
  return 0;
}

MOONBIT_FFI_EXPORT moonbit_quickjs_value_t *moonbit_quickjs_context_eval(
  moonbit_quickjs_context_t *context,
  const char *code,
  const char *filename,
  int32_t flags
) {
  JSContext *ctx = moonbit_quickjs_require_context(context);
  JSValue value = JS_Eval(ctx, code, strlen(code), filename, flags);
  return moonbit_quickjs_make_value(value, context->runtime_owner);
}

MOONBIT_FFI_EXPORT int32_t moonbit_quickjs_context_define_host_function(
  moonbit_quickjs_context_t *context,
  const char *name,
  moonbit_quickjs_host_dispatch_fn dispatch,
  moonbit_quickjs_host_handler_t handler
) {
  JSContext *ctx = moonbit_quickjs_require_context(context);
  moonbit_quickjs_host_callback_t *entry;
  int32_t magic = -1;
  int32_t index;
  int is_new = 0;
  const char *leaf;
  char *name_copy;
  JSValue func;
  JSValue status;

  if (name == NULL || name[0] == '\0' || dispatch == NULL || handler == NULL) {
    JS_ThrowTypeError(ctx, "invalid host callback");
    return -1;
  }
  leaf = strrchr(name, '.');
  leaf = leaf == NULL ? name : leaf + 1;
  if (*leaf == '\0') {
    JS_ThrowTypeError(ctx, "invalid host callback name");
    return -1;
  }

  for (index = 0; index < context->host_callback_count; index++) {
    if (strcmp(context->host_callbacks[index].name, name) == 0) {
      magic = index;
      break;
    }
  }

  if (magic < 0) {
    if (context->host_callback_count == context->host_callback_capacity) {
      int32_t next_capacity = context->host_callback_capacity == 0
        ? 4
        : context->host_callback_capacity * 2;
      moonbit_quickjs_host_callback_t *grown = realloc(
        context->host_callbacks,
        (size_t)next_capacity * sizeof(moonbit_quickjs_host_callback_t)
      );
      if (grown == NULL) {
        JS_ThrowOutOfMemory(ctx);
        return -1;
      }
      context->host_callbacks = grown;
      context->host_callback_capacity = next_capacity;
    }
    magic = context->host_callback_count;
    context->host_callback_count++;
    is_new = 1;
    entry = &context->host_callbacks[magic];
    memset(entry, 0, sizeof(*entry));
  } else {
    entry = &context->host_callbacks[magic];
    moonbit_quickjs_host_callback_release(entry);
  }

  name_copy = moonbit_quickjs_copy_cstring(name);
  if (name_copy == NULL) {
    JS_ThrowOutOfMemory(ctx);
    if (is_new) {
      context->host_callback_count--;
    }
    moonbit_quickjs_host_callback_release(entry);
    return -1;
  }
  if (handler != NULL) {
    moonbit_incref(handler);
  }
  entry->name = name_copy;
  entry->dispatch = dispatch;
  entry->handler = handler;

  func = JS_NewCFunctionMagic(
    ctx,
    moonbit_quickjs_host_call,
    leaf,
    1,
    JS_CFUNC_generic_magic,
    magic
  );
  if (JS_IsException(func)) {
    if (is_new) {
      context->host_callback_count--;
    }
    moonbit_quickjs_host_callback_release(entry);
    return -1;
  }
  status = moonbit_quickjs_set_global_path(ctx, name, func);
  JS_FreeValue(ctx, func);
  if (JS_IsException(status)) {
    if (is_new) {
      context->host_callback_count--;
    }
    moonbit_quickjs_host_callback_release(entry);
    return -1;
  }
  return 0;
}

MOONBIT_FFI_EXPORT moonbit_quickjs_value_t *moonbit_quickjs_context_get_global_object(
  moonbit_quickjs_context_t *context
) {
  JSContext *ctx = moonbit_quickjs_require_context(context);
  return moonbit_quickjs_make_value(JS_GetGlobalObject(ctx), context->runtime_owner);
}

MOONBIT_FFI_EXPORT moonbit_quickjs_value_t *moonbit_quickjs_context_get_exception(
  moonbit_quickjs_context_t *context
) {
  JSContext *ctx = moonbit_quickjs_require_context(context);
  return moonbit_quickjs_make_value(JS_GetException(ctx), context->runtime_owner);
}

MOONBIT_FFI_EXPORT moonbit_bytes_t moonbit_quickjs_context_exception_message(
  moonbit_quickjs_context_t *context
) {
  JSContext *ctx = moonbit_quickjs_require_context(context);
  JSValue exception = JS_GetException(ctx);
  moonbit_bytes_t bytes = moonbit_quickjs_value_to_bytes(ctx, exception);
  JS_FreeValue(ctx, exception);
  return bytes;
}

MOONBIT_FFI_EXPORT moonbit_quickjs_value_t *moonbit_quickjs_context_new_object(
  moonbit_quickjs_context_t *context
) {
  JSContext *ctx = moonbit_quickjs_require_context(context);
  return moonbit_quickjs_make_value(JS_NewObject(ctx), context->runtime_owner);
}

MOONBIT_FFI_EXPORT moonbit_quickjs_value_t *moonbit_quickjs_context_new_array(
  moonbit_quickjs_context_t *context
) {
  JSContext *ctx = moonbit_quickjs_require_context(context);
  return moonbit_quickjs_make_value(JS_NewArray(ctx), context->runtime_owner);
}

MOONBIT_FFI_EXPORT moonbit_quickjs_value_t *moonbit_quickjs_context_new_string(
  moonbit_quickjs_context_t *context,
  const char *text
) {
  JSContext *ctx = moonbit_quickjs_require_context(context);
  return moonbit_quickjs_make_value(JS_NewString(ctx, text), context->runtime_owner);
}

MOONBIT_FFI_EXPORT moonbit_quickjs_value_t *moonbit_quickjs_context_new_int32(
  moonbit_quickjs_context_t *context,
  int32_t value
) {
  JSContext *ctx = moonbit_quickjs_require_context(context);
  return moonbit_quickjs_make_value(JS_NewInt32(ctx, value), context->runtime_owner);
}

MOONBIT_FFI_EXPORT moonbit_quickjs_value_t *moonbit_quickjs_context_new_float64(
  moonbit_quickjs_context_t *context,
  double value
) {
  JSContext *ctx = moonbit_quickjs_require_context(context);
  return moonbit_quickjs_make_value(JS_NewFloat64(ctx, value), context->runtime_owner);
}

MOONBIT_FFI_EXPORT moonbit_quickjs_value_t *moonbit_quickjs_context_new_bool(
  moonbit_quickjs_context_t *context,
  int32_t value
) {
  JSContext *ctx = moonbit_quickjs_require_context(context);
  return moonbit_quickjs_make_value(JS_NewBool(ctx, value), context->runtime_owner);
}

MOONBIT_FFI_EXPORT moonbit_quickjs_value_t *moonbit_quickjs_context_new_null(
  moonbit_quickjs_context_t *context
) {
  moonbit_quickjs_require_context(context);
  return moonbit_quickjs_make_value(JS_NULL, context->runtime_owner);
}

MOONBIT_FFI_EXPORT moonbit_quickjs_value_t *moonbit_quickjs_context_new_undefined(
  moonbit_quickjs_context_t *context
) {
  moonbit_quickjs_require_context(context);
  return moonbit_quickjs_make_value(JS_UNDEFINED, context->runtime_owner);
}

MOONBIT_FFI_EXPORT moonbit_quickjs_value_t *moonbit_quickjs_context_parse_json(
  moonbit_quickjs_context_t *context,
  const char *text,
  const char *filename
) {
  JSContext *ctx = moonbit_quickjs_require_context(context);
  JSValue value = JS_ParseJSON(ctx, text, strlen(text), filename);
  return moonbit_quickjs_make_value(value, context->runtime_owner);
}

MOONBIT_FFI_EXPORT moonbit_quickjs_value_t *moonbit_quickjs_context_json_stringify(
  moonbit_quickjs_context_t *context,
  moonbit_quickjs_value_t *value
) {
  JSContext *ctx = moonbit_quickjs_require_context(context);
  JSValue stringified = JS_JSONStringify(
    ctx,
    moonbit_quickjs_require_value(value),
    JS_UNDEFINED,
    JS_UNDEFINED
  );
  return moonbit_quickjs_make_value(stringified, context->runtime_owner);
}

MOONBIT_FFI_EXPORT moonbit_quickjs_value_t *moonbit_quickjs_value_get_property_str(
  moonbit_quickjs_context_t *context,
  moonbit_quickjs_value_t *target,
  const char *name
) {
  JSContext *ctx = moonbit_quickjs_require_context(context);
  JSValue property = JS_GetPropertyStr(
    ctx,
    moonbit_quickjs_require_value(target),
    name
  );
  return moonbit_quickjs_make_value(property, context->runtime_owner);
}

MOONBIT_FFI_EXPORT int32_t moonbit_quickjs_value_set_property_str(
  moonbit_quickjs_context_t *context,
  moonbit_quickjs_value_t *target,
  const char *name,
  moonbit_quickjs_value_t *property
) {
  JSContext *ctx = moonbit_quickjs_require_context(context);
  return JS_SetPropertyStr(
    ctx,
    moonbit_quickjs_require_value(target),
    name,
    JS_DupValue(ctx, moonbit_quickjs_require_value(property))
  );
}

MOONBIT_FFI_EXPORT moonbit_quickjs_value_t *moonbit_quickjs_value_get_property_uint32(
  moonbit_quickjs_context_t *context,
  moonbit_quickjs_value_t *target,
  uint32_t index
) {
  JSContext *ctx = moonbit_quickjs_require_context(context);
  JSValue property = JS_GetPropertyUint32(
    ctx,
    moonbit_quickjs_require_value(target),
    index
  );
  return moonbit_quickjs_make_value(property, context->runtime_owner);
}

MOONBIT_FFI_EXPORT int32_t moonbit_quickjs_value_set_property_uint32(
  moonbit_quickjs_context_t *context,
  moonbit_quickjs_value_t *target,
  uint32_t index,
  moonbit_quickjs_value_t *property
) {
  JSContext *ctx = moonbit_quickjs_require_context(context);
  return JS_SetPropertyUint32(
    ctx,
    moonbit_quickjs_require_value(target),
    index,
    JS_DupValue(ctx, moonbit_quickjs_require_value(property))
  );
}

MOONBIT_FFI_EXPORT int32_t moonbit_quickjs_value_destroy(
  moonbit_quickjs_value_t *value
) {
  moonbit_quickjs_value_finalize(value);
  return 0;
}

MOONBIT_FFI_EXPORT moonbit_quickjs_value_t *moonbit_quickjs_value_dup(
  moonbit_quickjs_value_t *value
) {
  moonbit_quickjs_runtime_t *runtime_owner =
    moonbit_quickjs_require_runtime_owner(value);
  JSRuntime *runtime = moonbit_quickjs_require_runtime(runtime_owner);
  return moonbit_quickjs_make_value(
    JS_DupValueRT(runtime, value->value),
    runtime_owner
  );
}

MOONBIT_FFI_EXPORT int32_t moonbit_quickjs_value_is_exception(
  moonbit_quickjs_value_t *value
) {
  return JS_IsException(moonbit_quickjs_require_value(value));
}

MOONBIT_FFI_EXPORT int32_t moonbit_quickjs_value_is_null(
  moonbit_quickjs_value_t *value
) {
  return JS_IsNull(moonbit_quickjs_require_value(value));
}

MOONBIT_FFI_EXPORT int32_t moonbit_quickjs_value_is_undefined(
  moonbit_quickjs_value_t *value
) {
  return JS_IsUndefined(moonbit_quickjs_require_value(value));
}

MOONBIT_FFI_EXPORT int32_t moonbit_quickjs_value_is_bool(
  moonbit_quickjs_value_t *value
) {
  return JS_IsBool(moonbit_quickjs_require_value(value));
}

MOONBIT_FFI_EXPORT int32_t moonbit_quickjs_value_is_number(
  moonbit_quickjs_value_t *value
) {
  return JS_IsNumber(moonbit_quickjs_require_value(value));
}

MOONBIT_FFI_EXPORT int32_t moonbit_quickjs_value_is_string(
  moonbit_quickjs_value_t *value
) {
  return JS_IsString(moonbit_quickjs_require_value(value));
}

MOONBIT_FFI_EXPORT int32_t moonbit_quickjs_value_is_object(
  moonbit_quickjs_value_t *value
) {
  return JS_IsObject(moonbit_quickjs_require_value(value));
}

MOONBIT_FFI_EXPORT int32_t moonbit_quickjs_value_to_int32(
  moonbit_quickjs_context_t *context,
  moonbit_quickjs_value_t *value
) {
  JSContext *ctx = moonbit_quickjs_require_context(context);
  int32_t result = 0;
  JS_ToInt32(ctx, &result, moonbit_quickjs_require_value(value));
  return result;
}

MOONBIT_FFI_EXPORT double moonbit_quickjs_value_to_float64(
  moonbit_quickjs_context_t *context,
  moonbit_quickjs_value_t *value
) {
  JSContext *ctx = moonbit_quickjs_require_context(context);
  double result = 0.0;
  JS_ToFloat64(ctx, &result, moonbit_quickjs_require_value(value));
  return result;
}

MOONBIT_FFI_EXPORT int32_t moonbit_quickjs_value_to_bool(
  moonbit_quickjs_context_t *context,
  moonbit_quickjs_value_t *value
) {
  JSContext *ctx = moonbit_quickjs_require_context(context);
  return JS_ToBool(ctx, moonbit_quickjs_require_value(value)) > 0;
}

MOONBIT_FFI_EXPORT moonbit_bytes_t moonbit_quickjs_value_to_string_lossy(
  moonbit_quickjs_context_t *context,
  moonbit_quickjs_value_t *value
) {
  JSContext *ctx = moonbit_quickjs_require_context(context);
  return moonbit_quickjs_value_to_bytes(ctx, moonbit_quickjs_require_value(value));
}
