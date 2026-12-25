#ifndef MOONBIT_QUICKJS_STUB_INTERNAL_H
#define MOONBIT_QUICKJS_STUB_INTERNAL_H

#include <limits.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "moonbit.h"
#include "quickjs.h"

typedef struct moonbit_quickjs_host_callback moonbit_quickjs_host_callback_t;
typedef struct moonbit_quickjs_runtime moonbit_quickjs_runtime_t;
typedef struct moonbit_quickjs_context moonbit_quickjs_context_t;
typedef struct moonbit_quickjs_value moonbit_quickjs_value_t;

int moonbit_quickjs_set_import_meta(
  JSContext *ctx,
  JSValueConst func_val,
  int is_main
);
typedef void *moonbit_quickjs_host_handler_t;

typedef moonbit_bytes_t (*moonbit_quickjs_module_dispatch_fn)(
  moonbit_quickjs_host_handler_t handler,
  moonbit_bytes_t name
);

typedef moonbit_quickjs_value_t *(*moonbit_quickjs_value_host_dispatch_fn)(
  moonbit_quickjs_host_handler_t handler,
  moonbit_quickjs_context_t *context,
  moonbit_quickjs_value_t *this_val,
  moonbit_quickjs_value_t *args_array,
  int32_t argc
);

/* Handle magic values. A finalized wrapper is zeroed so that stale MoonBit
 * handles can be diagnosed instead of being silently dereferenced. */
#define MOONBIT_QUICKJS_RUNTIME_MAGIC 0x514a5254u
#define MOONBIT_QUICKJS_CONTEXT_MAGIC 0x514a434eu
#define MOONBIT_QUICKJS_VALUE_MAGIC 0x514a5641u
#define MOONBIT_QUICKJS_FLAG_MAGIC 0x514a4946u

typedef struct {
  uint32_t magic;
  int32_t flag;
} moonbit_quickjs_interrupt_flag_t;

typedef struct moonbit_quickjs_value_host_callback {
  moonbit_quickjs_value_host_dispatch_fn dispatch;
  moonbit_quickjs_host_handler_t handler;
} moonbit_quickjs_value_host_callback_t;

struct moonbit_quickjs_runtime {
  uint32_t magic;
  JSRuntime *runtime;
  moonbit_quickjs_interrupt_flag_t *interrupt_flag;
  int32_t last_job_status;
  moonbit_quickjs_context_t *last_job_context;
  moonbit_quickjs_module_dispatch_fn module_dispatch;
  moonbit_quickjs_host_handler_t module_handler;
  char *module_base_dir;
};

struct moonbit_quickjs_context {
  uint32_t magic;
  int32_t owns_context;
  JSContext *context;
  moonbit_quickjs_runtime_t *runtime_owner;
  moonbit_quickjs_host_callback_t *host_callbacks;
  int32_t host_callback_count;
  int32_t host_callback_capacity;
  moonbit_quickjs_value_host_callback_t *value_host_callbacks;
  int32_t value_host_callback_count;
  int32_t value_host_callback_capacity;
};

struct moonbit_quickjs_value {
  uint32_t magic;
  JSValue value;
  moonbit_quickjs_runtime_t *runtime_owner;
};

typedef moonbit_bytes_t (*moonbit_quickjs_host_dispatch_fn)(
  moonbit_quickjs_host_handler_t handler,
  moonbit_bytes_t name,
  moonbit_bytes_t args_json
);

typedef struct moonbit_quickjs_host_callback {
  char *name;
  moonbit_quickjs_host_dispatch_fn dispatch;
  moonbit_quickjs_host_handler_t handler;
} moonbit_quickjs_host_callback_t;

/* Shared helpers (stub_internal.c) */
JSRuntime *moonbit_quickjs_require_runtime(moonbit_quickjs_runtime_t *runtime);
JSContext *moonbit_quickjs_require_context(moonbit_quickjs_context_t *context);
JSValueConst moonbit_quickjs_require_value(moonbit_quickjs_value_t *value);
moonbit_quickjs_runtime_t *moonbit_quickjs_require_runtime_owner(
  moonbit_quickjs_value_t *value
);
void moonbit_quickjs_diagnose_stale(const char *kind);
moonbit_bytes_t moonbit_quickjs_copy_cstring_len(const char *str, size_t len);
moonbit_bytes_t moonbit_quickjs_value_to_bytes(
  JSContext *context,
  JSValueConst value
);
char *moonbit_quickjs_copy_cstring(const char *text);

/* Ownership helpers (runtime.c / context.c / value.c) */
void moonbit_quickjs_runtime_finalize(void *self);
void moonbit_quickjs_context_finalize(void *self);
void moonbit_quickjs_value_finalize(void *self);
moonbit_quickjs_runtime_t *moonbit_quickjs_make_runtime(JSRuntime *runtime);
moonbit_quickjs_context_t *moonbit_quickjs_make_context(
  JSContext *context,
  moonbit_quickjs_runtime_t *runtime_owner
);
moonbit_quickjs_context_t *moonbit_quickjs_make_context_alias(
  moonbit_quickjs_context_t *source
);
moonbit_quickjs_value_t *moonbit_quickjs_make_value(
  JSValue value,
  moonbit_quickjs_runtime_t *runtime_owner
);

/* Host callback helpers (stub_host_callback.c) */
void moonbit_quickjs_host_callback_release(moonbit_quickjs_host_callback_t *entry);
void moonbit_quickjs_value_host_callback_release(
  moonbit_quickjs_value_host_callback_t *entry
);

#endif
