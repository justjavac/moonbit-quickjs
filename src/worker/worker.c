#if defined(__linux__) && !defined(_GNU_SOURCE)
#define _GNU_SOURCE 1
#endif
#ifndef _WIN32
#ifndef _POSIX_C_SOURCE
#define _POSIX_C_SOURCE 200809L
#endif
#endif
#ifdef _WIN32
#ifndef _WIN32_WINNT
#define _WIN32_WINNT 0x0A00
#endif
#endif

#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "../native/stub_internal.h"

#ifdef _WIN32
#include <windows.h>
#else
#include <pthread.h>
#include <unistd.h>
#endif

/* -------------------------------------------------------------------------
 * Shared helpers
 * ------------------------------------------------------------------------- */

static int64_t worker_now_ms(void) {
#ifdef _WIN32
  return (int64_t)GetTickCount64();
#else
  struct timespec ts;
  clock_gettime(CLOCK_MONOTONIC, &ts);
  return (int64_t)ts.tv_sec * 1000LL + (int64_t)(ts.tv_nsec / 1000000L);
#endif
}

static void worker_sleep_ms(int ms) {
#ifdef _WIN32
  Sleep((DWORD)ms);
#else
  struct timespec ts;
  ts.tv_sec = ms / 1000;
  ts.tv_nsec = (long)(ms % 1000) * 1000000L;
  nanosleep(&ts, NULL);
#endif
}

static int32_t worker_atomic_load_int(volatile int32_t *p) {
#ifdef _WIN32
  return (int32_t)InterlockedCompareExchange((volatile LONG *)p, 0, 0);
#else
  return __atomic_load_n(p, __ATOMIC_ACQUIRE);
#endif
}

static void worker_atomic_store_int(volatile int32_t *p, int32_t v) {
#ifdef _WIN32
  InterlockedExchange((volatile LONG *)p, (LONG)v);
#else
  __atomic_store_n(p, v, __ATOMIC_RELEASE);
#endif
}

/* -------------------------------------------------------------------------
 * Watchdog: interrupt a QuickJS runtime from a native timer thread.
 * ------------------------------------------------------------------------- */

#ifdef _WIN32
typedef struct {
  HANDLE done_event;
  HANDLE thread_handle;
  moonbit_quickjs_interrupt_flag_t *flag;
  DWORD timeout_ms;
} moonbit_quickjs_watchdog_t;

static DWORD WINAPI moonbit_quickjs_watchdog_proc(LPVOID param) {
  moonbit_quickjs_watchdog_t *w = (moonbit_quickjs_watchdog_t *)param;
  if (WaitForSingleObject(w->done_event, w->timeout_ms) == WAIT_TIMEOUT) {
    if (w->flag != NULL) {
      InterlockedExchange((volatile LONG *)&w->flag->flag, 1);
    }
  }
  return 0;
}
#else
typedef struct {
  moonbit_quickjs_interrupt_flag_t *flag;
  int64_t timeout_ms;
  volatile int32_t stop_flag;
  pthread_t tid;
} moonbit_quickjs_watchdog_t;

static void *moonbit_quickjs_watchdog_proc(void *param) {
  moonbit_quickjs_watchdog_t *w = (moonbit_quickjs_watchdog_t *)param;
  struct timespec ts0;
  struct timespec ts1;
  clock_gettime(CLOCK_MONOTONIC, &ts0);
  while (__atomic_load_n(&w->stop_flag, __ATOMIC_ACQUIRE) == 0) {
    struct timespec ts;
    ts.tv_sec = 0;
    ts.tv_nsec = 20000000L;
    nanosleep(&ts, NULL);
    if (__atomic_load_n(&w->stop_flag, __ATOMIC_ACQUIRE) != 0) {
      break;
    }
    clock_gettime(CLOCK_MONOTONIC, &ts1);
    int64_t elapsed_ms = (int64_t)(ts1.tv_sec - ts0.tv_sec) * 1000LL +
      (int64_t)(ts1.tv_nsec - ts0.tv_nsec) / 1000000LL;
    if (elapsed_ms >= w->timeout_ms) {
      __atomic_store_n(&w->flag->flag, 1, __ATOMIC_RELEASE);
      break;
    }
  }
  return NULL;
}
#endif

MOONBIT_FFI_EXPORT uint64_t moonbit_quickjs_watchdog_start(
  moonbit_quickjs_interrupt_flag_t *flag,
  int64_t timeout_ms
) {
  moonbit_quickjs_watchdog_t *w;
  if (flag == NULL || flag->magic != MOONBIT_QUICKJS_FLAG_MAGIC) {
    return 0;
  }
  w = (moonbit_quickjs_watchdog_t *)calloc(1, sizeof(moonbit_quickjs_watchdog_t));
  if (w == NULL) {
    return 0;
  }
  w->flag = flag;
  if (timeout_ms < 1) {
    timeout_ms = 1;
  }
#ifdef _WIN32
  w->done_event = CreateEventW(NULL, TRUE, FALSE, NULL);
  if (w->done_event == NULL) {
    free(w);
    return 0;
  }
  w->timeout_ms = timeout_ms > 2147483647LL ? 2147483647UL : (DWORD)timeout_ms;
  w->thread_handle = CreateThread(NULL, 0, moonbit_quickjs_watchdog_proc, w, 0, NULL);
  if (w->thread_handle == NULL) {
    CloseHandle(w->done_event);
    free(w);
    return 0;
  }
#else
  w->timeout_ms = timeout_ms;
  w->stop_flag = 0;
  if (pthread_create(&w->tid, NULL, moonbit_quickjs_watchdog_proc, w) != 0) {
    free(w);
    return 0;
  }
#endif
  return (uint64_t)(uintptr_t)w;
}

MOONBIT_FFI_EXPORT void moonbit_quickjs_watchdog_stop(uint64_t handle) {
  moonbit_quickjs_watchdog_t *w =
    (moonbit_quickjs_watchdog_t *)(uintptr_t)handle;
  if (w == NULL) {
    return;
  }
#ifdef _WIN32
  SetEvent(w->done_event);
  if (w->thread_handle != NULL) {
    WaitForSingleObject(w->thread_handle, 5000);
    CloseHandle(w->thread_handle);
  }
  if (w->done_event != NULL) {
    CloseHandle(w->done_event);
  }
#else
  __atomic_store_n(&w->stop_flag, 1, __ATOMIC_RELEASE);
  pthread_join(w->tid, NULL);
#endif
  free(w);
}

/* -------------------------------------------------------------------------
 * Stack probe: remaining bytes on the current thread's native stack.
 * ------------------------------------------------------------------------- */

MOONBIT_FFI_EXPORT int64_t moonbit_quickjs_stack_avail_bytes(void) {
  char marker;
  uintptr_t here = (uintptr_t)&marker;
#ifdef _WIN32
  ULONG_PTR low = 0;
  ULONG_PTR high = 0;
  GetCurrentThreadStackLimits(&low, &high);
  (void)high;
  if (here > low && here - low < (1ULL << 32)) {
    return (int64_t)(here - low);
  }
  return 1024LL * 1024LL;
#elif defined(__APPLE__)
  void *top = pthread_get_stackaddr_np(pthread_self());
  if (top != NULL && (uintptr_t)top > here) {
    return (int64_t)((uintptr_t)top - here);
  }
  return 8LL * 1024LL * 1024LL;
#elif defined(__linux__)
  pthread_attr_t attr;
  if (pthread_getattr_np(pthread_self(), &attr) == 0) {
    void *base = NULL;
    size_t size = 0;
    if (pthread_attr_getstack(&attr, &base, &size) == 0 && base != NULL) {
      pthread_attr_destroy(&attr);
      uintptr_t b = (uintptr_t)base;
      if (b + size > here) {
        return (int64_t)(b + size - here);
      }
    } else {
      pthread_attr_destroy(&attr);
    }
  }
  return 8LL * 1024LL * 1024LL;
#else
  return 8LL * 1024LL * 1024LL;
#endif
}

/* -------------------------------------------------------------------------
 * Worker: run scripts on a dedicated large-stack thread with its own
 * QuickJS runtime, JSON input, Promise pumping, timeout and cancellation.
 * ------------------------------------------------------------------------- */

#define MOONBIT_QUICKJS_WORKER_MIN_THREAD_STACK (256ULL * 1024ULL)
#define MOONBIT_QUICKJS_WORKER_DEFAULT_HEAP_LIMIT (768ULL * 1024ULL * 1024ULL)
#define MOONBIT_QUICKJS_WORKER_DEFAULT_JS_STACK (32ULL * 1024ULL * 1024ULL)

typedef struct {
  char *filename;
  char *source;
  size_t source_len;
} moonbit_quickjs_worker_script_t;

typedef struct {
  volatile int32_t done;
  volatile int32_t cancel_req;
  int32_t started;
  int32_t has_input;
  int64_t deadline_ms;
  moonbit_quickjs_worker_script_t *scripts;
  size_t script_count;
  size_t script_cap;
  char *input_json;
  size_t input_len;
  char *input_global;
  char *expression;
  size_t expression_len;
  char *expr_filename;
  size_t heap_limit;
  size_t js_stack_limit;
  char *out_text;
  size_t out_len;
#ifdef _WIN32
  HANDLE thread_handle;
#else
  pthread_t tid;
#endif
} moonbit_quickjs_worker_job_t;

static char *worker_dup_bytes(moonbit_bytes_t b, int32_t len) {
  char *p;
  if (len < 0) {
    return NULL;
  }
  if (len > 0 && b == NULL) {
    return NULL;
  }
  p = (char *)malloc((size_t)len + 1);
  if (p == NULL) {
    return NULL;
  }
  if (len > 0) {
    memcpy(p, b, (size_t)len);
  }
  p[len] = '\0';
  return p;
}

static char *worker_dup_text(
  moonbit_bytes_t b,
  int32_t len,
  const char *fallback
) {
  if (len < 0) {
    return NULL;
  }
  if (b == NULL || len == 0) {
    size_t flen = strlen(fallback);
    char *p = (char *)malloc(flen + 1);
    if (p == NULL) {
      return NULL;
    }
    memcpy(p, fallback, flen + 1);
    return p;
  }
  return worker_dup_bytes(b, len);
}

static void worker_store_out(
  moonbit_quickjs_worker_job_t *job,
  const char *data,
  size_t len
) {
  char *buf = (char *)malloc(len + 1);
  if (buf == NULL) {
    static const char msg[] = "worker: out of memory";
    size_t mlen = sizeof(msg) - 1;
    buf = (char *)malloc(mlen + 1);
    if (buf == NULL) {
      return;
    }
    memcpy(buf, msg, mlen + 1);
    if (job->out_text != NULL) {
      free(job->out_text);
    }
    job->out_text = buf;
    job->out_len = mlen;
    return;
  }
  if (len > 0 && data != NULL) {
    memcpy(buf, data, len);
  }
  buf[len] = '\0';
  if (job->out_text != NULL) {
    free(job->out_text);
  }
  job->out_text = buf;
  job->out_len = len;
}

static void worker_set_err_text(
  moonbit_quickjs_worker_job_t *job,
  const char *prefix,
  const char *detail,
  size_t detail_len
) {
  size_t plen = strlen(prefix);
  size_t total = plen + detail_len;
  char *buf = (char *)malloc(total + 1);
  if (buf == NULL) {
    return;
  }
  memcpy(buf, prefix, plen);
  if (detail_len > 0 && detail != NULL) {
    memcpy(buf + plen, detail, detail_len);
  }
  buf[total] = '\0';
  if (job->out_text != NULL) {
    free(job->out_text);
  }
  job->out_text = buf;
  job->out_len = total;
}

static void worker_capture_exception(
  JSContext *ctx,
  moonbit_quickjs_worker_job_t *job,
  const char *prefix
) {
  JSValue exc = JS_GetException(ctx);
  size_t plen = 0;
  const char *s = JS_ToCStringLen(ctx, &plen, exc);
  if (s != NULL) {
    worker_set_err_text(job, prefix, s, plen);
    JS_FreeCString(ctx, s);
  } else {
    static const char unknown[] = "unknown JavaScript exception";
    worker_set_err_text(job, prefix, unknown, sizeof(unknown) - 1);
  }
  JS_FreeValue(ctx, exc);
}

static int worker_interrupt_cb(JSRuntime *rt, void *opaque) {
  moonbit_quickjs_worker_job_t *job = (moonbit_quickjs_worker_job_t *)opaque;
  (void)rt;
  if (worker_atomic_load_int(&job->cancel_req) != 0) {
    return 1;
  }
  if (worker_now_ms() >= job->deadline_ms) {
    return 1;
  }
  return 0;
}

static int worker_set_interrupt_error_if_any(moonbit_quickjs_worker_job_t *job) {
  if (worker_atomic_load_int(&job->cancel_req) != 0) {
    static const char msg[] = "cancelled";
    worker_set_err_text(job, "worker: ", msg, sizeof(msg) - 1);
    return 1;
  }
  if (worker_now_ms() >= job->deadline_ms) {
    static const char msg[] = "timed out";
    worker_set_err_text(job, "worker: ", msg, sizeof(msg) - 1);
    return 1;
  }
  return 0;
}

static int worker_eval_script(
  JSContext *ctx,
  const char *src,
  size_t len,
  const char *filename,
  moonbit_quickjs_worker_job_t *job
) {
  JSValue v = JS_Eval(
    ctx,
    src != NULL ? src : "",
    len,
    filename != NULL ? filename : "script.js",
    JS_EVAL_TYPE_GLOBAL
  );
  if (JS_IsException(v)) {
    JS_FreeValue(ctx, v);
    worker_capture_exception(ctx, job, "worker: script error: ");
    return -1;
  }
  JS_FreeValue(ctx, v);
  return 0;
}

static void worker_job_run(moonbit_quickjs_worker_job_t *job) {
  JSRuntime *rt = NULL;
  JSContext *ctx = NULL;
  JSValue res = JS_UNDEFINED;
  int32_t ok = 0;

  rt = JS_NewRuntime();
  if (rt == NULL) {
    static const char msg[] = "JS_NewRuntime failed";
    worker_set_err_text(job, "worker: ", msg, sizeof(msg) - 1);
    goto cleanup;
  }
  JS_SetMemoryLimit(rt, job->heap_limit);
  JS_SetMaxStackSize(rt, job->js_stack_limit);
  JS_SetInterruptHandler(rt, worker_interrupt_cb, job);

  ctx = JS_NewContext(rt);
  if (ctx == NULL) {
    static const char msg[] = "JS_NewContext failed";
    worker_set_err_text(job, "worker: ", msg, sizeof(msg) - 1);
    goto cleanup;
  }

  for (size_t i = 0; i < job->script_count; i++) {
    if (worker_eval_script(
          ctx,
          job->scripts[i].source,
          job->scripts[i].source_len,
          job->scripts[i].filename,
          job
        ) < 0) {
      (void)worker_set_interrupt_error_if_any(job);
      goto cleanup;
    }
  }

  if (job->has_input) {
    JSValue in_v = JS_ParseJSON(ctx, job->input_json, job->input_len, "input.json");
    if (JS_IsException(in_v)) {
      JS_FreeValue(ctx, in_v);
      worker_capture_exception(ctx, job, "worker: input JSON: ");
      goto cleanup;
    }
    JSValue global = JS_GetGlobalObject(ctx);
    if (JS_SetPropertyStr(
          ctx,
          global,
          job->input_global != NULL ? job->input_global : "__input",
          in_v
        ) < 0) {
      JS_FreeValue(ctx, global);
      worker_capture_exception(ctx, job, "worker: set input: ");
      goto cleanup;
    }
    JS_FreeValue(ctx, global);
  }

  res = JS_Eval(
    ctx,
    job->expression != NULL ? job->expression : "undefined",
    job->expression_len,
    job->expr_filename != NULL ? job->expr_filename : "worker_entry.js",
    JS_EVAL_TYPE_GLOBAL
  );
  if (JS_IsException(res)) {
    JS_FreeValue(ctx, res);
    res = JS_UNDEFINED;
    worker_capture_exception(ctx, job, "worker: expression: ");
    (void)worker_set_interrupt_error_if_any(job);
    goto cleanup;
  }

  {
    int pstate = (int)JS_PromiseState(ctx, res);
    if (pstate != -1) {
      while (pstate == (int)JS_PROMISE_PENDING) {
        if (worker_interrupt_cb(rt, job)) {
          JS_FreeValue(ctx, res);
          res = JS_UNDEFINED;
          (void)worker_set_interrupt_error_if_any(job);
          goto cleanup;
        }
        int job_ret = JS_ExecutePendingJob(rt, NULL);
        if (job_ret < 0) {
          JS_FreeValue(ctx, res);
          res = JS_UNDEFINED;
          worker_capture_exception(ctx, job, "worker: job error: ");
          (void)worker_set_interrupt_error_if_any(job);
          goto cleanup;
        }
        if (job_ret == 0) {
          worker_sleep_ms(2);
        }
        pstate = (int)JS_PromiseState(ctx, res);
      }
      if (pstate == (int)JS_PROMISE_REJECTED) {
        JSValue reason = JS_PromiseResult(ctx, res);
        size_t rlen = 0;
        const char *rs = JS_ToCStringLen(ctx, &rlen, reason);
        if (rs != NULL) {
          worker_set_err_text(job, "worker: rejected: ", rs, rlen);
          JS_FreeCString(ctx, rs);
        } else {
          static const char msg[] = "unknown";
          worker_set_err_text(job, "worker: rejected: ", msg, sizeof(msg) - 1);
        }
        JS_FreeValue(ctx, reason);
        JS_FreeValue(ctx, res);
        res = JS_UNDEFINED;
        goto cleanup;
      }
      JSValue fv = JS_PromiseResult(ctx, res);
      JS_FreeValue(ctx, res);
      res = fv;
    }
  }

  {
    size_t slen = 0;
    const char *cs = JS_ToCStringLen(ctx, &slen, res);
    if (cs == NULL) {
      static const char msg[] = "result is not a string";
      worker_set_err_text(job, "worker: result: ", msg, sizeof(msg) - 1);
      goto cleanup;
    }
    worker_store_out(job, cs, slen);
    JS_FreeCString(ctx, cs);
    ok = 1;
  }

cleanup:
  if (ctx != NULL && !JS_IsUndefined(res)) {
    JS_FreeValue(ctx, res);
  }
  if (ctx != NULL) {
    JS_FreeContext(ctx);
  }
  if (rt != NULL) {
    JS_FreeRuntime(rt);
  }
  worker_atomic_store_int(&job->done, ok ? 1 : 2);
}

#ifdef _WIN32
static DWORD WINAPI worker_thread_entry(LPVOID param) {
  moonbit_quickjs_worker_job_t *job = (moonbit_quickjs_worker_job_t *)param;
  worker_job_run(job);
  return 0;
}
#else
static void *worker_thread_entry(void *param) {
  moonbit_quickjs_worker_job_t *job = (moonbit_quickjs_worker_job_t *)param;
  worker_job_run(job);
  return NULL;
}
#endif

MOONBIT_FFI_EXPORT uint64_t moonbit_quickjs_worker_new(void) {
  moonbit_quickjs_worker_job_t *job =
    (moonbit_quickjs_worker_job_t *)calloc(1, sizeof(moonbit_quickjs_worker_job_t));
  return (uint64_t)(uintptr_t)job;
}

MOONBIT_FFI_EXPORT int32_t moonbit_quickjs_worker_add_script(
  uint64_t handle,
  moonbit_bytes_t filename_b,
  int32_t filename_len,
  moonbit_bytes_t source_b,
  int32_t source_len
) {
  moonbit_quickjs_worker_job_t *job =
    (moonbit_quickjs_worker_job_t *)(uintptr_t)handle;
  char *filename;
  char *source;
  if (job == NULL || job->started || filename_len < 0 || source_len < 0) {
    return 0;
  }
  if (job->script_count >= job->script_cap) {
    size_t new_cap = job->script_cap == 0 ? 4 : job->script_cap * 2;
    moonbit_quickjs_worker_script_t *next = (moonbit_quickjs_worker_script_t *)realloc(
      job->scripts,
      new_cap * sizeof(moonbit_quickjs_worker_script_t)
    );
    if (next == NULL) {
      return 0;
    }
    job->scripts = next;
    job->script_cap = new_cap;
  }
  filename = worker_dup_text(filename_b, filename_len, "script.js");
  if (filename == NULL) {
    return 0;
  }
  source = worker_dup_bytes(source_b, source_len);
  if (source == NULL) {
    free(filename);
    return 0;
  }
  job->scripts[job->script_count].filename = filename;
  job->scripts[job->script_count].source = source;
  job->scripts[job->script_count].source_len = (size_t)source_len;
  job->script_count++;
  return 1;
}

MOONBIT_FFI_EXPORT int32_t moonbit_quickjs_worker_set_input(
  uint64_t handle,
  moonbit_bytes_t json_b,
  int32_t json_len,
  moonbit_bytes_t global_b,
  int32_t global_len
) {
  moonbit_quickjs_worker_job_t *job =
    (moonbit_quickjs_worker_job_t *)(uintptr_t)handle;
  char *json;
  char *global_name;
  if (job == NULL || job->started || json_len < 0 || global_len < 0) {
    return 0;
  }
  json = worker_dup_bytes(json_b, json_len);
  if (json == NULL) {
    return 0;
  }
  global_name = worker_dup_text(global_b, global_len, "__input");
  if (global_name == NULL) {
    free(json);
    return 0;
  }
  if (job->input_json != NULL) {
    free(job->input_json);
  }
  if (job->input_global != NULL) {
    free(job->input_global);
  }
  job->input_json = json;
  job->input_len = (size_t)json_len;
  job->input_global = global_name;
  job->has_input = 1;
  return 1;
}

MOONBIT_FFI_EXPORT int32_t moonbit_quickjs_worker_set_expression(
  uint64_t handle,
  moonbit_bytes_t expr_b,
  int32_t expr_len,
  moonbit_bytes_t filename_b,
  int32_t filename_len
) {
  moonbit_quickjs_worker_job_t *job =
    (moonbit_quickjs_worker_job_t *)(uintptr_t)handle;
  char *expression;
  char *filename;
  if (job == NULL || job->started || expr_len < 0 || filename_len < 0) {
    return 0;
  }
  expression = worker_dup_bytes(expr_b, expr_len);
  if (expression == NULL) {
    return 0;
  }
  filename = worker_dup_text(filename_b, filename_len, "worker_entry.js");
  if (filename == NULL) {
    free(expression);
    return 0;
  }
  if (job->expression != NULL) {
    free(job->expression);
  }
  if (job->expr_filename != NULL) {
    free(job->expr_filename);
  }
  job->expression = expression;
  job->expression_len = (size_t)expr_len;
  job->expr_filename = filename;
  return 1;
}

static int32_t worker_start_fail(
  moonbit_quickjs_worker_job_t *job,
  const char *message
) {
  worker_set_err_text(job, "worker: ", message, strlen(message));
  worker_atomic_store_int(&job->done, 2);
  return 0;
}

MOONBIT_FFI_EXPORT int32_t moonbit_quickjs_worker_start(
  uint64_t handle,
  int64_t timeout_ms,
  int64_t thread_stack_bytes,
  int64_t heap_limit_bytes,
  int64_t js_stack_limit_bytes
) {
  moonbit_quickjs_worker_job_t *job =
    (moonbit_quickjs_worker_job_t *)(uintptr_t)handle;
  if (job == NULL) {
    return 0;
  }
  if (job->started) {
    return 0;
  }
  if (job->script_count == 0 || job->expression == NULL) {
    return worker_start_fail(job, "missing script or expression");
  }
  if (timeout_ms < 1) {
    timeout_ms = 1;
  }
  if (thread_stack_bytes < (int64_t)MOONBIT_QUICKJS_WORKER_MIN_THREAD_STACK) {
    thread_stack_bytes = (int64_t)MOONBIT_QUICKJS_WORKER_MIN_THREAD_STACK;
  }
  if (heap_limit_bytes <= 0) {
    heap_limit_bytes = (int64_t)MOONBIT_QUICKJS_WORKER_DEFAULT_HEAP_LIMIT;
  }
  if (js_stack_limit_bytes <= 0) {
    js_stack_limit_bytes = (int64_t)MOONBIT_QUICKJS_WORKER_DEFAULT_JS_STACK;
  }
  job->deadline_ms = worker_now_ms() + timeout_ms;
  job->heap_limit = (size_t)heap_limit_bytes;
  job->js_stack_limit = (size_t)js_stack_limit_bytes;
  job->done = 0;
  job->cancel_req = 0;

#ifdef _WIN32
  job->thread_handle = CreateThread(
    NULL,
    (SIZE_T)thread_stack_bytes,
    worker_thread_entry,
    job,
    STACK_SIZE_PARAM_IS_A_RESERVATION,
    NULL
  );
  if (job->thread_handle == NULL) {
    return worker_start_fail(job, "failed to start worker thread");
  }
#else
  {
    pthread_attr_t attr;
    int rc;
    size_t stack_size = (size_t)thread_stack_bytes;
    long page_size = sysconf(_SC_PAGESIZE);
    if (page_size > 0) {
      size_t page = (size_t)page_size;
      stack_size = (stack_size + page - 1) & ~(page - 1);
    }
    if (pthread_attr_init(&attr) != 0) {
      return worker_start_fail(job, "failed to initialize thread attributes");
    }
    rc = pthread_attr_setstacksize(&attr, stack_size);
    if (rc == 0) {
      rc = pthread_create(&job->tid, &attr, worker_thread_entry, job);
    }
    pthread_attr_destroy(&attr);
    if (rc != 0) {
      return worker_start_fail(job, "failed to start worker thread");
    }
  }
#endif
  job->started = 1;
  return 1;
}

MOONBIT_FFI_EXPORT int64_t moonbit_quickjs_worker_poll(uint64_t handle) {
  moonbit_quickjs_worker_job_t *job =
    (moonbit_quickjs_worker_job_t *)(uintptr_t)handle;
  if (job == NULL) {
    return 2;
  }
  return (int64_t)worker_atomic_load_int(&job->done);
}

MOONBIT_FFI_EXPORT void moonbit_quickjs_worker_cancel(uint64_t handle) {
  moonbit_quickjs_worker_job_t *job =
    (moonbit_quickjs_worker_job_t *)(uintptr_t)handle;
  if (job == NULL) {
    return;
  }
  worker_atomic_store_int(&job->cancel_req, 1);
}

MOONBIT_FFI_EXPORT int64_t moonbit_quickjs_worker_wait(
  uint64_t handle,
  int64_t wait_ms
) {
  moonbit_quickjs_worker_job_t *job =
    (moonbit_quickjs_worker_job_t *)(uintptr_t)handle;
  int64_t deadline = 0;
  if (job == NULL) {
    return 2;
  }
  if (wait_ms >= 0) {
    deadline = worker_now_ms() + wait_ms;
  }
  for (;;) {
    int32_t state = worker_atomic_load_int(&job->done);
    if (state != 0) {
      return (int64_t)state;
    }
    if (wait_ms >= 0 && worker_now_ms() >= deadline) {
      return 0;
    }
    worker_sleep_ms(1);
  }
}

MOONBIT_FFI_EXPORT moonbit_bytes_t moonbit_quickjs_worker_take_result(
  uint64_t handle
) {
  moonbit_quickjs_worker_job_t *job =
    (moonbit_quickjs_worker_job_t *)(uintptr_t)handle;
  size_t len;
  moonbit_bytes_t out;
  if (job == NULL || worker_atomic_load_int(&job->done) == 0 ||
      job->out_text == NULL) {
    return moonbit_make_bytes(0, 0);
  }
  len = job->out_len;
  if (len > (size_t)INT32_MAX) {
    return moonbit_make_bytes(0, 0);
  }
  out = moonbit_make_bytes((int32_t)len, 0);
  if (len > 0 && out != NULL) {
    memcpy(out, job->out_text, len);
  }
  return out;
}

static void worker_free_job(moonbit_quickjs_worker_job_t *job) {
  if (job->scripts != NULL) {
    for (size_t i = 0; i < job->script_count; i++) {
      free(job->scripts[i].filename);
      free(job->scripts[i].source);
    }
    free(job->scripts);
  }
  free(job->input_json);
  free(job->input_global);
  free(job->expression);
  free(job->expr_filename);
  free(job->out_text);
  free(job);
}

MOONBIT_FFI_EXPORT void moonbit_quickjs_worker_close(uint64_t handle) {
  moonbit_quickjs_worker_job_t *job =
    (moonbit_quickjs_worker_job_t *)(uintptr_t)handle;
  if (job == NULL) {
    return;
  }
  worker_atomic_store_int(&job->cancel_req, 1);
#ifdef _WIN32
  if (job->started && job->thread_handle != NULL) {
    DWORD wr = WaitForSingleObject(job->thread_handle, 15000);
    CloseHandle(job->thread_handle);
    if (wr != WAIT_OBJECT_0) {
      /* Worker still alive: keep C buffers allocated rather than risking UAF. */
      return;
    }
  }
#else
  if (job->started) {
    pthread_join(job->tid, NULL);
  }
#endif
  worker_free_job(job);
}