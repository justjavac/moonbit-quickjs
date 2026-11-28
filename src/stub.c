#include <limits.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "moonbit.h"
#include "quickjs.h"

typedef struct {
  JSRuntime *runtime;
  char *module_base_dir;
} moonbit_quickjs_runtime_t;

typedef struct {
  JSContext *context;
  moonbit_quickjs_runtime_t *runtime_owner;
} moonbit_quickjs_context_t;

typedef struct {
  JSValue value;
  moonbit_quickjs_runtime_t *runtime_owner;
} moonbit_quickjs_value_t;

static JSRuntime *moonbit_quickjs_require_runtime(
  moonbit_quickjs_runtime_t *runtime
) {
  if (runtime == NULL || runtime->runtime == NULL) {
    abort();
  }
  return runtime->runtime;
}

static JSContext *moonbit_quickjs_require_context(
  moonbit_quickjs_context_t *context
) {
  if (context == NULL || context->context == NULL) {
    abort();
  }
  return context->context;
}

static moonbit_quickjs_runtime_t *moonbit_quickjs_require_runtime_owner(
  moonbit_quickjs_value_t *value
) {
  if (value == NULL || value->runtime_owner == NULL) {
    abort();
  }
  return value->runtime_owner;
}

static JSValueConst moonbit_quickjs_require_value(
  moonbit_quickjs_value_t *value
) {
  if (value == NULL) {
    abort();
  }
  return value->value;
}

static moonbit_bytes_t moonbit_quickjs_copy_cstring_len(
  const char *str,
  size_t len
) {
  moonbit_bytes_t bytes;

  if (len > (size_t)(INT32_MAX - 1)) {
    abort();
  }

  bytes = moonbit_make_bytes_raw((int32_t)(len + 1));
  if (len != 0) {
    memcpy(bytes, str, len);
  }
  bytes[len] = '\0';
  return bytes;
}

static moonbit_bytes_t moonbit_quickjs_value_to_bytes(
  JSContext *context,
  JSValueConst value
) {
  const char *text;
  size_t len = 0;
  moonbit_bytes_t bytes;

  text = JS_ToCStringLen2(context, &len, value, 0);
  if (text == NULL) {
    return moonbit_quickjs_copy_cstring_len("", 0);
  }

  bytes = moonbit_quickjs_copy_cstring_len(text, len);
  JS_FreeCString(context, text);
  return bytes;
}

static size_t moonbit_quickjs_cstr_len(moonbit_bytes_t bytes) {
  int32_t raw_len = Moonbit_array_length(bytes);
  if (raw_len > 0 && bytes[raw_len - 1] == '\0') {
    return (size_t)(raw_len - 1);
  }
  return raw_len > 0 ? (size_t)raw_len : 0;
}

static char *moonbit_quickjs_strdup(const char *str) {
  size_t len = strlen(str);
  char *copy = malloc(len + 1);
  if (copy != NULL) {
    memcpy(copy, str, len + 1);
  }
  return copy;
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
          part_cap *= 2;
          parts = realloc(parts, part_cap * sizeof(char *));
        }
        parts[part_count++] = moonbit_quickjs_strdup("..");
      }
      continue;
    }
    if (part_count == part_cap) {
      part_cap *= 2;
      parts = realloc(parts, part_cap * sizeof(char *));
    }
    char *seg = malloc(seg_len + 1);
    memcpy(seg, start, seg_len);
    seg[seg_len] = '\0';
    parts[part_count++] = seg;
  }

  char *out = buf;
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

static int moonbit_quickjs_set_import_meta(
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

static void moonbit_quickjs_runtime_finalize(void *self) {
  moonbit_quickjs_runtime_t *runtime = self;

  if (runtime->runtime != NULL) {
    JS_FreeRuntime(runtime->runtime);
    runtime->runtime = NULL;
  }
  if (runtime->module_base_dir != NULL) {
    free(runtime->module_base_dir);
    runtime->module_base_dir = NULL;
  }
}

static void moonbit_quickjs_context_finalize(void *self) {
  moonbit_quickjs_context_t *context = self;

  if (context->context != NULL && context->runtime_owner != NULL &&
      context->runtime_owner->runtime != NULL) {
    JS_FreeContext(context->context);
  }
  context->context = NULL;
  if (context->runtime_owner != NULL) {
    moonbit_decref(context->runtime_owner);
    context->runtime_owner = NULL;
  }
}

static void moonbit_quickjs_value_finalize(void *self) {
  moonbit_quickjs_value_t *value = self;

  if (value->runtime_owner != NULL && value->runtime_owner->runtime != NULL) {
    JS_FreeValueRT(value->runtime_owner->runtime, value->value);
  }
  value->value = JS_UNDEFINED;
  if (value->runtime_owner != NULL) {
    moonbit_decref(value->runtime_owner);
    value->runtime_owner = NULL;
  }
}

static moonbit_quickjs_runtime_t *moonbit_quickjs_make_runtime(JSRuntime *runtime) {
  moonbit_quickjs_runtime_t *wrapped;

  if (runtime == NULL) {
    abort();
  }

  wrapped = moonbit_make_external_object(
    moonbit_quickjs_runtime_finalize,
    sizeof(moonbit_quickjs_runtime_t)
  );
  wrapped->runtime = runtime;
  wrapped->module_base_dir = NULL;
  return wrapped;
}

static moonbit_quickjs_context_t *moonbit_quickjs_make_context(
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
  wrapped->context = context;
  wrapped->runtime_owner = runtime_owner;
  moonbit_incref(runtime_owner);
  return wrapped;
}

static moonbit_quickjs_value_t *moonbit_quickjs_make_value(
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
  wrapped->value = value;
  wrapped->runtime_owner = runtime_owner;
  moonbit_incref(runtime_owner);
  return wrapped;
}

MOONBIT_FFI_EXPORT moonbit_quickjs_runtime_t *moonbit_quickjs_runtime_new(void) {
  return moonbit_quickjs_make_runtime(JS_NewRuntime());
}

MOONBIT_FFI_EXPORT int32_t moonbit_quickjs_runtime_destroy(
  moonbit_quickjs_runtime_t *runtime
) {
  moonbit_quickjs_runtime_finalize(runtime);
  return 0;
}

MOONBIT_FFI_EXPORT int32_t moonbit_quickjs_runtime_set_info(
  moonbit_quickjs_runtime_t *runtime,
  const char *info
) {
  JS_SetRuntimeInfo(moonbit_quickjs_require_runtime(runtime), info);
  return 0;
}

MOONBIT_FFI_EXPORT int32_t moonbit_quickjs_runtime_set_memory_limit(
  moonbit_quickjs_runtime_t *runtime,
  uint64_t limit
) {
  JS_SetMemoryLimit(moonbit_quickjs_require_runtime(runtime), (size_t)limit);
  return 0;
}

MOONBIT_FFI_EXPORT int32_t moonbit_quickjs_runtime_set_gc_threshold(
  moonbit_quickjs_runtime_t *runtime,
  uint64_t threshold
) {
  JS_SetGCThreshold(moonbit_quickjs_require_runtime(runtime), (size_t)threshold);
  return 0;
}

MOONBIT_FFI_EXPORT int32_t moonbit_quickjs_runtime_set_max_stack_size(
  moonbit_quickjs_runtime_t *runtime,
  uint64_t stack_size
) {
  JS_SetMaxStackSize(moonbit_quickjs_require_runtime(runtime), (size_t)stack_size);
  return 0;
}

MOONBIT_FFI_EXPORT int32_t moonbit_quickjs_runtime_update_stack_top(
  moonbit_quickjs_runtime_t *runtime
) {
  JS_UpdateStackTop(moonbit_quickjs_require_runtime(runtime));
  return 0;
}

MOONBIT_FFI_EXPORT int32_t moonbit_quickjs_runtime_set_can_block(
  moonbit_quickjs_runtime_t *runtime,
  int32_t can_block
) {
  JS_SetCanBlock(moonbit_quickjs_require_runtime(runtime), can_block);
  return 0;
}

MOONBIT_FFI_EXPORT int32_t moonbit_quickjs_runtime_run_gc(
  moonbit_quickjs_runtime_t *runtime
) {
  JS_RunGC(moonbit_quickjs_require_runtime(runtime));
  return 0;
}

MOONBIT_FFI_EXPORT int32_t moonbit_quickjs_runtime_is_job_pending(
  moonbit_quickjs_runtime_t *runtime
) {
  return JS_IsJobPending(moonbit_quickjs_require_runtime(runtime));
}

MOONBIT_FFI_EXPORT int32_t moonbit_quickjs_runtime_execute_pending_job(
  moonbit_quickjs_runtime_t *runtime
) {
  return JS_ExecutePendingJob(moonbit_quickjs_require_runtime(runtime), NULL);
}

MOONBIT_FFI_EXPORT int32_t moonbit_quickjs_runtime_enable_fs_module_loader(
  moonbit_quickjs_runtime_t *runtime,
  const char *base_dir
) {
  JSRuntime *rt = moonbit_quickjs_require_runtime(runtime);
  if (runtime->module_base_dir != NULL) {
    free(runtime->module_base_dir);
    runtime->module_base_dir = NULL;
  }
  if (base_dir != NULL && base_dir[0] != '\0') {
    runtime->module_base_dir = moonbit_quickjs_strdup(base_dir);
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
  JS_SetModuleLoaderFunc(rt, NULL, NULL, NULL);
  return 0;
}

MOONBIT_FFI_EXPORT moonbit_quickjs_context_t *moonbit_quickjs_context_new(
  moonbit_quickjs_runtime_t *runtime
) {
  JSRuntime *rt = moonbit_quickjs_require_runtime(runtime);
  return moonbit_quickjs_make_context(JS_NewContext(rt), runtime);
}

MOONBIT_FFI_EXPORT int32_t moonbit_quickjs_context_destroy(
  moonbit_quickjs_context_t *context
) {
  moonbit_quickjs_context_finalize(context);
  return 0;
}

MOONBIT_FFI_EXPORT moonbit_quickjs_value_t *moonbit_quickjs_context_eval(
  moonbit_quickjs_context_t *context,
  moonbit_bytes_t code,
  const char *filename,
  int32_t flags
) {
  JSContext *ctx = moonbit_quickjs_require_context(context);
  size_t code_len = moonbit_quickjs_cstr_len(code);
  JSValue value;

  if ((flags & JS_EVAL_TYPE_MASK) == JS_EVAL_TYPE_MODULE &&
      (flags & JS_EVAL_FLAG_COMPILE_ONLY) == 0) {
    JSValue func_val = JS_Eval(
      ctx,
      (const char *)code,
      code_len,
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
    value = JS_Eval(ctx, (const char *)code, code_len, filename, flags);
  }
  return moonbit_quickjs_make_value(value, context->runtime_owner);
}

MOONBIT_FFI_EXPORT moonbit_quickjs_value_t *moonbit_quickjs_context_get_global_object(
  moonbit_quickjs_context_t *context
) {
  JSContext *ctx = moonbit_quickjs_require_context(context);
  return moonbit_quickjs_make_value(JS_GetGlobalObject(ctx), context->runtime_owner);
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
  moonbit_bytes_t text
) {
  JSContext *ctx = moonbit_quickjs_require_context(context);
  size_t len = moonbit_quickjs_cstr_len(text);
  return moonbit_quickjs_make_value(
    JS_NewStringLen(ctx, (const char *)text, len),
    context->runtime_owner
  );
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
  moonbit_bytes_t text,
  const char *filename
) {
  JSContext *ctx = moonbit_quickjs_require_context(context);
  size_t len = moonbit_quickjs_cstr_len(text);
  JSValue value = JS_ParseJSON(ctx, (const char *)text, len, filename);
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

MOONBIT_FFI_EXPORT moonbit_quickjs_value_t *moonbit_quickjs_value_get_property_str(
  moonbit_quickjs_context_t *context,
  moonbit_quickjs_value_t *target,
  const char *name
) {
  JSContext *ctx = moonbit_quickjs_require_context(context);
  JSValue property = JS_GetPropertyStr(
    ctx,
    moonbit_quickjs_require_value(target),
    name
  );
  return moonbit_quickjs_make_value(property, context->runtime_owner);
}

MOONBIT_FFI_EXPORT int32_t moonbit_quickjs_value_set_property_str(
  moonbit_quickjs_context_t *context,
  moonbit_quickjs_value_t *target,
  const char *name,
  moonbit_quickjs_value_t *property
) {
  JSContext *ctx = moonbit_quickjs_require_context(context);
  return JS_SetPropertyStr(
    ctx,
    moonbit_quickjs_require_value(target),
    name,
    JS_DupValue(ctx, moonbit_quickjs_require_value(property))
  );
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
