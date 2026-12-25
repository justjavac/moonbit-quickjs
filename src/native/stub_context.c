#include "stub_internal.h"

void moonbit_quickjs_context_finalize(void *self) {
  moonbit_quickjs_context_t *context = self;
  int32_t index;

  if (context == NULL || context->magic != MOONBIT_QUICKJS_CONTEXT_MAGIC) {
    return;
  }

  for (index = 0; index < context->host_callback_count; index++) {
    moonbit_quickjs_host_callback_release(&context->host_callbacks[index]);
  }
  free(context->host_callbacks);
  context->host_callbacks = NULL;
  context->host_callback_count = 0;
  context->host_callback_capacity = 0;

  if (context->owns_context && context->context != NULL &&
      context->runtime_owner != NULL &&
      context->runtime_owner->runtime != NULL) {
    JS_SetContextOpaque(context->context, NULL);
    JS_FreeContext(context->context);
  }
  context->context = NULL;
  if (context->runtime_owner != NULL) {
    moonbit_decref(context->runtime_owner);
    context->runtime_owner = NULL;
  }
  context->magic = 0;
}

moonbit_quickjs_context_t *moonbit_quickjs_make_context(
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
  wrapped->magic = MOONBIT_QUICKJS_CONTEXT_MAGIC;
  wrapped->owns_context = 1;
  wrapped->context = context;
  wrapped->runtime_owner = runtime_owner;
  wrapped->host_callbacks = NULL;
  wrapped->host_callback_count = 0;
  wrapped->host_callback_capacity = 0;
  wrapped->has_promise_intrinsic = 0;
  moonbit_incref(runtime_owner);
  JS_SetContextOpaque(context, wrapped);
  return wrapped;
}

MOONBIT_FFI_EXPORT moonbit_quickjs_context_t *moonbit_quickjs_context_new(
  moonbit_quickjs_runtime_t *runtime
) {
  JSRuntime *rt = moonbit_quickjs_require_runtime(runtime);
  moonbit_quickjs_context_t *wrapped = moonbit_quickjs_make_context(
    JS_NewContext(rt),
    runtime
  );
  wrapped->has_promise_intrinsic = 1;
  return wrapped;
}

MOONBIT_FFI_EXPORT moonbit_quickjs_context_t *moonbit_quickjs_context_new_raw(
  moonbit_quickjs_runtime_t *runtime
) {
  JSRuntime *rt = moonbit_quickjs_require_runtime(runtime);
  return moonbit_quickjs_make_context(JS_NewContextRaw(rt), runtime);
}

static int32_t moonbit_quickjs_name_is(
  const char *name,
  int32_t len,
  const char *expected
) {
  size_t expected_len = strlen(expected);

  return len > 0 && (size_t)len == expected_len &&
         memcmp(name, expected, expected_len) == 0;
}

MOONBIT_FFI_EXPORT int32_t moonbit_quickjs_context_add_intrinsic(
  moonbit_quickjs_context_t *context,
  const char *name,
  int32_t len
) {
  JSContext *ctx = moonbit_quickjs_require_context(context);

  if (moonbit_quickjs_name_is(name, len, "base")) {
    return JS_AddIntrinsicBaseObjects(ctx);
  }
  if (moonbit_quickjs_name_is(name, len, "date")) {
    return JS_AddIntrinsicDate(ctx);
  }
  if (moonbit_quickjs_name_is(name, len, "eval")) {
    return JS_AddIntrinsicEval(ctx);
  }
  if (moonbit_quickjs_name_is(name, len, "string_normalize")) {
    return JS_AddIntrinsicStringNormalize(ctx);
  }
  if (moonbit_quickjs_name_is(name, len, "regexp_compiler")) {
    JS_AddIntrinsicRegExpCompiler(ctx);
    return 0;
  }
  if (moonbit_quickjs_name_is(name, len, "regexp")) {
    return JS_AddIntrinsicRegExp(ctx);
  }
  if (moonbit_quickjs_name_is(name, len, "json")) {
    return JS_AddIntrinsicJSON(ctx);
  }
  if (moonbit_quickjs_name_is(name, len, "proxy")) {
    return JS_AddIntrinsicProxy(ctx);
  }
  if (moonbit_quickjs_name_is(name, len, "map_set")) {
    return JS_AddIntrinsicMapSet(ctx);
  }
  if (moonbit_quickjs_name_is(name, len, "typed_arrays")) {
    return JS_AddIntrinsicTypedArrays(ctx);
  }
  if (moonbit_quickjs_name_is(name, len, "promise")) {
    int status = JS_AddIntrinsicPromise(ctx);
    if (status == 0) {
      moonbit_quickjs_context_t *owner = JS_GetContextOpaque(ctx);
      if (owner != NULL && owner->magic == MOONBIT_QUICKJS_CONTEXT_MAGIC) {
        owner->has_promise_intrinsic = 1;
      }
      context->has_promise_intrinsic = 1;
    }
    return status;
  }
  if (moonbit_quickjs_name_is(name, len, "weak_ref")) {
    return JS_AddIntrinsicWeakRef(ctx);
  }
  return -1;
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
  int32_t code_len,
  const char *filename,
  int32_t flags
) {
  JSContext *ctx = moonbit_quickjs_require_context(context);
  JSValue value;

  if ((flags & JS_EVAL_TYPE_MASK) == JS_EVAL_TYPE_MODULE &&
      (flags & JS_EVAL_FLAG_COMPILE_ONLY) == 0) {
    JSValue func_val = JS_Eval(
      ctx,
      code,
      (size_t)code_len,
      filename,
      flags | JS_EVAL_FLAG_COMPILE_ONLY
    );
    if (JS_IsException(func_val)) {
      return moonbit_quickjs_make_value(func_val, context->runtime_owner);
    }
    if (JS_VALUE_GET_TAG(func_val) == JS_TAG_MODULE) {
      if (JS_ResolveModule(ctx, func_val) < 0) {
        JS_FreeValue(ctx, func_val);
        return moonbit_quickjs_make_value(JS_EXCEPTION, context->runtime_owner);
      }
      moonbit_quickjs_set_import_meta(ctx, func_val, 1);
    }
    value = JS_EvalFunction(ctx, func_val);
  } else {
    value = JS_Eval(ctx, code, (size_t)code_len, filename, flags);
  }
  return moonbit_quickjs_make_value(value, context->runtime_owner);
}

MOONBIT_FFI_EXPORT moonbit_quickjs_value_t *moonbit_quickjs_context_get_global_object(
  moonbit_quickjs_context_t *context
) {
  JSContext *ctx = moonbit_quickjs_require_context(context);
  return moonbit_quickjs_make_value(JS_GetGlobalObject(ctx), context->runtime_owner);
}

MOONBIT_FFI_EXPORT int32_t moonbit_quickjs_context_has_exception(
  moonbit_quickjs_context_t *context
) {
  JSContext *ctx = moonbit_quickjs_require_context(context);
  return JS_HasException(ctx);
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
  const char *text,
  int32_t text_len
) {
  JSContext *ctx = moonbit_quickjs_require_context(context);
  JSValue value = JS_NewStringLen(ctx, text, (size_t)text_len);
  return moonbit_quickjs_make_value(value, context->runtime_owner);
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
  int32_t text_len,
  const char *filename
) {
  JSContext *ctx = moonbit_quickjs_require_context(context);
  JSValue value = JS_ParseJSON(ctx, text, (size_t)text_len, filename);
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

MOONBIT_FFI_EXPORT moonbit_quickjs_value_t *
moonbit_quickjs_context_new_promise_capability(
  moonbit_quickjs_context_t *context
) {
  JSContext *ctx = moonbit_quickjs_require_context(context);
  moonbit_quickjs_context_t *owner = JS_GetContextOpaque(ctx);
  JSValue resolving_funcs[2];
  JSValue promise;
  JSValue tuple;

  if ((owner == NULL || owner->magic != MOONBIT_QUICKJS_CONTEXT_MAGIC ||
       !owner->has_promise_intrinsic) &&
      !context->has_promise_intrinsic) {
    JS_ThrowTypeError(ctx, "Promise intrinsic is not enabled on this context");
    return moonbit_quickjs_make_value(JS_EXCEPTION, context->runtime_owner);
  }

  resolving_funcs[0] = JS_UNDEFINED;
  resolving_funcs[1] = JS_UNDEFINED;
  promise = JS_NewPromiseCapability(ctx, resolving_funcs);
  if (JS_IsException(promise)) {
    return moonbit_quickjs_make_value(promise, context->runtime_owner);
  }
  tuple = JS_NewArray(ctx);
  if (JS_IsException(tuple)) {
    JS_FreeValue(ctx, promise);
    JS_FreeValue(ctx, resolving_funcs[0]);
    JS_FreeValue(ctx, resolving_funcs[1]);
    return moonbit_quickjs_make_value(tuple, context->runtime_owner);
  }
  if (JS_SetPropertyUint32(ctx, tuple, 0, promise) < 0) {
    JS_FreeValue(ctx, resolving_funcs[0]);
    JS_FreeValue(ctx, resolving_funcs[1]);
    JS_FreeValue(ctx, tuple);
    return moonbit_quickjs_make_value(JS_EXCEPTION, context->runtime_owner);
  }
  if (JS_SetPropertyUint32(ctx, tuple, 1, resolving_funcs[0]) < 0) {
    JS_FreeValue(ctx, resolving_funcs[1]);
    JS_FreeValue(ctx, tuple);
    return moonbit_quickjs_make_value(JS_EXCEPTION, context->runtime_owner);
  }
  if (JS_SetPropertyUint32(ctx, tuple, 2, resolving_funcs[1]) < 0) {
    JS_FreeValue(ctx, tuple);
    return moonbit_quickjs_make_value(JS_EXCEPTION, context->runtime_owner);
  }
  return moonbit_quickjs_make_value(tuple, context->runtime_owner);
}

static JSValue moonbit_quickjs_create_error(
  JSContext *ctx,
  const char *message,
  int32_t message_len
) {
  JSValue err = JS_NewError(ctx);
  JSValue msg;

  if (JS_IsException(err)) {
    return err;
  }
  msg = JS_NewStringLen(
    ctx,
    (message != NULL && message_len > 0) ? message : "",
    (message != NULL && message_len > 0) ? (size_t)message_len : 0
  );
  if (JS_IsException(msg)) {
    JS_FreeValue(ctx, err);
    return msg;
  }
  if (JS_DefinePropertyValueStr(
        ctx,
        err,
        "message",
        msg,
        JS_PROP_WRITABLE | JS_PROP_CONFIGURABLE
      ) < 0) {
    JS_FreeValue(ctx, err);
    return JS_EXCEPTION;
  }
  return err;
}

MOONBIT_FFI_EXPORT moonbit_quickjs_value_t *moonbit_quickjs_context_new_error(
  moonbit_quickjs_context_t *context,
  const char *message,
  int32_t message_len
) {
  JSContext *ctx = moonbit_quickjs_require_context(context);
  JSValue err = moonbit_quickjs_create_error(ctx, message, message_len);
  return moonbit_quickjs_make_value(err, context->runtime_owner);
}

MOONBIT_FFI_EXPORT moonbit_quickjs_value_t *moonbit_quickjs_context_throw_error(
  moonbit_quickjs_context_t *context,
  const char *message,
  int32_t message_len
) {
  JSContext *ctx = moonbit_quickjs_require_context(context);
  JSValue err = moonbit_quickjs_create_error(ctx, message, message_len);

  if (JS_IsException(err)) {
    return moonbit_quickjs_make_value(err, context->runtime_owner);
  }
  return moonbit_quickjs_make_value(
    JS_Throw(ctx, err),
    context->runtime_owner
  );
}
