///|
extern "c" fn worker_new_ffi() -> UInt64 = "moonbit_quickjs_worker_new"

///|
#borrow(filename_b, source_b)
extern "c" fn worker_add_script_ffi(
  handle : UInt64,
  filename_b : Bytes,
  filename_len : Int32,
  source_b : Bytes,
  source_len : Int32,
) -> Int32 = "moonbit_quickjs_worker_add_script"

///|
#borrow(json_b, global_b)
extern "c" fn worker_set_input_ffi(
  handle : UInt64,
  json_b : Bytes,
  json_len : Int32,
  global_b : Bytes,
  global_len : Int32,
) -> Int32 = "moonbit_quickjs_worker_set_input"

///|
#borrow(expr_b, filename_b)
extern "c" fn worker_set_expression_ffi(
  handle : UInt64,
  expr_b : Bytes,
  expr_len : Int32,
  filename_b : Bytes,
  filename_len : Int32,
) -> Int32 = "moonbit_quickjs_worker_set_expression"

///|
extern "c" fn worker_start_ffi(
  handle : UInt64,
  timeout_ms : Int64,
  thread_stack_bytes : Int64,
  heap_limit_bytes : Int64,
  js_stack_limit_bytes : Int64,
) -> Int32 = "moonbit_quickjs_worker_start"

///|
extern "c" fn worker_poll_ffi(handle : UInt64) -> Int64 = "moonbit_quickjs_worker_poll"

///|
extern "c" fn worker_cancel_ffi(handle : UInt64) -> Unit = "moonbit_quickjs_worker_cancel"

///|
extern "c" fn worker_wait_ffi(handle : UInt64, wait_ms : Int64) -> Int64 = "moonbit_quickjs_worker_wait"

///|
extern "c" fn worker_take_result_ffi(handle : UInt64) -> Bytes = "moonbit_quickjs_worker_take_result"

///|
extern "c" fn worker_close_ffi(handle : UInt64) -> Unit = "moonbit_quickjs_worker_close"

///|
fn worker_cstr_len(bytes : Bytes) -> Int32 {
  bytes.length() - 1
}

///|
fn worker_state_from_code(state : Int64) -> WorkerState {
  if state == 1L {
    Succeeded
  } else if state == 2L {
    Failed
  } else {
    Running
  }
}

///|
/// Lifecycle state reported by `Worker::poll()`.
pub(all) enum WorkerState {
  Running
  Succeeded
  Failed
}

///|
/// A background QuickJS worker that runs scripts on a dedicated native thread
/// with a large reserved stack, an isolated runtime, JSON input, Promise
/// pumping, timeout, and cancellation.
///
/// Build a job with `add_script`, optionally `set_input_json` and
/// `set_expression`, then call `start` and poll with `poll()`. Call
/// `take_result()` after the state leaves `Running`, and always release the
/// worker with `close()`.
pub struct Worker {
  mut handle : UInt64
}

///|
/// Creates an empty, unstarted worker job.
pub fn Worker::new() -> Worker {
  @native.link()
  { handle: worker_new_ffi(), }
}

///|
/// Appends a global script to run before the entry expression.
///
/// Scripts run in insertion order. Returns `false` when the worker is closed,
/// already started, or out of memory.
pub fn Worker::add_script(
  self : Worker,
  filename : String,
  source : String,
) -> Bool {
  if self.handle == 0UL {
    return false
  }
  let fb = @ffi.to_cstr(filename)
  let sb = @ffi.to_cstr(source)
  worker_add_script_ffi(
    self.handle,
    fb,
    worker_cstr_len(fb),
    sb,
    worker_cstr_len(sb),
  ) ==
  1
}

///|
/// Sets a JSON value bound to a JavaScript global before the entry expression
/// runs. `global_name` defaults to `"__input"`.
pub fn Worker::set_input_json(
  self : Worker,
  input_json : String,
  global_name~ : String = "__input",
) -> Bool {
  if self.handle == 0UL {
    return false
  }
  let jb = @ffi.to_cstr(input_json)
  let gb = @ffi.to_cstr(global_name)
  worker_set_input_ffi(
    self.handle,
    jb,
    worker_cstr_len(jb),
    gb,
    worker_cstr_len(gb),
  ) ==
  1
}

///|
/// Sets the JavaScript entry expression evaluated after all scripts and input
/// are installed. `filename` labels the expression in stack traces.
///
/// If the expression evaluates to a Promise, the worker pumps pending jobs
/// until the Promise settles. The settled value is converted to a string as
/// the worker result.
pub fn Worker::set_expression(
  self : Worker,
  expression : String,
  filename~ : String = "worker_entry.js",
) -> Bool {
  if self.handle == 0UL {
    return false
  }
  let eb = @ffi.to_cstr(expression)
  let fb = @ffi.to_cstr(filename)
  worker_set_expression_ffi(
    self.handle,
    eb,
    worker_cstr_len(eb),
    fb,
    worker_cstr_len(fb),
  ) ==
  1
}

///|
/// Starts the background thread and returns whether it was successfully
/// created.
///
/// `timeout_ms` bounds the total run time (at least 1 ms). `thread_stack_bytes`
/// is the reserved native thread stack (at least 256 KiB; default 64 MiB).
/// `heap_limit_bytes` and `js_stack_limit_bytes` configure QuickJS memory and
/// JS recursion limits (defaults 768 MiB and 32 MiB).
pub fn Worker::start(
  self : Worker,
  timeout_ms~ : Int64 = 60000L,
  thread_stack_bytes~ : Int64 = 67108864L,
  heap_limit_bytes~ : Int64 = 805306368L,
  js_stack_limit_bytes~ : Int64 = 33554432L,
) -> Bool {
  if self.handle == 0UL {
    return false
  }
  worker_start_ffi(
    self.handle,
    timeout_ms,
    thread_stack_bytes,
    heap_limit_bytes,
    js_stack_limit_bytes,
  ) ==
  1
}

///|
/// Reports whether the worker is still running, succeeded, or failed.
pub fn Worker::poll(self : Worker) -> WorkerState {
  if self.handle == 0UL {
    return Failed
  }
  worker_state_from_code(worker_poll_ffi(self.handle))
}

///|
/// Blocks the calling thread until the worker finishes or `timeout_ms`
/// elapses. A negative `timeout_ms` waits without a deadline.
///
/// Returns `Running` when the wait timed out. Do not call this from a
/// single-threaded async event loop; use `poll()` there instead.
pub fn Worker::wait(self : Worker, timeout_ms~ : Int64 = -1L) -> WorkerState {
  if self.handle == 0UL {
    return Failed
  }
  worker_state_from_code(worker_wait_ffi(self.handle, timeout_ms))
}

///|
/// Requests cooperative cancellation of the running scripts or entry
/// expression.
pub fn Worker::cancel(self : Worker) -> Unit {
  if self.handle != 0UL {
    worker_cancel_ffi(self.handle)
  }
}

///|
/// Returns the worker result (on success) or error text (on failure) as UTF-8.
///
/// Returns an empty string while the worker is still running or after
/// `close()`.
pub fn Worker::take_result(self : Worker) -> String {
  if self.handle == 0UL {
    return ""
  }
  let bytes = worker_take_result_ffi(self.handle)
  if bytes.length() == 0 {
    ""
  } else {
    @encoding.decoder(UTF8).decode_lossy(bytes[:])
  }
}

///|
/// Releases the worker job and its native buffers. If the worker is still
/// running, cancellation is requested and `close()` waits for the thread to
/// exit before freeing memory. Calling `close()` more than once is safe.
pub fn Worker::close(self : Worker) -> Unit {
  if self.handle != 0UL {
    let handle = self.handle
    self.handle = 0UL
    worker_close_ffi(handle)
  }
}
