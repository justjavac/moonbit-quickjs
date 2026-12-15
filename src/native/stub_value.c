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

static int moonbit_quickjs_error_message_equals(
  JSContext *ctx,
  JSValueConst exc,
  const char *expected
) {
  JSValue msg = JS_GetPropertyStr(ctx, exc, "message");
  const char *text;
  int eq = 0;

  if (JS_IsException(msg)) {
    JS_FreeValue(ctx, JS_GetException(ctx));
    return 0;
  }
  text = JS_ToCString(ctx, msg);
  if (text != NULL) {
    eq = strcmp(text, expected) == 0;
    JS_FreeCString(ctx, text);
  }
  JS_FreeValue(ctx, msg);
  return eq;
}

MOONBIT_FFI_EXPORT int32_t moonbit_quickjs_value_is_array_buffer(
  moonbit_quickjs_context_t *context,
  moonbit_quickjs_value_t *value
) {
  JSContext *ctx = moonbit_quickjs_require_context(context);
  JSValueConst raw = moonbit_quickjs_require_value(value);
  size_t len = 0;
  int had_exc;
  JSValue saved_exc = JS_UNDEFINED;
  uint8_t *ptr;
  int32_t ok;

  if (!JS_IsObject(raw)) {
    return 0;
  }
  had_exc = JS_HasException(ctx);
  if (had_exc) {
    saved_exc = JS_GetException(ctx);
  }
  ptr = JS_GetArrayBuffer(ctx, &len, raw);
  ok = !(ptr == NULL && JS_HasException(ctx));
  if (!ok) {
    JS_FreeValue(ctx, JS_GetException(ctx));
  }
  if (had_exc) {
    JS_Throw(ctx, saved_exc);
  }
  return ok;
}

MOONBIT_FFI_EXPORT int32_t moonbit_quickjs_value_is_typed_array(
  moonbit_quickjs_context_t *context,
  moonbit_quickjs_value_t *value
) {
  JSContext *ctx = moonbit_quickjs_require_context(context);
  JSValueConst raw = moonbit_quickjs_require_value(value);
  int had_exc;
  JSValue saved_exc = JS_UNDEFINED;
  JSValue ab;
  int32_t ok;

  if (!JS_IsObject(raw)) {
    return 0;
  }
  had_exc = JS_HasException(ctx);
  if (had_exc) {
    saved_exc = JS_GetException(ctx);
  }
  ab = JS_GetTypedArrayBuffer(ctx, raw, NULL, NULL, NULL);
  if (JS_IsException(ab)) {
    JS_FreeValue(ctx, JS_GetException(ctx));
    ok = 0;
  } else {
    JS_FreeValue(ctx, ab);
    ok = 1;
  }
  if (had_exc) {
    JS_Throw(ctx, saved_exc);
  }
  return ok;
}

MOONBIT_FFI_EXPORT moonbit_bytes_t moonbit_quickjs_value_to_binary_bytes(
  moonbit_quickjs_context_t *context,
  moonbit_quickjs_value_t *value,
  int32_t *out_len
) {
  JSContext *ctx = moonbit_quickjs_require_context(context);
  JSValueConst raw = moonbit_quickjs_require_value(value);
  size_t byte_offset = 0;
  size_t byte_length = 0;
  size_t ab_len = 0;
  uint8_t *ab_ptr = NULL;
  int had_exc;
  JSValue saved_exc = JS_UNDEFINED;
  JSValue ta_ab;
  JSValue ta_exc;
  moonbit_bytes_t bytes;

  if (!JS_IsObject(raw)) {
    JS_ThrowTypeError(ctx, "expected an attached ArrayBuffer or TypedArray");
    *out_len = -1;
    return moonbit_make_bytes_raw(0);
  }

  had_exc = JS_HasException(ctx);
  if (had_exc) {
    saved_exc = JS_GetException(ctx);
  }

  ta_ab = JS_GetTypedArrayBuffer(ctx, raw, &byte_offset, &byte_length, NULL);
  if (!JS_IsException(ta_ab)) {
    ab_ptr = JS_GetArrayBuffer(ctx, &ab_len, ta_ab);
    if (ab_ptr == NULL && JS_HasException(ctx)) {
      JS_FreeValue(ctx, ta_ab);
      if (had_exc) {
        JS_FreeValue(ctx, saved_exc);
      }
      *out_len = -1;
      return moonbit_make_bytes_raw(0);
    }
    if (byte_offset > ab_len || byte_length > ab_len - byte_offset ||
        byte_length > (size_t)INT32_MAX) {
      JS_FreeValue(ctx, ta_ab);
      if (had_exc) {
        JS_FreeValue(ctx, saved_exc);
      }
      JS_ThrowRangeError(ctx, "typed array view exceeds buffer bounds");
      *out_len = -1;
      return moonbit_make_bytes_raw(0);
    }
    bytes = moonbit_make_bytes_raw((int32_t)byte_length);
    if (byte_length > 0 && ab_ptr != NULL) {
      memcpy(bytes, ab_ptr + byte_offset, byte_length);
    }
    JS_FreeValue(ctx, ta_ab);
    if (had_exc) {
      JS_Throw(ctx, saved_exc);
    }
    *out_len = (int32_t)byte_length;
    return bytes;
  }

  /* Hold the TypedArray error so detached/OOB TypedArrays keep their error
   * message instead of being masked by "ArrayBuffer object expected". */
  ta_exc = JS_GetException(ctx);

  ab_ptr = JS_GetArrayBuffer(ctx, &ab_len, raw);
  if (ab_ptr == NULL && JS_HasException(ctx)) {
    JSValue ab_exc = JS_GetException(ctx);
    if (had_exc) {
      JS_FreeValue(ctx, saved_exc);
    }
    if (!moonbit_quickjs_error_message_equals(ctx, ta_exc, "not a TypedArray")) {
      JS_FreeValue(ctx, ab_exc);
      JS_Throw(ctx, ta_exc);
    } else {
      JS_FreeValue(ctx, ta_exc);
      JS_Throw(ctx, ab_exc);
    }
    *out_len = -1;
    return moonbit_make_bytes_raw(0);
  }
  JS_FreeValue(ctx, ta_exc);

  if (ab_len > (size_t)INT32_MAX) {
    if (had_exc) {
      JS_FreeValue(ctx, saved_exc);
    }
    JS_ThrowRangeError(ctx, "ArrayBuffer exceeds maximum MoonBit Bytes length");
    *out_len = -1;
    return moonbit_make_bytes_raw(0);
  }
  bytes = moonbit_make_bytes_raw((int32_t)ab_len);
  if (ab_len > 0 && ab_ptr != NULL) {
    memcpy(bytes, ab_ptr, ab_len);
  }
  if (had_exc) {
    JS_Throw(ctx, saved_exc);
  }
  *out_len = (int32_t)ab_len;
  return bytes;
}
