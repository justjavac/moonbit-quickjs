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
