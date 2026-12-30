///|
/// A native watchdog timer that interrupts a QuickJS runtime when a deadline
/// expires.
///
/// Keep the `Watchdog` (and the attached `InterruptFlag` and `Runtime`) alive
/// until `Watchdog::stop()` returns.
pub struct Watchdog {
  mut handle : UInt64
}

///|
#borrow(flag)
extern "c" fn watchdog_start_ffi(
  flag : @core.InterruptFlag,
  timeout_ms : Int64,
) -> UInt64 = "moonbit_quickjs_watchdog_start"

///|
extern "c" fn watchdog_stop_ffi(handle : UInt64) -> Unit = "moonbit_quickjs_watchdog_stop"

///|
/// Starts a native timer that sets `flag` after `timeout_ms` milliseconds.
///
/// The returned watchdog is inactive when the timer thread cannot be created
/// or `flag` is invalid; `Watchdog::stop()` is always safe to call.
///
/// # Example
/// ```mbt check
/// test {
///   let runtime = @core.Runtime::new()
///   defer runtime.destroy()
///   let context = runtime.new_context()
///   defer context.destroy()
///   let flag = @core.InterruptFlag::new()
///   runtime.set_interrupt(flag)
///   defer runtime.clear_interrupt()
///   let watchdog = @worker.watchdog_start(flag, 5000L)
///   defer watchdog.stop()
///   let value = context.eval("1 + 1")
///   defer value.destroy()
///   inspect(value.to_int32(context), content="2")
/// }
/// ```
pub fn watchdog_start(
  flag : @core.InterruptFlag,
  timeout_ms : Int64,
) -> Watchdog {
  @native.link()
  { handle: watchdog_start_ffi(flag, timeout_ms), }
}

///|
/// Stops the watchdog timer and waits for its thread to exit.
///
/// Calling `stop()` more than once is safe; later calls are no-ops.
pub fn Watchdog::stop(self : Watchdog) -> Unit {
  if self.handle != 0UL {
    let handle = self.handle
    self.handle = 0UL
    watchdog_stop_ffi(handle)
  }
}

///|
extern "c" fn stack_avail_bytes_ffi() -> Int64 = "moonbit_quickjs_stack_avail_bytes"

///|
/// Returns the approximate remaining bytes on the current native stack.
///
/// Call this before `Runtime::set_max_stack_size()` when a runtime runs on a
/// thread whose stack size differs from a normal application thread.
pub fn stack_avail_bytes() -> Int64 {
  @native.link()
  stack_avail_bytes_ffi()
}
