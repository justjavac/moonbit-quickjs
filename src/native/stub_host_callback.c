#include "stub_internal.h"

void moonbit_quickjs_host_callback_release(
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
  if (wrapper == NULL || wrapper->magic != MOONBIT_QUICKJS_CONTEXT_MAGIC ||
      magic < 0 || magic >= wrapper->host_callback_count) {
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
  /* name and args_json were borrowed by the callback; result is owned by C. */
  moonbit_decref(name);
  moonbit_decref(args_json);
  result_text = (const char *)result;
  if (result_text == NULL) {
    return JS_ThrowTypeError(context, "host callback returned no result");
  }
  JSValue parsed = JS_ParseJSON(
    context,
    result_text,
    strlen(result_text),
    "<host-callback>"
  );
  moonbit_decref(result);
  return parsed;
}

MOONBIT_FFI_EXPORT int32_t moonbit_quickjs_context_define_host_function(
  moonbit_quickjs_context_t *context,
  const char *name,
  int32_t name_len,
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
  leaf = name;
  for (int32_t index = 0; index < name_len; index++) {
    if (name[index] == '.') {
      leaf = name + index + 1;
    }
  }
  if (*leaf == '\0') {
    JS_ThrowTypeError(ctx, "invalid host callback name");
    return -1;
  }

  for (index = 0; index < context->host_callback_count; index++) {
    const char *registered = context->host_callbacks[index].name;
    if (registered != NULL && strcmp(registered, name) == 0) {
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
  }

  /* Keep the previous entry alive until the replacement is fully installed.
   * Releasing it early would leave a zeroed slot that later registrations
   * could dereference when this function fails. */
  name_copy = moonbit_quickjs_copy_cstring(name);
  if (name_copy == NULL) {
    JS_ThrowOutOfMemory(ctx);
    if (is_new) {
      context->host_callback_count--;
    }
    return -1;
  }

  func = JS_NewCFunctionMagic(
    ctx,
    moonbit_quickjs_host_call,
    leaf,
    1,
    JS_CFUNC_generic_magic,
    magic
  );
  if (JS_IsException(func)) {
    free(name_copy);
    if (is_new) {
      context->host_callback_count--;
    }
    return -1;
  }
  status = moonbit_quickjs_set_global_path(ctx, name, func);
  JS_FreeValue(ctx, func);
  if (JS_IsException(status)) {
    free(name_copy);
    if (is_new) {
      context->host_callback_count--;
    }
    return -1;
  }

  if (!is_new) {
    moonbit_quickjs_host_callback_release(entry);
  }
  moonbit_incref(handler);
  entry->name = name_copy;
  entry->dispatch = dispatch;
  entry->handler = handler;
  return 0;
}
