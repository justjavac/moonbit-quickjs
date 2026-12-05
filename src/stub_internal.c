#include "stub_internal.h"

void moonbit_quickjs_diagnose_stale(const char *kind) {
  fprintf(stderr, "moonbit-quickjs: use of destroyed %s handle\n", kind);
  abort();
}

JSRuntime *moonbit_quickjs_require_runtime(
  moonbit_quickjs_runtime_t *runtime
) {
  if (runtime == NULL || runtime->magic != MOONBIT_QUICKJS_RUNTIME_MAGIC ||
      runtime->runtime == NULL) {
    moonbit_quickjs_diagnose_stale("Runtime");
  }
  return runtime->runtime;
}

JSContext *moonbit_quickjs_require_context(
  moonbit_quickjs_context_t *context
) {
  if (context == NULL || context->magic != MOONBIT_QUICKJS_CONTEXT_MAGIC ||
      context->context == NULL) {
    moonbit_quickjs_diagnose_stale("Context");
  }
  return context->context;
}

JSValueConst moonbit_quickjs_require_value(
  moonbit_quickjs_value_t *value
) {
  if (value == NULL || value->magic != MOONBIT_QUICKJS_VALUE_MAGIC) {
    moonbit_quickjs_diagnose_stale("Value");
  }
  return value->value;
}

moonbit_quickjs_runtime_t *moonbit_quickjs_require_runtime_owner(
  moonbit_quickjs_value_t *value
) {
  if (value == NULL || value->magic != MOONBIT_QUICKJS_VALUE_MAGIC) {
    moonbit_quickjs_diagnose_stale("Value");
  }
  if (value->runtime_owner == NULL ||
      value->runtime_owner->magic != MOONBIT_QUICKJS_RUNTIME_MAGIC) {
    moonbit_quickjs_diagnose_stale("Runtime owner");
  }
  return value->runtime_owner;
}

/* The returned Bytes is a freshly allocated MoonBit byte array with dynamic
 * refcount 1 and a trailing NUL. It is an owned value: a C caller must either
 * transfer it to MoonBit as a return value or call moonbit_decref() when done.
 * Bytes passed into a MoonBit callback are borrowed for that call only, so the
 * C caller remains responsible for releasing them afterwards. */
moonbit_bytes_t moonbit_quickjs_copy_cstring_len(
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

moonbit_bytes_t moonbit_quickjs_value_to_bytes(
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

char *moonbit_quickjs_copy_cstring(const char *text) {
  size_t len;
  char *copy;

  if (text == NULL) {
    return NULL;
  }
  len = strlen(text);
  copy = malloc(len + 1);
  if (copy == NULL) {
    return NULL;
  }
  memcpy(copy, text, len + 1);
  return copy;
}
