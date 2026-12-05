#include "stub_internal.h"

static JSModuleDef *moonbit_quickjs_module_loader(
  JSContext *ctx,
  const char *module_name,
  void *opaque
) {
  moonbit_quickjs_context_t *context_wrapper = JS_GetContextOpaque(ctx);
  moonbit_quickjs_runtime_t *runtime;
  moonbit_bytes_t name;
  moonbit_bytes_t source;
  const char *source_text;
  JSValue module_value;

  (void)opaque;
  if (context_wrapper == NULL ||
      context_wrapper->magic != MOONBIT_QUICKJS_CONTEXT_MAGIC) {
    JS_ThrowTypeError(ctx, "module loader has no context");
    return NULL;
  }
  runtime = context_wrapper->runtime_owner;
  if (runtime == NULL || runtime->module_dispatch == NULL ||
      runtime->module_handler == NULL) {
    JS_ThrowReferenceError(ctx, "no module loader is registered");
    return NULL;
  }

  name = moonbit_quickjs_copy_cstring_len(module_name, strlen(module_name));
  source = runtime->module_dispatch(runtime->module_handler, name);
  moonbit_decref(name);
  source_text = (const char *)source;
  if (source_text == NULL || source_text[0] == '\0') {
    if (source != NULL) {
      moonbit_decref(source);
    }
    JS_ThrowReferenceError(ctx, "module not found");
    return NULL;
  }

  module_value = JS_Eval(
    ctx,
    source_text,
    strlen(source_text),
    module_name,
    JS_EVAL_TYPE_MODULE | JS_EVAL_FLAG_COMPILE_ONLY
  );
  moonbit_decref(source);
  if (JS_IsException(module_value)) {
    return NULL;
  }
  /* JS_Eval returns a module value with an extra reference; the linker takes
   * ownership of the module definition itself. */
  JSModuleDef *module = (JSModuleDef *)JS_VALUE_GET_PTR(module_value);
  JS_FreeValue(ctx, module_value);
  return module;
}

MOONBIT_FFI_EXPORT int32_t moonbit_quickjs_runtime_set_module_loader(
  moonbit_quickjs_runtime_t *runtime,
  moonbit_quickjs_module_dispatch_fn dispatch,
  moonbit_quickjs_host_handler_t handler
) {
  JSRuntime *rt = moonbit_quickjs_require_runtime(runtime);

  if (dispatch == NULL || handler == NULL) {
    return -1;
  }
  JS_SetModuleLoaderFunc(rt, NULL, moonbit_quickjs_module_loader, NULL);
  moonbit_incref(handler);
  if (runtime->module_handler != NULL) {
    moonbit_decref(runtime->module_handler);
  }
  runtime->module_dispatch = dispatch;
  runtime->module_handler = handler;
  return 0;
}
