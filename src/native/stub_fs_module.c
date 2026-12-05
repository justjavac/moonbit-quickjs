#include "stub_internal.h"

/* Filesystem ES module loader adapted from PR #2. */

static char *moonbit_quickjs_strdup(const char *str) {
  size_t len = strlen(str);
  char *copy = malloc(len + 1);
  if (copy != NULL) {
    memcpy(copy, str, len + 1);
  }
  return copy;
}

/* `base_dir` comes from MoonBit as a byte array with a trailing NUL. The
 * explicit length keeps embedded NULs from truncating the directory. */
static char *moonbit_quickjs_strdup_len(const char *bytes, int32_t len) {
  size_t copy_len = len > 0 ? (size_t)len : 0;
  char *copy = malloc(copy_len + 1);
  if (copy != NULL) {
    if (copy_len != 0) {
      memcpy(copy, bytes, copy_len);
    }
    copy[copy_len] = '\0';
  }
  return copy;
}

static void moonbit_quickjs_clear_callback_loader(
  moonbit_quickjs_runtime_t *runtime
) {
  if (runtime->module_handler != NULL) {
    moonbit_decref(runtime->module_handler);
    runtime->module_handler = NULL;
  }
  runtime->module_dispatch = NULL;
}

static void moonbit_quickjs_normalize_slashes(char *path) {
  for (; *path != '\0'; path++) {
    if (*path == '\\') {
      *path = '/';
    }
  }
}

static int moonbit_quickjs_is_absolute_path(const char *path) {
  if (path[0] == '/') {
    return 1;
  }
  if (((path[0] >= 'A' && path[0] <= 'Z') ||
       (path[0] >= 'a' && path[0] <= 'z')) &&
      path[1] == ':' && (path[2] == '/' || path[2] == '\\')) {
    return 1;
  }
  return 0;
}

static char *moonbit_quickjs_collapse_path(JSContext *ctx, const char *raw) {
  size_t len = strlen(raw);
  char *buf = js_malloc(ctx, len + 2);
  char **parts = NULL;
  size_t part_cap = 0;
  size_t part_count = 0;
  int has_leading_slash = 0;
  char drive_prefix[3] = { 0, 0, 0 };
  const char *p = raw;
  char *out;

  if (buf == NULL) {
    return NULL;
  }

  if (((p[0] >= 'A' && p[0] <= 'Z') || (p[0] >= 'a' && p[0] <= 'z')) &&
      p[1] == ':') {
    drive_prefix[0] = p[0];
    drive_prefix[1] = ':';
    p += 2;
  }
  if (*p == '/') {
    has_leading_slash = 1;
    while (*p == '/') {
      p++;
    }
  }

  part_cap = 16;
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
        parts[part_count] = moonbit_quickjs_strdup("..");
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

  goto assembled;

oom:
  for (size_t i = 0; i < part_count; i++) {
    free(parts[i]);
  }
  free(parts);
  js_free(ctx, buf);
  JS_ThrowOutOfMemory(ctx);
  return NULL;

assembled:
  out = buf;
  if (drive_prefix[0] != '\0') {
    *out++ = drive_prefix[0];
    *out++ = drive_prefix[1];
  }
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
  if (out == buf) {
    *out++ = '.';
  }
  *out = '\0';
  free(parts);
  return buf;
}

static char *moonbit_quickjs_module_normalize(
  JSContext *ctx,
  const char *module_base_name,
  const char *module_name,
  void *opaque
) {
  moonbit_quickjs_runtime_t *rt_wrap = opaque;
  char *norm_name = moonbit_quickjs_strdup(module_name);
  char *norm_base = moonbit_quickjs_strdup(
    module_base_name != NULL ? module_base_name : ""
  );
  char *combined = NULL;
  char *result = NULL;

  if (norm_name == NULL || norm_base == NULL) {
    free(norm_name);
    free(norm_base);
    JS_ThrowOutOfMemory(ctx);
    return NULL;
  }

  moonbit_quickjs_normalize_slashes(norm_name);
  moonbit_quickjs_normalize_slashes(norm_base);

  if (moonbit_quickjs_is_absolute_path(norm_name)) {
    result = moonbit_quickjs_collapse_path(ctx, norm_name);
    free(norm_name);
    free(norm_base);
    return result;
  }

  const char *dir_src = NULL;
  size_t dir_len = 0;
  char *last_slash = strrchr(norm_base, '/');
  if (last_slash != NULL) {
    dir_src = norm_base;
    dir_len = (size_t)(last_slash - norm_base);
  } else if (rt_wrap != NULL && rt_wrap->module_base_dir != NULL &&
             rt_wrap->module_base_dir[0] != '\0') {
    dir_src = rt_wrap->module_base_dir;
    dir_len = strlen(dir_src);
  }

  if (dir_src != NULL && dir_len > 0) {
    size_t name_len = strlen(norm_name);
    combined = malloc(dir_len + 1 + name_len + 1);
    if (combined == NULL) {
      free(norm_name);
      free(norm_base);
      JS_ThrowOutOfMemory(ctx);
      return NULL;
    }
    memcpy(combined, dir_src, dir_len);
    combined[dir_len] = '/';
    memcpy(combined + dir_len + 1, norm_name, name_len + 1);
    result = moonbit_quickjs_collapse_path(ctx, combined);
    free(combined);
  } else {
    result = moonbit_quickjs_collapse_path(ctx, norm_name);
  }

  free(norm_name);
  free(norm_base);
  return result;
}

static uint8_t *moonbit_quickjs_read_file(
  JSContext *ctx,
  size_t *out_len,
  const char *filename
) {
  FILE *fp = fopen(filename, "rb");
  long file_size;
  uint8_t *buf;
  size_t read_len;

  if (fp == NULL) {
    return NULL;
  }
  if (fseek(fp, 0, SEEK_END) != 0) {
    fclose(fp);
    return NULL;
  }
  file_size = ftell(fp);
  if (file_size < 0 || fseek(fp, 0, SEEK_SET) != 0) {
    fclose(fp);
    return NULL;
  }
  buf = js_malloc(ctx, (size_t)file_size + 1);
  if (buf == NULL) {
    fclose(fp);
    return NULL;
  }
  read_len = file_size > 0 ? fread(buf, 1, (size_t)file_size, fp) : 0;
  fclose(fp);
  buf[read_len] = '\0';
  *out_len = read_len;
  return buf;
}

int moonbit_quickjs_set_import_meta(
  JSContext *ctx,
  JSValueConst func_val,
  int is_main
) {
  JSModuleDef *m;
  JSAtom module_name_atom;
  const char *module_name;
  JSValue meta_obj;
  size_t name_len;
  char *url_buf;

  if (JS_VALUE_GET_TAG(func_val) != JS_TAG_MODULE) {
    return 0;
  }
  m = JS_VALUE_GET_PTR(func_val);
  module_name_atom = JS_GetModuleName(ctx, m);
  module_name = JS_AtomToCString(ctx, module_name_atom);
  JS_FreeAtom(ctx, module_name_atom);
  if (module_name == NULL) {
    return -1;
  }

  name_len = strlen(module_name);
  url_buf = malloc(name_len + 16);
  if (url_buf == NULL) {
    JS_FreeCString(ctx, module_name);
    return -1;
  }
  if (strstr(module_name, "://") != NULL) {
    memcpy(url_buf, module_name, name_len + 1);
  } else if (module_name[0] == '/') {
    snprintf(url_buf, name_len + 16, "file://%s", module_name);
  } else {
    snprintf(url_buf, name_len + 16, "file:///%s", module_name);
  }
  JS_FreeCString(ctx, module_name);

  meta_obj = JS_GetImportMeta(ctx, m);
  if (JS_IsException(meta_obj)) {
    free(url_buf);
    return -1;
  }
  JS_DefinePropertyValueStr(
    ctx,
    meta_obj,
    "url",
    JS_NewString(ctx, url_buf),
    JS_PROP_C_W_E
  );
  JS_DefinePropertyValueStr(
    ctx,
    meta_obj,
    "main",
    JS_NewBool(ctx, is_main),
    JS_PROP_C_W_E
  );
  JS_FreeValue(ctx, meta_obj);
  free(url_buf);
  return 0;
}

static int moonbit_quickjs_json_module_init(JSContext *ctx, JSModuleDef *m) {
  JSValue val = JS_GetModulePrivateValue(ctx, m);
  JS_SetModuleExport(ctx, m, "default", val);
  return 0;
}

static int moonbit_quickjs_module_test_json(
  JSContext *ctx,
  JSValueConst attributes
) {
  JSValue str;
  const char *cstr;
  size_t len = 0;
  int res = 0;

  if (JS_IsUndefined(attributes)) {
    return 0;
  }
  str = JS_GetPropertyStr(ctx, attributes, "type");
  if (!JS_IsString(str)) {
    JS_FreeValue(ctx, str);
    return 0;
  }
  cstr = JS_ToCStringLen(ctx, &len, str);
  JS_FreeValue(ctx, str);
  if (cstr == NULL) {
    return 0;
  }
  if (len == 4 && memcmp(cstr, "json", 4) == 0) {
    res = 1;
  } else {
    res = -1;
  }
  JS_FreeCString(ctx, cstr);
  return res;
}

static JSModuleDef *moonbit_quickjs_fs_module_loader(
  JSContext *ctx,
  const char *module_name,
  void *opaque,
  JSValueConst attributes
) {
  size_t buf_len = 0;
  uint8_t *buf;
  JSModuleDef *m;
  int json_mode;

  (void)opaque;

  json_mode = moonbit_quickjs_module_test_json(ctx, attributes);
  if (json_mode < 0) {
    JS_ThrowTypeError(ctx, "unsupported import attribute type for '%s'", module_name);
    return NULL;
  }

  buf = moonbit_quickjs_read_file(ctx, &buf_len, module_name);
  if (buf == NULL) {
    JS_ThrowReferenceError(
      ctx,
      "could not load module filename '%s'",
      module_name
    );
    return NULL;
  }

  if (json_mode == 1) {
    JSValue val = JS_ParseJSON(ctx, (const char *)buf, buf_len, module_name);
    js_free(ctx, buf);
    if (JS_IsException(val)) {
      return NULL;
    }
    m = JS_NewCModule(ctx, module_name, moonbit_quickjs_json_module_init);
    if (m == NULL) {
      JS_FreeValue(ctx, val);
      return NULL;
    }
    JS_AddModuleExport(ctx, m, "default");
    JS_SetModulePrivateValue(ctx, m, val);
    return m;
  }

  JSValue func_val = JS_Eval(
    ctx,
    (const char *)buf,
    buf_len,
    module_name,
    JS_EVAL_TYPE_MODULE | JS_EVAL_FLAG_COMPILE_ONLY
  );
  js_free(ctx, buf);
  if (JS_IsException(func_val)) {
    return NULL;
  }
  moonbit_quickjs_set_import_meta(ctx, func_val, 0);
  m = JS_VALUE_GET_PTR(func_val);
  JS_FreeValue(ctx, func_val);
  return m;
}


MOONBIT_FFI_EXPORT int32_t moonbit_quickjs_runtime_enable_fs_module_loader(
  moonbit_quickjs_runtime_t *runtime,
  const char *base_dir,
  int32_t base_dir_len
) {
  JSRuntime *rt = moonbit_quickjs_require_runtime(runtime);
  if (runtime->module_base_dir != NULL) {
    free(runtime->module_base_dir);
    runtime->module_base_dir = NULL;
  }
  moonbit_quickjs_clear_callback_loader(runtime);
  if (base_dir != NULL && base_dir_len > 0) {
    runtime->module_base_dir = moonbit_quickjs_strdup_len(base_dir, base_dir_len);
    if (runtime->module_base_dir != NULL) {
      moonbit_quickjs_normalize_slashes(runtime->module_base_dir);
    }
  }
  JS_SetModuleLoaderFunc2(
    rt,
    moonbit_quickjs_module_normalize,
    moonbit_quickjs_fs_module_loader,
    NULL,
    runtime
  );
  return 0;
}

MOONBIT_FFI_EXPORT int32_t moonbit_quickjs_runtime_disable_module_loader(
  moonbit_quickjs_runtime_t *runtime
) {
  JSRuntime *rt = moonbit_quickjs_require_runtime(runtime);
  if (runtime->module_base_dir != NULL) {
    free(runtime->module_base_dir);
    runtime->module_base_dir = NULL;
  }
  moonbit_quickjs_clear_callback_loader(runtime);
  JS_SetModuleLoaderFunc(rt, NULL, NULL, NULL);
  return 0;
}
