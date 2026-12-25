#include "stub_internal.h"

static char *moonbit_quickjs_collapse_virtual_path(
  JSContext *ctx,
  const char *raw
) {
  size_t len = strlen(raw);
  char *buf = js_malloc(ctx, len + 2);
  char **parts = NULL;
  size_t part_cap = 16;
  size_t part_count = 0;
  int has_leading_slash = 0;
  const char *p = raw;
  char *out;

  if (buf == NULL) {
    return NULL;
  }

  if (*p == '/') {
    has_leading_slash = 1;
    while (*p == '/') {
      p++;
    }
  }

  parts = malloc(part_cap * sizeof(char *));
  if (parts == NULL) {
    js_free(ctx, buf);
    JS_ThrowOutOfMemory(ctx);
    return NULL;
  }

  while (*p != '\0') {
    const char *start = p;
    size_t seg_len;
    while (*p != '\0' && *p != '/') {
      p++;
    }
    seg_len = (size_t)(p - start);
    while (*p == '/') {
      p++;
    }
    if (seg_len == 0 || (seg_len == 1 && start[0] == '.')) {
      continue;
    }
    if (seg_len == 2 && start[0] == '.' && start[1] == '.') {
      if (part_count > 0 && strcmp(parts[part_count - 1], "..") != 0) {
        free(parts[--part_count]);
      } else if (!has_leading_slash) {
        if (part_count == part_cap) {
          char **grown = realloc(parts, part_cap * 2 * sizeof(char *));
          if (grown == NULL) {
            goto oom;
          }
          parts = grown;
          part_cap *= 2;
        }
        parts[part_count] = moonbit_quickjs_copy_cstring("..");
        if (parts[part_count] == NULL) {
          goto oom;
        }
        part_count++;
      }
      continue;
    }
    if (part_count == part_cap) {
      char **grown = realloc(parts, part_cap * 2 * sizeof(char *));
      if (grown == NULL) {
        goto oom;
      }
      parts = grown;
      part_cap *= 2;
    }
    char *seg = malloc(seg_len + 1);
    if (seg == NULL) {
      goto oom;
    }
    memcpy(seg, start, seg_len);
    seg[seg_len] = '\0';
    parts[part_count++] = seg;
  }

  out = buf;
  if (has_leading_slash) {
    *out++ = '/';
  }
  for (size_t i = 0; i < part_count; i++) {
    size_t seg_len = strlen(parts[i]);
    if (i > 0) {
      *out++ = '/';
    }
    memcpy(out, parts[i], seg_len);
    out += seg_len;
    free(parts[i]);
  }
  *out = '\0';
  free(parts);
  return buf;

oom:
  for (size_t i = 0; i < part_count; i++) {
    free(parts[i]);
  }
  free(parts);
  js_free(ctx, buf);
  JS_ThrowOutOfMemory(ctx);
  return NULL;
}

static char *moonbit_quickjs_virtual_module_normalize(
  JSContext *ctx,
  const char *module_base_name,
  const char *module_name,
  void *opaque
) {
  (void)opaque;
  if (module_name == NULL) {
    return js_strdup(ctx, "");
  }
  /* Preserve bare specifiers (e.g. "node:buffer", "virtual:entry", "pkg/sub")
   * as-is; only resolve explicit relative or root-relative paths. */
  if (module_name[0] == '/') {
    return moonbit_quickjs_collapse_virtual_path(ctx, module_name);
  }
  if (module_name[0] == '.' &&
      (module_name[1] == '/' ||
       (module_name[1] == '.' && module_name[2] == '/'))) {
    const char *base = module_base_name != NULL ? module_base_name : "";
    const char *scheme_sep = strstr(base, "://");
    const char *path_base = base;
    size_t prefix_len = 0;

    /* Preserve URL scheme + authority (e.g. "file://", "https://host")
     * verbatim while collapsing only the path portion. */
    if (scheme_sep != NULL) {
      const char *after_scheme = scheme_sep + 3;
      const char *path_start = strchr(after_scheme, '/');
      if (path_start != NULL) {
        prefix_len = (size_t)(path_start - base);
        path_base = path_start;
      } else {
        prefix_len = strlen(base);
        path_base = "/";
      }
    }

    {
      const char *slash = strrchr(path_base, '/');
      size_t dir_len = slash != NULL ? (size_t)(slash - path_base + 1) : 0;
      size_t name_len = strlen(module_name);
      char *joined = malloc(dir_len + name_len + 1);
      char *collapsed;
      if (joined == NULL) {
        JS_ThrowOutOfMemory(ctx);
        return NULL;
      }
      if (dir_len > 0) {
        memcpy(joined, path_base, dir_len);
      }
      memcpy(joined + dir_len, module_name, name_len + 1);
      collapsed = moonbit_quickjs_collapse_virtual_path(ctx, joined);
      free(joined);
      if (collapsed == NULL || prefix_len == 0) {
        return collapsed;
      }
      {
        size_t collapsed_len = strlen(collapsed);
        char *combined = js_malloc(ctx, prefix_len + collapsed_len + 1);
        if (combined == NULL) {
          js_free(ctx, collapsed);
          return NULL;
        }
        memcpy(combined, base, prefix_len);
        memcpy(combined + prefix_len, collapsed, collapsed_len + 1);
        js_free(ctx, collapsed);
        return combined;
      }
    }
  }
  return js_strdup(ctx, module_name);
}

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
  if (moonbit_quickjs_set_import_meta(ctx, module_value, 0) < 0) {
    JS_FreeValue(ctx, module_value);
    return NULL;
  }
  /* JS_Eval returns a module value with an extra reference; the linker takes
   * ownership of the module definition itself. */
  JSModuleDef *module = (JSModuleDef *)JS_VALUE_GET_PTR(module_value);
  JS_FreeValue(ctx, module_value);
  return module;
}

static JSModuleDef *moonbit_quickjs_bytecode_module_loader(
  JSContext *ctx,
  const char *module_name,
  void *opaque
) {
  moonbit_quickjs_context_t *context_wrapper = JS_GetContextOpaque(ctx);
  moonbit_quickjs_runtime_t *runtime;
  moonbit_bytes_t name;
  moonbit_bytes_t bytecode;
  int32_t bytecode_len;
  int read_flags;
  int pinned = 0;
  JSValue module_value;

  (void)opaque;
  if (context_wrapper == NULL ||
      context_wrapper->magic != MOONBIT_QUICKJS_CONTEXT_MAGIC) {
    JS_ThrowTypeError(ctx, "module loader has no context");
    return NULL;
  }
  runtime = context_wrapper->runtime_owner;
  if (runtime == NULL || runtime->bytecode_module_dispatch == NULL ||
      runtime->bytecode_module_handler == NULL) {
    JS_ThrowReferenceError(ctx, "no bytecode module loader is registered");
    return NULL;
  }

  name = moonbit_quickjs_copy_cstring_len(module_name, strlen(module_name));
  bytecode = runtime->bytecode_module_dispatch(
    runtime->bytecode_module_handler,
    name
  );
  moonbit_decref(name);
  if (bytecode == NULL) {
    JS_ThrowReferenceError(ctx, "module not found: %s", module_name);
    return NULL;
  }
  bytecode_len = Moonbit_array_length(bytecode);
  if (bytecode_len <= 0) {
    moonbit_decref(bytecode);
    JS_ThrowReferenceError(ctx, "module not found: %s", module_name);
    return NULL;
  }

  read_flags = JS_READ_OBJ_BYTECODE;
  if (runtime->bytecode_module_rom_data != 0) {
    if (moonbit_quickjs_runtime_pin_rom_buffer(runtime, bytecode) < 0) {
      moonbit_decref(bytecode);
      JS_ThrowOutOfMemory(ctx);
      return NULL;
    }
    pinned = 1;
    read_flags |= JS_READ_OBJ_ROM_DATA;
  }

  module_value = JS_ReadObject(
    ctx,
    (const uint8_t *)bytecode,
    (size_t)bytecode_len,
    read_flags
  );
  moonbit_decref(bytecode);
  if (JS_IsException(module_value)) {
    if (pinned && runtime->rom_buffer_count > 0) {
      moonbit_decref(runtime->rom_buffers[--runtime->rom_buffer_count]);
    }
    return NULL;
  }
  if (JS_VALUE_GET_TAG(module_value) != JS_TAG_MODULE) {
    JS_FreeValue(ctx, module_value);
    if (pinned && runtime->rom_buffer_count > 0) {
      moonbit_decref(runtime->rom_buffers[--runtime->rom_buffer_count]);
    }
    JS_ThrowTypeError(ctx, "bytecode for '%s' is not an ES module", module_name);
    return NULL;
  }

  /* Verify the compiled module's embedded name matches the normalized
   * specifier so QuickJS's loaded_modules table preserves ESM singleton
   * semantics and circular imports do not recurse infinitely. Note: do not
   * unpin rom_buffers on post-JS_ReadObject errors because `module` is already
   * registered in ctx->loaded_modules until js_free_modules runs. */
  {
    JSModuleDef *module = (JSModuleDef *)JS_VALUE_GET_PTR(module_value);
    JSAtom loaded_atom = JS_GetModuleName(ctx, module);
    const char *loaded_name = JS_AtomToCString(ctx, loaded_atom);
    JS_FreeAtom(ctx, loaded_atom);
    if (loaded_name == NULL) {
      JS_FreeValue(ctx, module_value);
      return NULL;
    }
    if (strcmp(loaded_name, module_name) != 0) {
      JS_ThrowSyntaxError(
        ctx,
        "bytecode module name '%s' does not match requested specifier '%s'",
        loaded_name,
        module_name
      );
      JS_FreeCString(ctx, loaded_name);
      JS_FreeValue(ctx, module_value);
      return NULL;
    }
    JS_FreeCString(ctx, loaded_name);
    if (moonbit_quickjs_set_import_meta(ctx, module_value, 0) < 0) {
      JS_FreeValue(ctx, module_value);
      return NULL;
    }
    JS_FreeValue(ctx, module_value);
    return module;
  }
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
  if (runtime->module_base_dir != NULL) {
    free(runtime->module_base_dir);
    runtime->module_base_dir = NULL;
  }
  moonbit_incref(handler);
  moonbit_quickjs_clear_callback_loaders(runtime);
  runtime->module_dispatch = dispatch;
  runtime->module_handler = handler;
  JS_SetModuleLoaderFunc(
    rt,
    moonbit_quickjs_virtual_module_normalize,
    moonbit_quickjs_module_loader,
    NULL
  );
  return 0;
}

MOONBIT_FFI_EXPORT int32_t moonbit_quickjs_runtime_set_bytecode_module_loader(
  moonbit_quickjs_runtime_t *runtime,
  moonbit_quickjs_module_dispatch_fn dispatch,
  moonbit_quickjs_host_handler_t handler,
  int32_t rom_data
) {
  JSRuntime *rt = moonbit_quickjs_require_runtime(runtime);

  if (dispatch == NULL || handler == NULL) {
    return -1;
  }
  if (runtime->module_base_dir != NULL) {
    free(runtime->module_base_dir);
    runtime->module_base_dir = NULL;
  }
  moonbit_incref(handler);
  moonbit_quickjs_clear_callback_loaders(runtime);
  runtime->bytecode_module_dispatch = dispatch;
  runtime->bytecode_module_handler = handler;
  runtime->bytecode_module_rom_data = rom_data != 0 ? 1 : 0;
  JS_SetModuleLoaderFunc(
    rt,
    moonbit_quickjs_virtual_module_normalize,
    moonbit_quickjs_bytecode_module_loader,
    NULL
  );
  return 0;
}
