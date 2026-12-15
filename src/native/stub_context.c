#include "stub_internal.h"

void moonbit_quickjs_context_finalize(void *self) {
  moonbit_quickjs_context_t *context = self;
  moonbit_quickjs_host_callback_t *host_callbacks;
  int32_t host_callback_count;
  moonbit_quickjs_value_host_callback_t *value_host_callbacks;
  int32_t value_host_callback_count;
  int32_t index;

  if (context == NULL || context->magic != MOONBIT_QUICKJS_CONTEXT_MAGIC) {
    return;
  }
  context->magic = 0;

  host_callbacks = context->host_callbacks;
  host_callback_count = context->host_callback_count;
  context->host_callbacks = NULL;
  context->host_callback_count = 0;
  context->host_callback_capacity = 0;

  value_host_callbacks = context->value_host_callbacks;
  value_host_callback_count = context->value_host_callback_count;
  context->value_host_callbacks = NULL;
  context->value_host_callback_count = 0;
  context->value_host_callback_capacity = 0;

  for (index = 0; index < host_callback_count; index++) {
    moonbit_quickjs_host_callback_release(&host_callbacks[index]);
  }
  free(host_callbacks);

  for (index = 0; index < value_host_callback_count; index++) {
    moonbit_quickjs_value_host_callback_release(&value_host_callbacks[index]);
  }
  free(value_host_callbacks);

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
  wrapped->value_host_callbacks = NULL;
  wrapped->value_host_callback_count = 0;
  wrapped->value_host_callback_capacity = 0;
  moonbit_incref(runtime_owner);
  JS_SetContextOpaque(context, wrapped);
  return wrapped;
}

moonbit_quickjs_context_t *moonbit_quickjs_make_context_alias(
  moonbit_quickjs_context_t *source
) {
  moonbit_quickjs_context_t *alias;

  if (source == NULL || source->magic != MOONBIT_QUICKJS_CONTEXT_MAGIC) {
    abort();
  }
  alias = moonbit_make_external_object(
    moonbit_quickjs_context_finalize,
    sizeof(moonbit_quickjs_context_t)
  );
  alias->magic = MOONBIT_QUICKJS_CONTEXT_MAGIC;
  alias->owns_context = 0;
  alias->context = source->context;
  alias->runtime_owner = source->runtime_owner;
  alias->host_callbacks = NULL;
  alias->host_callback_count = 0;
  alias->host_callback_capacity = 0;
  alias->value_host_callbacks = NULL;
  alias->value_host_callback_count = 0;
  alias->value_host_callback_capacity = 0;
  moonbit_incref(alias->runtime_owner);
  return alias;
}

MOONBIT_FFI_EXPORT moonbit_quickjs_context_t *moonbit_quickjs_context_new(
  moonbit_quickjs_runtime_t *runtime
) {
  JSRuntime *rt = moonbit_quickjs_require_runtime(runtime);
  return moonbit_quickjs_make_context(JS_NewContext(rt), runtime);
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
    return JS_AddIntrinsicPromise(ctx);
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
