///|
/// Calls `JS_NewRuntime` through the native FFI layer.
extern "C" fn quickjs_runtime_new() -> Runtime = "moonbit_quickjs_runtime_new"

///|
/// Installs a MoonBit-backed source loader for ES modules.
#borrow(runtime, dispatch, handler)
extern "C" fn quickjs_runtime_set_module_loader(
  runtime : Runtime,
  dispatch : FuncRef[((Bytes) -> Bytes, Bytes) -> Bytes],
  handler : (Bytes) -> Bytes,
) -> Int32 = "moonbit_quickjs_runtime_set_module_loader"

///|
/// Allocates a refcounted interrupt flag owned by MoonBit.
extern "C" fn quickjs_interrupt_flag_new() -> InterruptFlag = "moonbit_quickjs_interrupt_flag_new"

///|
/// Sets or clears the interrupt flag.
#borrow(flag)
extern "C" fn quickjs_interrupt_flag_set(
  flag : InterruptFlag,
  value : Bool,
) -> Unit = "moonbit_quickjs_interrupt_flag_set"

///|
/// Installs a QuickJS interrupt handler backed by the given flag.
#borrow(runtime, flag)
extern "C" fn quickjs_runtime_set_interrupt(
  runtime : Runtime,
  flag : InterruptFlag,
) -> Unit = "moonbit_quickjs_runtime_set_interrupt"

///|
/// Removes the QuickJS interrupt handler from the runtime.
#borrow(runtime)
extern "C" fn quickjs_runtime_clear_interrupt(runtime : Runtime) -> Unit = "moonbit_quickjs_runtime_clear_interrupt"

///|
/// Releases the native runtime handle immediately.
#borrow(runtime)
extern "C" fn quickjs_runtime_destroy(runtime : Runtime) -> Unit = "moonbit_quickjs_runtime_destroy"

///|
/// Updates the runtime info string stored by QuickJS.
#borrow(runtime, info)
extern "C" fn quickjs_runtime_set_info(runtime : Runtime, info : Bytes) -> Unit = "moonbit_quickjs_runtime_set_info"

///|
/// Sets the memory limit enforced by QuickJS for this runtime.
#borrow(runtime)
extern "C" fn quickjs_runtime_set_memory_limit(
  runtime : Runtime,
  limit : UInt64,
) -> Unit = "moonbit_quickjs_runtime_set_memory_limit"

///|
/// Sets the garbage-collection threshold for this runtime.
#borrow(runtime)
extern "C" fn quickjs_runtime_set_gc_threshold(
  runtime : Runtime,
  threshold : UInt64,
) -> Unit = "moonbit_quickjs_runtime_set_gc_threshold"

///|
/// Sets the maximum C stack size observed by QuickJS.
#borrow(runtime)
extern "C" fn quickjs_runtime_set_max_stack_size(
  runtime : Runtime,
  stack_size : UInt64,
) -> Unit = "moonbit_quickjs_runtime_set_max_stack_size"

///|
/// Refreshes the recorded native stack top for this runtime.
#borrow(runtime)
extern "C" fn quickjs_runtime_update_stack_top(runtime : Runtime) -> Unit = "moonbit_quickjs_runtime_update_stack_top"

///|
/// Controls whether blocking host operations are allowed.
#borrow(runtime)
extern "C" fn quickjs_runtime_set_can_block(
  runtime : Runtime,
  can_block : Bool,
) -> Unit = "moonbit_quickjs_runtime_set_can_block"

///|
/// Forces a QuickJS garbage-collection cycle.
#borrow(runtime)
extern "C" fn quickjs_runtime_run_gc(runtime : Runtime) -> Unit = "moonbit_quickjs_runtime_run_gc"

///|
/// Reports whether the runtime has pending jobs to execute.
#borrow(runtime)
extern "C" fn quickjs_runtime_is_job_pending(runtime : Runtime) -> Bool = "moonbit_quickjs_runtime_is_job_pending"

///|
/// Runs one pending job from the QuickJS job queue.
#borrow(runtime)
extern "C" fn quickjs_runtime_execute_pending_job(runtime : Runtime) -> Int32 = "moonbit_quickjs_runtime_execute_pending_job"

///|
/// Runs one pending job and records the context that owns it.
#borrow(runtime)
extern "C" fn quickjs_runtime_execute_pending_job_ex(
  runtime : Runtime,
) -> Int32 = "moonbit_quickjs_runtime_execute_pending_job_ex"

///|
/// Reports whether a job context is waiting to be taken.
#borrow(runtime)
extern "C" fn quickjs_runtime_has_job_context(runtime : Runtime) -> Bool = "moonbit_quickjs_runtime_has_job_context"

///|
/// Takes ownership of the context recorded by the last job execution.
#borrow(runtime)
extern "C" fn quickjs_runtime_take_job_context(runtime : Runtime) -> Context = "moonbit_quickjs_runtime_take_job_context"

///|
/// Returns the status of the most recent job execution.
#borrow(runtime)
extern "C" fn quickjs_runtime_last_job_status(runtime : Runtime) -> Int32 = "moonbit_quickjs_runtime_last_job_status"

///|
/// Installs a filesystem-backed ES module loader on this runtime.
#borrow(runtime, base_dir)
extern "C" fn quickjs_runtime_enable_fs_module_loader(
  runtime : Runtime,
  base_dir : Bytes,
  base_dir_len : Int32,
) -> Int32 = "moonbit_quickjs_runtime_enable_fs_module_loader"

///|
/// Removes any registered ES module loader from this runtime.
#borrow(runtime)
extern "C" fn quickjs_runtime_disable_module_loader(runtime : Runtime) -> Int32 = "moonbit_quickjs_runtime_disable_module_loader"

///|
/// Sets a monotonic wall-clock timeout in milliseconds on an interrupt flag.
#borrow(flag)
extern "C" fn quickjs_interrupt_flag_set_timeout_ms(
  flag : InterruptFlag,
  timeout_ms : UInt64,
) -> Int32 = "moonbit_quickjs_interrupt_flag_set_timeout_ms"

///|
/// Clears any active wall-clock timeout on an interrupt flag.
#borrow(flag)
extern "C" fn quickjs_interrupt_flag_clear_timeout(
  flag : InterruptFlag,
) -> Int32 = "moonbit_quickjs_interrupt_flag_clear_timeout"

///|
/// Reports whether the interrupt flag tripped due to its wall-clock deadline.
#borrow(flag)
extern "C" fn quickjs_interrupt_flag_is_timed_out(flag : InterruptFlag) -> Bool = "moonbit_quickjs_interrupt_flag_is_timed_out"

///|
/// Resets the manual flag, wall-clock deadline, and timeout state.
#borrow(flag)
extern "C" fn quickjs_interrupt_flag_reset(flag : InterruptFlag) -> Int32 = "moonbit_quickjs_interrupt_flag_reset"
