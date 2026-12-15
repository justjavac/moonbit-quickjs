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

  free(context->module_states);
  context->module_states = NULL;
  context->module_state_count = 0;
  context->module_state_capacity = 0;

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
  wrapped->module_states = NULL;
  wrapped->module_state_count = 0;
  wrapped->module_state_capacity = 0;
  moonbit_incref(runtime_owner);
  JS_SetContextOpaque(context, wrapped);
  return wrapped;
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

static uint8_t moonbit_quickjs_get_module_state(
  moonbit_quickjs_context_t *owner,
  JSModuleDef *module
) {
  int32_t index;

  if (owner == NULL || module == NULL) {
    return 0;
  }
  for (index = 0; index < owner->module_state_count; index++) {
    if (owner->module_states[index].module == module) {
      return owner->module_states[index].state;
    }
  }
  return 0;
}

static void moonbit_quickjs_set_module_state(
  moonbit_quickjs_context_t *owner,
  JSModuleDef *module,
  uint8_t state
) {
  int32_t index;

  if (owner == NULL || module == NULL) {
    return;
  }
  for (index = 0; index < owner->module_state_count; index++) {
    if (owner->module_states[index].module == module) {
      owner->module_states[index].state = state;
      return;
    }
  }
  if (owner->module_state_count == owner->module_state_capacity) {
    int32_t next_cap;
    moonbit_quickjs_module_state_t *grown;
    if (owner->module_state_capacity > INT32_MAX / 2) {
      return;
    }
    next_cap = owner->module_state_capacity == 0
      ? 8
      : owner->module_state_capacity * 2;
    grown = realloc(
      owner->module_states,
      (size_t)next_cap * sizeof(moonbit_quickjs_module_state_t)
    );
    if (grown == NULL) {
      return;
    }
    owner->module_states = grown;
    owner->module_state_capacity = next_cap;
  }
  owner->module_states[owner->module_state_count].module = module;
  owner->module_states[owner->module_state_count].state = state;
  owner->module_state_count++;
}

static void moonbit_quickjs_rethrow_from_context(
  JSContext *dst,
  JSContext *src,
  const char *fallback
) {
  JSValue exc = JS_GetException(src);
  const char *name_str = NULL;
  const char *msg_str = NULL;
  JSValue name_val = JS_UNDEFINED;
  JSValue msg_val = JS_UNDEFINED;

  if (JS_IsError(src, exc)) {
    name_val = JS_GetPropertyStr(src, exc, "name");
    msg_val = JS_GetPropertyStr(src, exc, "message");
    if (!JS_IsException(name_val) && !JS_IsUndefined(name_val)) {
      name_str = JS_ToCString(src, name_val);
    } else if (JS_IsException(name_val)) {
      JS_FreeValue(src, JS_GetException(src));
    }
    if (!JS_IsException(msg_val) && !JS_IsUndefined(msg_val)) {
      msg_str = JS_ToCString(src, msg_val);
    } else if (JS_IsException(msg_val)) {
      JS_FreeValue(src, JS_GetException(src));
    }
  }

  if (msg_str == NULL) {
    msg_str = JS_ToCString(src, exc);
  }
  {
    const char *text = msg_str != NULL ? msg_str : fallback;
    if (name_str != NULL && strcmp(name_str, "SyntaxError") == 0) {
      JS_ThrowSyntaxError(dst, "%s", text);
    } else if (name_str != NULL && strcmp(name_str, "TypeError") == 0) {
      JS_ThrowTypeError(dst, "%s", text);
    } else if (name_str != NULL && strcmp(name_str, "RangeError") == 0) {
      JS_ThrowRangeError(dst, "%s", text);
    } else if (name_str != NULL && strcmp(name_str, "ReferenceError") == 0) {
      JS_ThrowReferenceError(dst, "%s", text);
    } else if (name_str != NULL && strcmp(name_str, "InternalError") == 0) {
      JS_ThrowInternalError(dst, "%s", text);
    } else {
      JSValue err = JS_NewError(dst);
      if (!JS_IsException(err)) {
        JSValue js_msg = JS_NewString(dst, text);
        if (JS_IsException(js_msg) ||
            JS_DefinePropertyValueStr(
              dst,
              err,
              "message",
              js_msg,
              JS_PROP_WRITABLE | JS_PROP_CONFIGURABLE
            ) < 0) {
          JS_FreeValue(dst, err);
        } else {
          JS_Throw(dst, err);
        }
      }
    }
  }

  if (name_str != NULL) {
    JS_FreeCString(src, name_str);
  }
  if (msg_str != NULL) {
    JS_FreeCString(src, msg_str);
  }
  JS_FreeValue(src, name_val);
  JS_FreeValue(src, msg_val);
  JS_FreeValue(src, exc);
}

static int moonbit_quickjs_compile_stub_init(JSContext *ctx, JSModuleDef *m) {
  (void)ctx;
  (void)m;
  return 0;
}

static JSModuleDef *moonbit_quickjs_compile_stub_loader(
  JSContext *ctx,
  const char *module_name,
  void *opaque
) {
  (void)opaque;
  return JS_NewCModule(ctx, module_name, moonbit_quickjs_compile_stub_init);
}

MOONBIT_FFI_EXPORT moonbit_bytes_t moonbit_quickjs_context_compile_bytecode(
  moonbit_quickjs_context_t *context,
  const char *code,
  int32_t code_len,
  const char *filename,
  int32_t is_module,
  int32_t *out_len
) {
  JSContext *ctx = moonbit_quickjs_require_context(context);
  JSRuntime *tmp_rt = NULL;
  JSContext *compile_ctx = ctx;
  JSValue compiled;
  int eval_flags;
  size_t len = 0;
  uint8_t *buf;
  moonbit_bytes_t bytes;

  if (is_module != 0) {
    /* QuickJS eagerly calls js_resolve_module even under
     * JS_EVAL_FLAG_COMPILE_ONLY, so compile modules inside an isolated
     * runtime with a stub module loader that lets arbitrary import graphs
     * (including forward, virtual, and circular imports) compile cleanly. */
    tmp_rt = JS_NewRuntime();
    if (tmp_rt == NULL) {
      JS_ThrowOutOfMemory(ctx);
      *out_len = -1;
      return moonbit_make_bytes_raw(0);
    }
    JS_SetStripInfo(tmp_rt, JS_GetStripInfo(JS_GetRuntime(ctx)));
    JS_SetModuleLoaderFunc(
      tmp_rt,
      NULL,
      moonbit_quickjs_compile_stub_loader,
      NULL
    );
    compile_ctx = JS_NewContext(tmp_rt);
    if (compile_ctx == NULL) {
      JS_FreeRuntime(tmp_rt);
      JS_ThrowOutOfMemory(ctx);
      *out_len = -1;
      return moonbit_make_bytes_raw(0);
    }
    eval_flags = JS_EVAL_TYPE_MODULE | JS_EVAL_FLAG_COMPILE_ONLY;
  } else {
    eval_flags = JS_EVAL_TYPE_GLOBAL | JS_EVAL_FLAG_COMPILE_ONLY;
  }

  compiled = JS_Eval(
    compile_ctx,
    code != NULL ? code : "",
    code_len > 0 ? (size_t)code_len : 0,
    filename != NULL ? filename : "<eval>",
    eval_flags
  );
  if (JS_IsException(compiled)) {
    if (tmp_rt != NULL) {
      moonbit_quickjs_rethrow_from_context(
        ctx,
        compile_ctx,
        "module compile error"
      );
      JS_FreeContext(compile_ctx);
      JS_FreeRuntime(tmp_rt);
    }
    *out_len = -1;
    return moonbit_make_bytes_raw(0);
  }

  buf = JS_WriteObject(compile_ctx, &len, compiled, JS_WRITE_OBJ_BYTECODE);
  JS_FreeValue(compile_ctx, compiled);
  if (buf == NULL) {
    if (tmp_rt != NULL) {
      moonbit_quickjs_rethrow_from_context(
        ctx,
        compile_ctx,
        "bytecode serialization failed"
      );
      JS_FreeContext(compile_ctx);
      JS_FreeRuntime(tmp_rt);
    }
    *out_len = -1;
    return moonbit_make_bytes_raw(0);
  }
  if (len > (size_t)INT32_MAX) {
    js_free(compile_ctx, buf);
    if (tmp_rt != NULL) {
      JS_FreeContext(compile_ctx);
      JS_FreeRuntime(tmp_rt);
    }
    JS_ThrowRangeError(ctx, "bytecode exceeds maximum MoonBit Bytes length");
    *out_len = -1;
    return moonbit_make_bytes_raw(0);
  }

  bytes = moonbit_make_bytes_raw((int32_t)len);
  if (len != 0) {
    memcpy(bytes, buf, len);
  }
  js_free(compile_ctx, buf);
  if (tmp_rt != NULL) {
    JS_FreeContext(compile_ctx);
    JS_FreeRuntime(tmp_rt);
  }
  *out_len = (int32_t)len;
  return bytes;
}

MOONBIT_FFI_EXPORT moonbit_bytes_t moonbit_quickjs_context_write_object_bytecode(
  moonbit_quickjs_context_t *context,
  moonbit_quickjs_value_t *value,
  int32_t *out_len
) {
  JSContext *ctx = moonbit_quickjs_require_context(context);
  JSValueConst raw = moonbit_quickjs_require_value(value);
  size_t len = 0;
  uint8_t *buf;
  moonbit_bytes_t bytes;

  if (value->runtime_owner != context->runtime_owner) {
    JS_ThrowTypeError(ctx, "Value belongs to a different Runtime");
    *out_len = -1;
    return moonbit_make_bytes_raw(0);
  }
  buf = JS_WriteObject(ctx, &len, raw, JS_WRITE_OBJ_BYTECODE);
  if (buf == NULL) {
    *out_len = -1;
    return moonbit_make_bytes_raw(0);
  }
  if (len > (size_t)INT32_MAX) {
    js_free(ctx, buf);
    JS_ThrowRangeError(ctx, "bytecode exceeds maximum MoonBit Bytes length");
    *out_len = -1;
    return moonbit_make_bytes_raw(0);
  }
  bytes = moonbit_make_bytes_raw((int32_t)len);
  if (len != 0) {
    memcpy(bytes, buf, len);
  }
  js_free(ctx, buf);
  *out_len = (int32_t)len;
  return bytes;
}

MOONBIT_FFI_EXPORT moonbit_quickjs_value_t *
moonbit_quickjs_context_read_object_bytecode(
  moonbit_quickjs_context_t *context,
  moonbit_bytes_t bytecode,
  int32_t bytecode_len,
  int32_t rom_data
) {
  JSContext *ctx = moonbit_quickjs_require_context(context);
  int flags = JS_READ_OBJ_BYTECODE;
  int pinned = 0;
  JSValue value;

  if (bytecode == NULL || bytecode_len <= 0) {
    JS_ThrowSyntaxError(ctx, "empty bytecode buffer");
    return moonbit_quickjs_make_value(JS_EXCEPTION, context->runtime_owner);
  }
  if (rom_data != 0) {
    if (moonbit_quickjs_runtime_pin_rom_buffer(
          context->runtime_owner,
          bytecode
        ) < 0) {
      JS_ThrowOutOfMemory(ctx);
      return moonbit_quickjs_make_value(JS_EXCEPTION, context->runtime_owner);
    }
    pinned = 1;
    flags |= JS_READ_OBJ_ROM_DATA;
  }
  value = JS_ReadObject(
    ctx,
    (const uint8_t *)bytecode,
    (size_t)bytecode_len,
    flags
  );
  if (JS_IsException(value) && pinned &&
      context->runtime_owner->rom_buffer_count > 0) {
    moonbit_decref(
      context->runtime_owner->rom_buffers
        [--context->runtime_owner->rom_buffer_count]
    );
  }
  return moonbit_quickjs_make_value(value, context->runtime_owner);
}

MOONBIT_FFI_EXPORT moonbit_quickjs_value_t *moonbit_quickjs_context_eval_function(
  moonbit_quickjs_context_t *context,
  moonbit_quickjs_value_t *func_obj
) {
  JSContext *ctx = moonbit_quickjs_require_context(context);
  moonbit_quickjs_context_t *owner = JS_GetContextOpaque(ctx);
  JSValueConst raw = moonbit_quickjs_require_value(func_obj);
  JSModuleDef *module = NULL;
  JSValue value;

  if (func_obj->runtime_owner != context->runtime_owner) {
    JS_ThrowTypeError(ctx, "Value belongs to a different Runtime");
    return moonbit_quickjs_make_value(JS_EXCEPTION, context->runtime_owner);
  }
  if (JS_VALUE_GET_TAG(raw) == JS_TAG_MODULE) {
    module = (JSModuleDef *)JS_VALUE_GET_PTR(raw);
    if (moonbit_quickjs_get_module_state(owner, module) ==
        MOONBIT_QUICKJS_MODULE_FAILED) {
      JS_ThrowTypeError(
        ctx,
        "ES module failed to resolve or link and cannot be re-evaluated"
      );
      return moonbit_quickjs_make_value(JS_EXCEPTION, context->runtime_owner);
    }
    if (JS_ResolveModule(ctx, raw) < 0) {
      moonbit_quickjs_set_module_state(
        owner,
        module,
        MOONBIT_QUICKJS_MODULE_FAILED
      );
      return moonbit_quickjs_make_value(JS_EXCEPTION, context->runtime_owner);
    }
    if (moonbit_quickjs_set_import_meta(ctx, raw, 1) < 0) {
      moonbit_quickjs_set_module_state(
        owner,
        module,
        MOONBIT_QUICKJS_MODULE_FAILED
      );
      return moonbit_quickjs_make_value(JS_EXCEPTION, context->runtime_owner);
    }
  }
  /* JS_EvalFunction consumes its argument, so duplicate first to keep the
   * caller's MoonBit Value handle valid (e.g., for module_namespace()). */
  value = JS_EvalFunction(ctx, JS_DupValue(ctx, raw));
  if (module != NULL) {
    moonbit_quickjs_set_module_state(
      owner,
      module,
      JS_IsException(value)
        ? MOONBIT_QUICKJS_MODULE_FAILED
        : MOONBIT_QUICKJS_MODULE_EVALUATED
    );
  }
  return moonbit_quickjs_make_value(value, context->runtime_owner);
}

MOONBIT_FFI_EXPORT moonbit_quickjs_value_t *
moonbit_quickjs_context_module_namespace(
  moonbit_quickjs_context_t *context,
  moonbit_quickjs_value_t *module_value
) {
  JSContext *ctx = moonbit_quickjs_require_context(context);
  moonbit_quickjs_context_t *owner = JS_GetContextOpaque(ctx);
  JSValueConst raw = moonbit_quickjs_require_value(module_value);
  JSModuleDef *module;

  if (module_value->runtime_owner != context->runtime_owner) {
    JS_ThrowTypeError(ctx, "Value belongs to a different Runtime");
    return moonbit_quickjs_make_value(JS_EXCEPTION, context->runtime_owner);
  }
  if (JS_VALUE_GET_TAG(raw) != JS_TAG_MODULE) {
    JS_ThrowTypeError(ctx, "value is not an ES module");
    return moonbit_quickjs_make_value(JS_EXCEPTION, context->runtime_owner);
  }
  module = (JSModuleDef *)JS_VALUE_GET_PTR(raw);
  if (moonbit_quickjs_get_module_state(owner, module) !=
      MOONBIT_QUICKJS_MODULE_EVALUATED) {
    JS_ThrowTypeError(ctx, "ES module has not been evaluated");
    return moonbit_quickjs_make_value(JS_EXCEPTION, context->runtime_owner);
  }
  return moonbit_quickjs_make_value(
    JS_GetModuleNamespace(ctx, module),
    context->runtime_owner
  );
}
