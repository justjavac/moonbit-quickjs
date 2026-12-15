#include "stub_internal.h"

void moonbit_quickjs_clear_callback_loaders(
  moonbit_quickjs_runtime_t *runtime
) {
  if (runtime == NULL) {
    return;
  }
  if (runtime->module_handler != NULL) {
    moonbit_decref(runtime->module_handler);
    runtime->module_handler = NULL;
  }
  runtime->module_dispatch = NULL;
  if (runtime->bytecode_module_handler != NULL) {
    moonbit_decref(runtime->bytecode_module_handler);
    runtime->bytecode_module_handler = NULL;
  }
  runtime->bytecode_module_dispatch = NULL;
  runtime->bytecode_module_rom_data = 0;
}

int32_t moonbit_quickjs_runtime_pin_rom_buffer(
  moonbit_quickjs_runtime_t *runtime,
  moonbit_bytes_t bytes
) {
  if (runtime == NULL || bytes == NULL) {
    return -1;
  }
  if (runtime->rom_buffer_count == runtime->rom_buffer_capacity) {
    int32_t next_cap;
    moonbit_bytes_t *grown;
    if (runtime->rom_buffer_capacity > INT32_MAX / 2) {
      return -1;
    }
    next_cap = runtime->rom_buffer_capacity == 0
      ? 8
      : runtime->rom_buffer_capacity * 2;
    grown = realloc(
      runtime->rom_buffers,
      (size_t)next_cap * sizeof(moonbit_bytes_t)
    );
    if (grown == NULL) {
      return -1;
    }
    runtime->rom_buffers = grown;
    runtime->rom_buffer_capacity = next_cap;
  }
  moonbit_incref(bytes);
  runtime->rom_buffers[runtime->rom_buffer_count++] = bytes;
  return 0;
}

void moonbit_quickjs_runtime_finalize(void *self) {
  moonbit_quickjs_runtime_t *runtime = self;
  int32_t index;

  if (runtime == NULL || runtime->magic != MOONBIT_QUICKJS_RUNTIME_MAGIC) {
    return;
  }
  if (runtime->runtime != NULL) {
    JS_FreeRuntime(runtime->runtime);
    runtime->runtime = NULL;
  }
  for (index = 0; index < runtime->rom_buffer_count; index++) {
    if (runtime->rom_buffers[index] != NULL) {
      moonbit_decref(runtime->rom_buffers[index]);
    }
  }
  free(runtime->rom_buffers);
  runtime->rom_buffers = NULL;
  runtime->rom_buffer_count = 0;
  runtime->rom_buffer_capacity = 0;

  if (runtime->interrupt_flag != NULL) {
    moonbit_decref(runtime->interrupt_flag);
    runtime->interrupt_flag = NULL;
  }
  if (runtime->last_job_context != NULL) {
    moonbit_decref(runtime->last_job_context);
    runtime->last_job_context = NULL;
  }
  moonbit_quickjs_clear_callback_loaders(runtime);
  if (runtime->module_base_dir != NULL) {
    free(runtime->module_base_dir);
    runtime->module_base_dir = NULL;
  }
  runtime->magic = 0;
}

static void moonbit_quickjs_interrupt_flag_finalize(void *self) {
  moonbit_quickjs_interrupt_flag_t *flag = self;

  if (flag == NULL || flag->magic != MOONBIT_QUICKJS_FLAG_MAGIC) {
    return;
  }
  flag->magic = 0;
  flag->flag = 0;
}

static int moonbit_quickjs_interrupt_cb(JSRuntime *rt, void *opaque) {
  moonbit_quickjs_interrupt_flag_t *flag = opaque;

  (void)rt;
  return flag != NULL && flag->magic == MOONBIT_QUICKJS_FLAG_MAGIC &&
         flag->flag != 0;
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
  wrapped->bytecode_module_dispatch = NULL;
  wrapped->bytecode_module_handler = NULL;
  wrapped->bytecode_module_rom_data = 0;
  wrapped->module_base_dir = NULL;
  wrapped->rom_buffers = NULL;
  wrapped->rom_buffer_count = 0;
  wrapped->rom_buffer_capacity = 0;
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
  alias->module_states = NULL;
  alias->module_state_count = 0;
  alias->module_state_capacity = 0;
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
