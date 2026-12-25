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
  moonbit_quickjs_context_t *owner = JS_GetContextOpaque(ctx);
  moonbit_quickjs_host_callback_t *entry;
  int32_t magic = -1;
  int32_t index;
  int is_new = 0;
  const char *leaf;
  char *name_copy;
  JSValue func;
  JSValue status;

  if (owner == NULL || owner->magic != MOONBIT_QUICKJS_CONTEXT_MAGIC) {
    JS_ThrowTypeError(ctx, "context has no owner");
    return -1;
  }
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

  for (index = 0; index < owner->host_callback_count; index++) {
    const char *registered = owner->host_callbacks[index].name;
    if (registered != NULL && strcmp(registered, name) == 0) {
      magic = index;
      break;
    }
  }

  if (magic < 0) {
    if (owner->host_callback_count == owner->host_callback_capacity) {
      int32_t next_capacity = owner->host_callback_capacity == 0
        ? 4
        : owner->host_callback_capacity * 2;
      moonbit_quickjs_host_callback_t *grown = realloc(
        owner->host_callbacks,
        (size_t)next_capacity * sizeof(moonbit_quickjs_host_callback_t)
      );
      if (grown == NULL) {
        JS_ThrowOutOfMemory(ctx);
        return -1;
      }
      owner->host_callbacks = grown;
      owner->host_callback_capacity = next_capacity;
    }
    magic = owner->host_callback_count;
    owner->host_callback_count++;
    is_new = 1;
    entry = &owner->host_callbacks[magic];
    memset(entry, 0, sizeof(*entry));
  } else {
    entry = &owner->host_callbacks[magic];
  }

  /* Keep the previous entry alive until the replacement is fully installed.
   * Releasing it early would leave a zeroed slot that later registrations
   * could dereference when this function fails. */
  name_copy = moonbit_quickjs_copy_cstring(name);
  if (name_copy == NULL) {
    JS_ThrowOutOfMemory(ctx);
    if (is_new) {
      owner->host_callback_count--;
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
      owner->host_callback_count--;
    }
    return -1;
  }
  status = moonbit_quickjs_set_global_path(ctx, name, func);
  JS_FreeValue(ctx, func);
  if (JS_IsException(status)) {
    free(name_copy);
    if (is_new) {
      owner->host_callback_count--;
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

void moonbit_quickjs_value_host_callback_release(
  moonbit_quickjs_value_host_callback_t *entry
) {
  if (entry == NULL) {
    return;
  }
  if (entry->handler != NULL) {
    moonbit_decref(entry->handler);
  }
  memset(entry, 0, sizeof(*entry));
}

MOONBIT_FFI_EXPORT moonbit_quickjs_value_t *
moonbit_quickjs_value_host_throw_error(
  moonbit_quickjs_context_t *context,
  const char *message,
  int32_t message_len
) {
  JSContext *ctx = moonbit_quickjs_require_context(context);
  JSValue err = JS_NewError(ctx);
  JSValue msg;

  if (JS_IsException(err)) {
    return moonbit_quickjs_make_value(err, context->runtime_owner);
  }
  msg = JS_NewStringLen(
    ctx,
    message != NULL ? message : "",
    message_len > 0 ? (size_t)message_len : 0
  );
  if (JS_IsException(msg)) {
    JS_FreeValue(ctx, err);
    return moonbit_quickjs_make_value(msg, context->runtime_owner);
  }
  if (JS_DefinePropertyValueStr(
        ctx,
        err,
        "message",
        msg,
        JS_PROP_WRITABLE | JS_PROP_CONFIGURABLE
      ) < 0) {
    JS_FreeValue(ctx, err);
    return moonbit_quickjs_make_value(JS_EXCEPTION, context->runtime_owner);
  }
  return moonbit_quickjs_make_value(
    JS_Throw(ctx, err),
    context->runtime_owner
  );
}

static JSValue moonbit_quickjs_value_host_call(
  JSContext *ctx,
  JSValueConst this_val,
  int argc,
  JSValueConst *argv,
  int magic
) {
  moonbit_quickjs_context_t *owner = JS_GetContextOpaque(ctx);
  moonbit_quickjs_value_host_dispatch_fn dispatch;
  moonbit_quickjs_host_handler_t handler;
  moonbit_quickjs_context_t *ctx_alias;
  moonbit_quickjs_value_t *this_wrapped;
  moonbit_quickjs_value_t *args_wrapped;
  moonbit_quickjs_value_t *ret_wrapped;
  JSValue args_array;
  JSValue js_ret;
  int index;

  if (owner == NULL || owner->magic != MOONBIT_QUICKJS_CONTEXT_MAGIC ||
      magic < 0 || magic >= owner->value_host_callback_count) {
    return JS_ThrowTypeError(ctx, "value host callback is not registered");
  }
  dispatch = owner->value_host_callbacks[magic].dispatch;
  handler = owner->value_host_callbacks[magic].handler;
  if (dispatch == NULL || handler == NULL) {
    return JS_ThrowTypeError(ctx, "value host callback is not registered");
  }

  /* Use a null-prototype object + JS_DefinePropertyValueUint32 so untrusted
   * Array.prototype pollution cannot intercept or fail argument marshaling,
   * and raw contexts without Array.prototype still work. Note that
   * JS_DefinePropertyValueUint32 always consumes `item` even on error. */
  args_array = JS_NewObjectProto(ctx, JS_NULL);
  if (JS_IsException(args_array)) {
    return args_array;
  }
  for (index = 0; index < argc; index++) {
    JSValue item = JS_DupValue(ctx, argv[index]);
    if (JS_DefinePropertyValueUint32(
          ctx,
          args_array,
          (uint32_t)index,
          item,
          JS_PROP_C_W_E
        ) < 0) {
      JS_FreeValue(ctx, args_array);
      return JS_EXCEPTION;
    }
  }

  ctx_alias = moonbit_quickjs_make_context_alias(owner);
  this_wrapped = moonbit_quickjs_make_value(
    JS_DupValue(ctx, this_val),
    owner->runtime_owner
  );
  args_wrapped = moonbit_quickjs_make_value(args_array, owner->runtime_owner);

  moonbit_incref(handler);
  ret_wrapped = dispatch(
    handler,
    ctx_alias,
    this_wrapped,
    args_wrapped,
    (int32_t)argc
  );
  moonbit_decref(handler);

  /* Arguments passed into the MoonBit callback were borrowed; release now. */
  moonbit_quickjs_value_finalize(args_wrapped);
  moonbit_decref(args_wrapped);
  moonbit_quickjs_value_finalize(this_wrapped);
  moonbit_decref(this_wrapped);
  moonbit_quickjs_context_finalize(ctx_alias);
  moonbit_decref(ctx_alias);

  if (ret_wrapped == NULL) {
    return JS_ThrowTypeError(ctx, "value host callback returned no result");
  }
  if (ret_wrapped->magic != MOONBIT_QUICKJS_VALUE_MAGIC ||
      ret_wrapped->runtime_owner != owner->runtime_owner) {
    moonbit_quickjs_value_finalize(ret_wrapped);
    moonbit_decref(ret_wrapped);
    return JS_ThrowTypeError(
      ctx,
      "value host callback returned a Value from another Runtime"
    );
  }
  js_ret = JS_DupValue(ctx, moonbit_quickjs_require_value(ret_wrapped));
  moonbit_quickjs_value_finalize(ret_wrapped);
  moonbit_decref(ret_wrapped);
  return js_ret;
}

static JSValue moonbit_quickjs_register_value_function(
  moonbit_quickjs_context_t *context,
  const char *leaf_name,
  moonbit_quickjs_value_host_dispatch_fn dispatch,
  moonbit_quickjs_host_handler_t handler
) {
  JSContext *ctx = moonbit_quickjs_require_context(context);
  moonbit_quickjs_context_t *owner = JS_GetContextOpaque(ctx);
  moonbit_quickjs_value_host_callback_t *entry;
  int32_t magic;
  JSValue func;

  if (owner == NULL || owner->magic != MOONBIT_QUICKJS_CONTEXT_MAGIC) {
    return JS_ThrowTypeError(ctx, "context has no owner");
  }
  if (dispatch == NULL || handler == NULL) {
    return JS_ThrowTypeError(ctx, "invalid value host callback");
  }
  /* QuickJS stores JS_NewCFunctionMagic's `magic` field in int16_t. */
  if (owner->value_host_callback_count > INT16_MAX) {
    return JS_ThrowRangeError(
      ctx,
      "maximum number of value host callbacks exceeded"
    );
  }
  if (owner->value_host_callback_count == owner->value_host_callback_capacity) {
    int32_t max_capacity = (int32_t)INT16_MAX + 1;
    int32_t next_capacity = owner->value_host_callback_capacity == 0
      ? 4
      : owner->value_host_callback_capacity * 2;
    moonbit_quickjs_value_host_callback_t *grown;
    if (next_capacity > max_capacity) {
      next_capacity = max_capacity;
    }
    grown = realloc(
      owner->value_host_callbacks,
      (size_t)next_capacity * sizeof(moonbit_quickjs_value_host_callback_t)
    );
    if (grown == NULL) {
      return JS_ThrowOutOfMemory(ctx);
    }
    owner->value_host_callbacks = grown;
    owner->value_host_callback_capacity = next_capacity;
  }

  magic = owner->value_host_callback_count;
  func = JS_NewCFunctionMagic(
    ctx,
    moonbit_quickjs_value_host_call,
    leaf_name != NULL ? leaf_name : "",
    0,
    JS_CFUNC_generic_magic,
    magic
  );
  if (JS_IsException(func)) {
    return func;
  }

  owner->value_host_callback_count++;
  entry = &owner->value_host_callbacks[magic];
  moonbit_incref(handler);
  entry->dispatch = dispatch;
  entry->handler = handler;
  return func;
}

MOONBIT_FFI_EXPORT moonbit_quickjs_value_t *
moonbit_quickjs_context_new_function(
  moonbit_quickjs_context_t *context,
  const char *name,
  int32_t name_len,
  moonbit_quickjs_value_host_dispatch_fn dispatch,
  moonbit_quickjs_host_handler_t handler
) {
  JSContext *ctx = moonbit_quickjs_require_context(context);
  JSValue func;

  if (name == NULL || name_len < 0 ||
      (name_len > 0 && memchr(name, '\0', (size_t)name_len) != NULL)) {
    JS_ThrowTypeError(ctx, "invalid value host callback name");
    return moonbit_quickjs_make_value(JS_EXCEPTION, context->runtime_owner);
  }
  func = moonbit_quickjs_register_value_function(
    context,
    name,
    dispatch,
    handler
  );
  return moonbit_quickjs_make_value(func, context->runtime_owner);
}

MOONBIT_FFI_EXPORT int32_t moonbit_quickjs_context_define_function(
  moonbit_quickjs_context_t *context,
  const char *path,
  int32_t path_len,
  moonbit_quickjs_value_host_dispatch_fn dispatch,
  moonbit_quickjs_host_handler_t handler
) {
  JSContext *ctx = moonbit_quickjs_require_context(context);
  moonbit_quickjs_context_t *owner = JS_GetContextOpaque(ctx);
  const char *leaf;
  int32_t index;
  JSValue func;
  JSValue status;

  if (owner == NULL || owner->magic != MOONBIT_QUICKJS_CONTEXT_MAGIC) {
    JS_ThrowTypeError(ctx, "context has no owner");
    return -1;
  }
  if (path == NULL || path_len <= 0 || path[0] == '\0' ||
      memchr(path, '\0', (size_t)path_len) != NULL ||
      dispatch == NULL || handler == NULL) {
    JS_ThrowTypeError(ctx, "invalid value host callback");
    return -1;
  }
  leaf = path;
  for (index = 0; index < path_len; index++) {
    if (path[index] == '.') {
      leaf = path + index + 1;
    }
  }
  if (*leaf == '\0') {
    JS_ThrowTypeError(ctx, "invalid value host callback name");
    return -1;
  }

  func = moonbit_quickjs_register_value_function(
    context,
    leaf,
    dispatch,
    handler
  );
  if (JS_IsException(func)) {
    return -1;
  }
  status = moonbit_quickjs_set_global_path(ctx, path, func);
  JS_FreeValue(ctx, func);
  if (JS_IsException(status)) {
    moonbit_quickjs_value_host_callback_release(
      &owner->value_host_callbacks[--owner->value_host_callback_count]
    );
    return -1;
  }
  return 0;
}
