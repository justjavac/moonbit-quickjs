#if !defined(_WIN32) && !defined(__APPLE__) && !defined(_POSIX_C_SOURCE) && \
    !defined(_GNU_SOURCE)
#define _POSIX_C_SOURCE 200809L
#endif

#include "stub_internal.h"

#if defined(_WIN32)
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

static int moonbit_quickjs_monotonic_ms(uint64_t *out_ms) {
  LARGE_INTEGER freq;
  LARGE_INTEGER counter;
  if (QueryPerformanceFrequency(&freq) && freq.QuadPart > 0 &&
      QueryPerformanceCounter(&counter) && counter.QuadPart >= 0) {
    uint64_t f = (uint64_t)freq.QuadPart;
    uint64_t c = (uint64_t)counter.QuadPart;
    *out_ms = (c / f) * 1000ULL + ((c % f) * 1000ULL) / f;
    return 0;
  }
  *out_ms = (uint64_t)GetTickCount64();
  return 0;
}
#else
#include <time.h>

static int moonbit_quickjs_monotonic_ms(uint64_t *out_ms) {
  struct timespec ts;
  if (clock_gettime(CLOCK_MONOTONIC, &ts) == 0 ||
      clock_gettime(CLOCK_REALTIME, &ts) == 0) {
    *out_ms = (uint64_t)ts.tv_sec * 1000ULL + (uint64_t)(ts.tv_nsec / 1000000L);
    return 0;
  }
  return -1;
}
#endif

void moonbit_quickjs_runtime_finalize(void *self) {
  moonbit_quickjs_runtime_t *runtime = self;

  if (runtime == NULL || runtime->magic != MOONBIT_QUICKJS_RUNTIME_MAGIC) {
    return;
  }
  if (runtime->runtime != NULL) {
    JS_FreeRuntime(runtime->runtime);
    runtime->runtime = NULL;
  }
  if (runtime->interrupt_flag != NULL) {
    moonbit_decref(runtime->interrupt_flag);
    runtime->interrupt_flag = NULL;
  }
  if (runtime->last_job_context != NULL) {
    moonbit_decref(runtime->last_job_context);
    runtime->last_job_context = NULL;
  }
  if (runtime->module_handler != NULL) {
    moonbit_decref(runtime->module_handler);
    runtime->module_handler = NULL;
  }
  if (runtime->module_base_dir != NULL) {
    free(runtime->module_base_dir);
    runtime->module_base_dir = NULL;
  }
  runtime->module_dispatch = NULL;
  runtime->magic = 0;
}

static void moonbit_quickjs_interrupt_flag_finalize(void *self) {
  moonbit_quickjs_interrupt_flag_t *flag = self;

  if (flag == NULL || flag->magic != MOONBIT_QUICKJS_FLAG_MAGIC) {
    return;
  }
  flag->magic = 0;
  flag->flag = 0;
  flag->deadline_ms = 0;
  flag->timed_out = 0;
}

static int moonbit_quickjs_interrupt_cb(JSRuntime *rt, void *opaque) {
  moonbit_quickjs_interrupt_flag_t *flag = opaque;

  (void)rt;
  if (flag == NULL || flag->magic != MOONBIT_QUICKJS_FLAG_MAGIC) {
    return 0;
  }
  if (flag->flag != 0) {
    return 1;
  }
  if (flag->deadline_ms != 0) {
    uint64_t now = 0;
    if (moonbit_quickjs_monotonic_ms(&now) != 0 || now >= flag->deadline_ms) {
      flag->timed_out = 1;
      return 1;
    }
  }
  return 0;
}

moonbit_quickjs_runtime_t *moonbit_quickjs_make_runtime(JSRuntime *runtime) {
  moonbit_quickjs_runtime_t *wrapped;

  if (runtime == NULL) {
    abort();
  }

  wrapped = moonbit_make_external_object(
    moonbit_quickjs_runtime_finalize,
    sizeof(moonbit_quickjs_runtime_t)
  );
  wrapped->magic = MOONBIT_QUICKJS_RUNTIME_MAGIC;
  wrapped->runtime = runtime;
  wrapped->interrupt_flag = NULL;
  wrapped->last_job_status = 0;
  wrapped->last_job_context = NULL;
  wrapped->module_dispatch = NULL;
  wrapped->module_handler = NULL;
  wrapped->module_base_dir = NULL;
  return wrapped;
}

MOONBIT_FFI_EXPORT moonbit_quickjs_interrupt_flag_t *
moonbit_quickjs_interrupt_flag_new(void) {
  moonbit_quickjs_interrupt_flag_t *flag = moonbit_make_external_object(
    moonbit_quickjs_interrupt_flag_finalize,
    sizeof(moonbit_quickjs_interrupt_flag_t)
  );
  flag->magic = MOONBIT_QUICKJS_FLAG_MAGIC;
  flag->flag = 0;
  flag->deadline_ms = 0;
  flag->timed_out = 0;
  return flag;
}

MOONBIT_FFI_EXPORT int32_t moonbit_quickjs_interrupt_flag_set(
  moonbit_quickjs_interrupt_flag_t *flag,
  int32_t value
) {
  if (flag == NULL || flag->magic != MOONBIT_QUICKJS_FLAG_MAGIC) {
    moonbit_quickjs_diagnose_stale("InterruptFlag");
  }
  flag->flag = value;
  return 0;
}

MOONBIT_FFI_EXPORT int32_t moonbit_quickjs_interrupt_flag_set_timeout_ms(
  moonbit_quickjs_interrupt_flag_t *flag,
  uint64_t timeout_ms
) {
  if (flag == NULL || flag->magic != MOONBIT_QUICKJS_FLAG_MAGIC) {
    moonbit_quickjs_diagnose_stale("InterruptFlag");
  }
  flag->timed_out = 0;
  if (timeout_ms == 0) {
    flag->deadline_ms = 0;
  } else {
    uint64_t now = 0;
    if (moonbit_quickjs_monotonic_ms(&now) != 0) {
      /* Fail closed if no clock source is available. */
      flag->deadline_ms = 1;
    } else {
      uint64_t deadline = now + timeout_ms;
      /* Guard against unsigned wrap-around. */
      if (deadline < now) {
        deadline = UINT64_MAX;
      }
      flag->deadline_ms = deadline;
    }
  }
  return 0;
}

MOONBIT_FFI_EXPORT int32_t moonbit_quickjs_interrupt_flag_clear_timeout(
  moonbit_quickjs_interrupt_flag_t *flag
) {
  if (flag == NULL || flag->magic != MOONBIT_QUICKJS_FLAG_MAGIC) {
    moonbit_quickjs_diagnose_stale("InterruptFlag");
  }
  flag->deadline_ms = 0;
  flag->timed_out = 0;
  return 0;
}

MOONBIT_FFI_EXPORT int32_t moonbit_quickjs_interrupt_flag_is_timed_out(
  moonbit_quickjs_interrupt_flag_t *flag
) {
  if (flag == NULL || flag->magic != MOONBIT_QUICKJS_FLAG_MAGIC) {
    moonbit_quickjs_diagnose_stale("InterruptFlag");
  }
  return flag->timed_out != 0;
}

MOONBIT_FFI_EXPORT int32_t moonbit_quickjs_interrupt_flag_reset(
  moonbit_quickjs_interrupt_flag_t *flag
) {
  if (flag == NULL || flag->magic != MOONBIT_QUICKJS_FLAG_MAGIC) {
    moonbit_quickjs_diagnose_stale("InterruptFlag");
  }
  flag->flag = 0;
  flag->deadline_ms = 0;
  flag->timed_out = 0;
  return 0;
}

MOONBIT_FFI_EXPORT int32_t moonbit_quickjs_runtime_set_interrupt(
  moonbit_quickjs_runtime_t *runtime,
  moonbit_quickjs_interrupt_flag_t *flag
) {
  JSRuntime *rt = moonbit_quickjs_require_runtime(runtime);

  if (flag != NULL && flag->magic != MOONBIT_QUICKJS_FLAG_MAGIC) {
    moonbit_quickjs_diagnose_stale("InterruptFlag");
  }
  JS_SetInterruptHandler(rt, moonbit_quickjs_interrupt_cb, flag);
  if (flag != NULL) {
    moonbit_incref(flag);
  }
  if (runtime->interrupt_flag != NULL) {
    moonbit_decref(runtime->interrupt_flag);
  }
  runtime->interrupt_flag = flag;
  return 0;
}

MOONBIT_FFI_EXPORT int32_t moonbit_quickjs_runtime_clear_interrupt(
  moonbit_quickjs_runtime_t *runtime
) {
  JSRuntime *rt = moonbit_quickjs_require_runtime(runtime);

  JS_SetInterruptHandler(rt, NULL, NULL);
  if (runtime->interrupt_flag != NULL) {
    moonbit_decref(runtime->interrupt_flag);
    runtime->interrupt_flag = NULL;
  }
  return 0;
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

MOONBIT_FFI_EXPORT int32_t moonbit_quickjs_runtime_execute_pending_job_ex(
  moonbit_quickjs_runtime_t *runtime
) {
  JSContext *ctx = NULL;
  JSRuntime *rt = moonbit_quickjs_require_runtime(runtime);
  int32_t status = JS_ExecutePendingJob(rt, &ctx);

  if (runtime->last_job_context != NULL) {
    moonbit_decref(runtime->last_job_context);
    runtime->last_job_context = NULL;
  }
  runtime->last_job_status = status;
  if (status > 0 && ctx != NULL) {
    moonbit_quickjs_context_t *wrapper = JS_GetContextOpaque(ctx);
    if (wrapper != NULL && wrapper->magic == MOONBIT_QUICKJS_CONTEXT_MAGIC) {
      moonbit_incref(wrapper);
      runtime->last_job_context = wrapper;
    }
  }
  return status;
}

MOONBIT_FFI_EXPORT int32_t moonbit_quickjs_runtime_has_job_context(
  moonbit_quickjs_runtime_t *runtime
) {
  return runtime->last_job_context != NULL;
}

MOONBIT_FFI_EXPORT moonbit_quickjs_context_t *
moonbit_quickjs_runtime_take_job_context(
  moonbit_quickjs_runtime_t *runtime
) {
  moonbit_quickjs_context_t *source = runtime->last_job_context;
  moonbit_quickjs_context_t *alias;

  if (source == NULL) {
    return NULL;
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
  moonbit_incref(alias->runtime_owner);

  moonbit_decref(source);
  runtime->last_job_context = NULL;
  return alias;
}

MOONBIT_FFI_EXPORT int32_t moonbit_quickjs_runtime_last_job_status(
  moonbit_quickjs_runtime_t *runtime
) {
  return runtime->last_job_status;
}
