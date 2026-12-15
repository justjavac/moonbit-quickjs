#include "stub_internal.h"

void moonbit_quickjs_value_finalize(void *self) {
  moonbit_quickjs_value_t *value = self;

  if (value == NULL || value->magic != MOONBIT_QUICKJS_VALUE_MAGIC) {
    return;
  }
  if (value->runtime_owner != NULL && value->runtime_owner->runtime != NULL) {
    JS_FreeValueRT(value->runtime_owner->runtime, value->value);
  }
  value->value = JS_UNDEFINED;
  if (value->runtime_owner != NULL) {
    moonbit_decref(value->runtime_owner);
    value->runtime_owner = NULL;
  }
  value->magic = 0;
}

moonbit_quickjs_value_t *moonbit_quickjs_make_value(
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
  wrapped->magic = MOONBIT_QUICKJS_VALUE_MAGIC;
  wrapped->value = value;
  wrapped->runtime_owner = runtime_owner;
  moonbit_incref(runtime_owner);
  return wrapped;
}

MOONBIT_FFI_EXPORT moonbit_quickjs_value_t *moonbit_quickjs_value_get_property_str(
  moonbit_quickjs_context_t *context,
  moonbit_quickjs_value_t *target,
  const char *name,
  int32_t name_len
) {
  JSContext *ctx = moonbit_quickjs_require_context(context);
  JSAtom atom = JS_NewAtomLen(ctx, name, (size_t)name_len);
  JSValue property = JS_GetProperty(
    ctx,
    moonbit_quickjs_require_value(target),
    atom
  );
  JS_FreeAtom(ctx, atom);
  return moonbit_quickjs_make_value(property, context->runtime_owner);
}

MOONBIT_FFI_EXPORT int32_t moonbit_quickjs_value_set_property_str(
  moonbit_quickjs_context_t *context,
  moonbit_quickjs_value_t *target,
  const char *name,
  int32_t name_len,
  moonbit_quickjs_value_t *property
) {
  JSContext *ctx = moonbit_quickjs_require_context(context);
  JSAtom atom = JS_NewAtomLen(ctx, name, (size_t)name_len);
  int32_t status = JS_SetProperty(
    ctx,
    moonbit_quickjs_require_value(target),
    atom,
    JS_DupValue(ctx, moonbit_quickjs_require_value(property))
  );
  JS_FreeAtom(ctx, atom);
  return status;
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

MOONBIT_FFI_EXPORT int32_t moonbit_quickjs_value_try_to_int32(
  moonbit_quickjs_context_t *context,
  moonbit_quickjs_value_t *value,
  int32_t *out
) {
  JSContext *ctx = moonbit_quickjs_require_context(context);
  *out = 0;
  return JS_ToInt32(ctx, out, moonbit_quickjs_require_value(value));
}

MOONBIT_FFI_EXPORT int32_t moonbit_quickjs_value_try_to_float64(
  moonbit_quickjs_context_t *context,
  moonbit_quickjs_value_t *value,
  double *out
) {
  JSContext *ctx = moonbit_quickjs_require_context(context);
  *out = 0.0;
  return JS_ToFloat64(ctx, out, moonbit_quickjs_require_value(value));
}

MOONBIT_FFI_EXPORT int32_t moonbit_quickjs_value_try_to_bool(
  moonbit_quickjs_context_t *context,
  moonbit_quickjs_value_t *value,
  int32_t *out
) {
  JSContext *ctx = moonbit_quickjs_require_context(context);
  *out = 0;
  int32_t result = JS_ToBool(ctx, moonbit_quickjs_require_value(value));
  if (result >= 0) {
    *out = result;
  }
  return result;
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

/* Returns the exact UTF-8 bytes of a JavaScript string, including embedded
 * NULs. The length is written through `out_len`; the Bytes itself is a fresh
 * MoonBit allocation owned by the caller. */
MOONBIT_FFI_EXPORT moonbit_bytes_t moonbit_quickjs_value_to_bytes_exact(
  moonbit_quickjs_context_t *context,
  moonbit_quickjs_value_t *value,
  int32_t *out_len
) {
  JSContext *ctx = moonbit_quickjs_require_context(context);
  size_t len = 0;
  const char *text = JS_ToCStringLen2(
    ctx,
    &len,
    moonbit_quickjs_require_value(value),
    0
  );
  moonbit_bytes_t bytes;

  if (text == NULL || len > (size_t)INT32_MAX) {
    *out_len = 0;
    return moonbit_make_bytes_raw(0);
  }
  bytes = moonbit_make_bytes_raw((int32_t)len);
  if (len != 0) {
    memcpy(bytes, text, len);
  }
  JS_FreeCString(ctx, text);
  *out_len = (int32_t)len;
  return bytes;
}

MOONBIT_FFI_EXPORT int32_t moonbit_quickjs_value_promise_state(
  moonbit_quickjs_context_t *context,
  moonbit_quickjs_value_t *value
) {
  JSContext *ctx = moonbit_quickjs_require_context(context);
  return (int32_t)JS_PromiseState(ctx, moonbit_quickjs_require_value(value));
}

MOONBIT_FFI_EXPORT moonbit_quickjs_value_t *moonbit_quickjs_value_promise_result(
  moonbit_quickjs_context_t *context,
  moonbit_quickjs_value_t *value
) {
  JSContext *ctx = moonbit_quickjs_require_context(context);
  return moonbit_quickjs_make_value(
    JS_PromiseResult(ctx, moonbit_quickjs_require_value(value)),
    context->runtime_owner
  );
}

MOONBIT_FFI_EXPORT int32_t moonbit_quickjs_value_detach_array_buffer(
  moonbit_quickjs_context_t *context,
  moonbit_quickjs_value_t *value
) {
  JSContext *ctx = moonbit_quickjs_require_context(context);
  JS_DetachArrayBuffer(ctx, moonbit_quickjs_require_value(value));
  return 0;
}

MOONBIT_FFI_EXPORT int32_t moonbit_quickjs_value_is_function(
  moonbit_quickjs_context_t *context,
  moonbit_quickjs_value_t *value
) {
  JSContext *ctx = moonbit_quickjs_require_context(context);
  JSValueConst raw = moonbit_quickjs_require_value(value);

  if (value->runtime_owner != context->runtime_owner) {
    return 0;
  }
  return JS_IsFunction(ctx, raw) != 0;
}

MOONBIT_FFI_EXPORT int32_t moonbit_quickjs_value_is_array(
  moonbit_quickjs_context_t *context,
  moonbit_quickjs_value_t *value
) {
  JSContext *ctx = moonbit_quickjs_require_context(context);
  JSValueConst raw = moonbit_quickjs_require_value(value);
  int had_exc = 0;
  JSValue saved_exc = JS_UNDEFINED;
  int res;

  if (value->runtime_owner != context->runtime_owner || !JS_IsObject(raw)) {
    return 0;
  }
  had_exc = JS_HasException(ctx);
  if (had_exc) {
    saved_exc = JS_GetException(ctx);
  }
  res = JS_IsArray(ctx, raw);
  if (res < 0 && JS_HasException(ctx)) {
    JS_FreeValue(ctx, JS_GetException(ctx));
  }
  if (had_exc) {
    JS_Throw(ctx, saved_exc);
  }
  return res > 0;
}

MOONBIT_FFI_EXPORT int32_t moonbit_quickjs_value_is_error(
  moonbit_quickjs_context_t *context,
  moonbit_quickjs_value_t *value
) {
  JSContext *ctx = moonbit_quickjs_require_context(context);
  JSValueConst raw = moonbit_quickjs_require_value(value);

  if (value->runtime_owner != context->runtime_owner) {
    return 0;
  }
  return JS_IsError(ctx, raw) != 0;
}

MOONBIT_FFI_EXPORT moonbit_quickjs_value_t *moonbit_quickjs_value_call(
  moonbit_quickjs_context_t *context,
  moonbit_quickjs_value_t *func,
  moonbit_quickjs_value_t *this_val,
  int32_t argc,
  moonbit_quickjs_value_t **argv
) {
  JSContext *ctx = moonbit_quickjs_require_context(context);
  JSValueConst raw_fn = moonbit_quickjs_require_value(func);
  JSValueConst raw_recv = moonbit_quickjs_require_value(this_val);
  JSValue fn;
  JSValue recv;
  JSValue stack_argv[8];
  JSValue *js_argv = NULL;
  JSValue result;
  int32_t i;

  if (argc < 0 || (argc > 0 && argv == NULL)) {
    JS_ThrowRangeError(ctx, "invalid argument list");
    return moonbit_quickjs_make_value(JS_EXCEPTION, context->runtime_owner);
  }
  if (func->runtime_owner != context->runtime_owner ||
      this_val->runtime_owner != context->runtime_owner) {
    JS_ThrowTypeError(ctx, "Value belongs to a different Runtime");
    return moonbit_quickjs_make_value(JS_EXCEPTION, context->runtime_owner);
  }
  if (argc > 0) {
    if ((size_t)argc > SIZE_MAX / sizeof(JSValue)) {
      JS_ThrowOutOfMemory(ctx);
      return moonbit_quickjs_make_value(JS_EXCEPTION, context->runtime_owner);
    }
    if (argc <= 8) {
      js_argv = stack_argv;
    } else {
      js_argv = malloc((size_t)argc * sizeof(JSValue));
      if (js_argv == NULL) {
        JS_ThrowOutOfMemory(ctx);
        return moonbit_quickjs_make_value(JS_EXCEPTION, context->runtime_owner);
      }
    }
    for (i = 0; i < argc; i++) {
      JSValueConst arg = moonbit_quickjs_require_value(argv[i]);
      if (argv[i]->runtime_owner != context->runtime_owner) {
        int32_t j;
        for (j = 0; j < i; j++) {
          JS_FreeValue(ctx, js_argv[j]);
        }
        if (js_argv != stack_argv) {
          free(js_argv);
        }
        JS_ThrowTypeError(ctx, "Value belongs to a different Runtime");
        return moonbit_quickjs_make_value(JS_EXCEPTION, context->runtime_owner);
      }
      /* Hold our own QuickJS refs across JS_Call so re-entrant host callbacks
       * calling Value::destroy() on caller handles cannot trigger UAF. */
      js_argv[i] = JS_DupValue(ctx, arg);
    }
  }
  fn = JS_DupValue(ctx, raw_fn);
  recv = JS_DupValue(ctx, raw_recv);
  result = JS_Call(ctx, fn, recv, (int)argc, js_argv);
  JS_FreeValue(ctx, recv);
  JS_FreeValue(ctx, fn);
  if (js_argv != NULL) {
    for (i = 0; i < argc; i++) {
      JS_FreeValue(ctx, js_argv[i]);
    }
    if (js_argv != stack_argv) {
      free(js_argv);
    }
  }
  return moonbit_quickjs_make_value(result, context->runtime_owner);
}
