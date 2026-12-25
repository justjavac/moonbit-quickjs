///|
/// Creates a fresh QuickJS runtime.
///
/// The runtime owns allocator state, garbage collection, and the pending job
/// queue shared by contexts created from it. Create one runtime first, then
/// derive the contexts that should share its memory limits and job queue.
pub fn Runtime::new() -> Runtime {
  @native.link()
  quickjs_runtime_new()
}

///|
/// Creates an interrupt flag that can stop JavaScript running on a runtime.
///
/// Attach it with `Runtime::set_interrupt()` and set it to `true` from the host
/// when a deadline expires. The flag is refcounted, so the runtime keeps it
/// alive until the runtime is destroyed or the handler is cleared.
pub fn InterruptFlag::new() -> InterruptFlag {
  quickjs_interrupt_flag_new()
}

///|
/// Sets or clears the manual interrupt flag.
///
/// Setting it to `true` aborts the current JavaScript execution with an
/// "interrupted" error. Clearing it leaves any armed wall-clock timeout
/// untouched; call `InterruptFlag::clear_timeout()` or `InterruptFlag::reset()`
/// to clear a wall-clock deadline as well.
pub fn InterruptFlag::set(self : InterruptFlag, value : Bool) -> Unit {
  quickjs_interrupt_flag_set(self, value)
}

///|
/// Arms a monotonic wall-clock timeout in milliseconds on this interrupt flag.
///
/// Once the deadline expires while JavaScript is executing, QuickJS aborts the
/// script with an "interrupted" error even on a single-threaded event loop, and
/// `InterruptFlag::is_timed_out()` reports `true`. The deadline persists across
/// evaluations until cleared with `InterruptFlag::clear_timeout()`,
/// `InterruptFlag::reset()`, or `set_timeout_ms(0UL)`. Passing `0` clears the
/// timeout without touching the manual boolean flag.
///
/// # Example
/// ```mbt check
/// test {
///   let runtime = @core.Runtime::new()
///   defer runtime.destroy()
///   let flag = @core.InterruptFlag::new()
///   runtime.set_interrupt(flag)
///   let context = runtime.new_context()
///   defer context.destroy()
///
///   flag.set_timeout_ms(2000UL)
///   let value = context.eval("20 + 22")
///   defer value.destroy()
///   inspect(value.to_int32(context), content="42")
///   assert_false(flag.is_timed_out())
///   flag.clear_timeout()
///   flag.reset()
/// }
/// ```
pub fn InterruptFlag::set_timeout_ms(
  self : InterruptFlag,
  timeout_ms : UInt64,
) -> Unit {
  ignore(quickjs_interrupt_flag_set_timeout_ms(self, timeout_ms))
}

///|
/// Clears any active wall-clock timeout and timeout flag on this interrupt flag.
pub fn InterruptFlag::clear_timeout(self : InterruptFlag) -> Unit {
  ignore(quickjs_interrupt_flag_clear_timeout(self))
}

///|
/// Reports whether this interrupt flag tripped because its wall-clock timeout expired.
pub fn InterruptFlag::is_timed_out(self : InterruptFlag) -> Bool {
  quickjs_interrupt_flag_is_timed_out(self)
}

///|
/// Clears the manual flag, wall-clock timeout, and timeout status so the flag
/// can be reused for the next request or execution slice.
pub fn InterruptFlag::reset(self : InterruptFlag) -> Unit {
  ignore(quickjs_interrupt_flag_reset(self))
}

///|
/// Installs a MoonBit function as the source loader for ES modules.
///
/// The loader receives a module specifier and returns the source text, or
/// `None` when the module cannot be found. Returning `None` surfaces as a
/// normal QuickJS reference error at the `import` site. Installing a new
/// loader replaces the previous one.
///
/// # Example
/// ```mbt check
/// test {
///   let runtime = @core.Runtime::new()
///   defer runtime.destroy()
///   assert_true(
///     runtime.set_module_loader(name => {
///       if name == "answer" {
///         Some("export const answer = 42;")
///       } else {
///         None
///       }
///     }),
///   )
///   let context = runtime.new_context()
///   defer context.destroy()
///
///   match
///     context.eval_checked(
///       "import { answer } from 'answer'; answer",
///       options=@core.EvalOptions::for_module(),
///     ) {
///     Ok(promise) => {
///       defer promise.destroy()
///       while runtime.is_job_pending() {
///         ignore(runtime.execute_pending_job())
///       }
///     }
///     Err(error) => fail(error.message())
///   }
/// }
/// ```
pub fn Runtime::set_module_loader(
  self : Runtime,
  loader : (String) -> String?,
) -> Bool {
  let adapted : (Bytes) -> Bytes = fn(name) {
    match loader(@ffi.from_cstr(name)) {
      Some(source) => @ffi.to_cstr(source)
      None => @ffi.to_cstr("")
    }
  }
  quickjs_runtime_set_module_loader(
    self,
    fn(handler, name) { handler(name) },
    adapted,
  ) ==
  0
}

///|
/// Installs an interrupt flag on this runtime.
///
/// QuickJS checks the flag frequently while interpreting JavaScript, including
/// inside tight loops. Replacing an existing handler is safe; the old flag is
/// released automatically.
pub fn Runtime::set_interrupt(self : Runtime, flag : InterruptFlag) -> Unit {
  quickjs_runtime_set_interrupt(self, flag)
}

///|
/// Removes the interrupt handler from this runtime.
///
/// The flag object remains usable and can be attached again later. Calling
/// `InterruptFlag::set(flag, false)` alone also resumes execution while the
/// handler stays attached.
pub fn Runtime::clear_interrupt(self : Runtime) -> Unit {
  quickjs_runtime_clear_interrupt(self)
}

///|
/// Runs `f` with a fresh runtime and always destroys it afterwards.
///
/// This is the safest way to own a runtime because `defer` releases it even
/// when the callback exits early.
///
/// # Example
/// ```mbt check
/// test {
///   let answer = @core.Runtime::scope(runtime => {
///     runtime.with_context(context => {
///       context.with_eval("40 + 2", value => value.to_int32(context))
///     })
///   })
///   inspect(answer, content="42")
/// }
/// ```
pub fn[T] Runtime::scope(f : (Runtime) -> T) -> T {
  let runtime = Runtime::new()
  defer runtime.destroy()
  f(runtime)
}

///|
/// Runs `f` with a fresh context and always destroys it afterwards.
///
/// Values created inside `f` should still be destroyed by the caller, or use
/// `Context::with_eval()` for a single evaluated value.
///
/// # Example
/// ```mbt check
/// test {
///   let runtime = @core.Runtime::new()
///   defer runtime.destroy()
///   let answer = runtime.with_context(context => {
///     context.with_eval("6 * 7", value => value.to_int32(context))
///   })
///   inspect(answer, content="42")
/// }
/// ```
pub fn[T] Runtime::with_context(self : Runtime, f : (Context) -> T) -> T {
  let context = self.new_context()
  defer context.destroy()
  f(context)
}

///|
/// Destroys the runtime and releases its native resources.
///
/// Destroy every context and value created from the runtime before calling
/// this method. After destruction the runtime handle must not be used again.
pub fn Runtime::destroy(self : Runtime) -> Unit {
  quickjs_runtime_destroy(self)
}

///|
/// Stores an informational label on the runtime.
///
/// QuickJS uses this string for diagnostics and embedding metadata.
pub fn Runtime::set_info(self : Runtime, info : String) -> Unit {
  quickjs_runtime_set_info(self, @ffi.to_cstr(info))
}

///|
/// Sets the maximum heap size that QuickJS may use for this runtime.
///
/// This limit is expressed in bytes and is best configured before executing
/// untrusted or memory-intensive scripts.
pub fn Runtime::set_memory_limit(self : Runtime, limit : UInt64) -> Unit {
  quickjs_runtime_set_memory_limit(self, limit)
}

///|
/// Sets the garbage-collection threshold in bytes.
///
/// Lower values trigger more frequent collections, while higher values favor
/// throughput over prompt reclamation.
pub fn Runtime::set_gc_threshold(self : Runtime, threshold : UInt64) -> Unit {
  quickjs_runtime_set_gc_threshold(self, threshold)
}

///|
/// Sets the maximum native stack size observed by QuickJS.
///
/// This can help bound recursion depth in embedded use cases.
pub fn Runtime::set_max_stack_size(self : Runtime, stack_size : UInt64) -> Unit {
  quickjs_runtime_set_max_stack_size(self, stack_size)
}

///|
/// Refreshes the current native stack top used by QuickJS stack checks.
///
/// Call this if the embedding environment changes the effective stack frame
/// origin before running more JavaScript work.
pub fn Runtime::update_stack_top(self : Runtime) -> Unit {
  quickjs_runtime_update_stack_top(self)
}

///|
/// Allows or forbids blocking operations inside QuickJS.
///
/// Embedders that need strict non-blocking behavior can disable blocking at
/// runtime with this switch.
pub fn Runtime::set_can_block(self : Runtime, can_block : Bool) -> Unit {
  quickjs_runtime_set_can_block(self, can_block)
}

///|
/// Runs a garbage-collection cycle immediately.
///
/// This is useful after releasing many values or before measuring retained
/// memory in tests and embedding diagnostics.
pub fn Runtime::run_gc(self : Runtime) -> Unit {
  quickjs_runtime_run_gc(self)
}

///|
/// Reports whether the runtime still has pending Promise jobs.
///
/// Use this together with `Runtime::execute_pending_job()` when the host needs
/// to drive the QuickJS job queue manually.
pub fn Runtime::is_job_pending(self : Runtime) -> Bool {
  quickjs_runtime_is_job_pending(self)
}

///|
/// Executes one pending job from the QuickJS job queue.
///
/// Hosts that manually drive Promise resolution typically call this in a loop
/// while `Runtime::is_job_pending()` remains true. The returned integer is the
/// raw QuickJS status code for that job.
///
/// # Example
/// ```mbt check
/// test {
///   let runtime = @core.Runtime::new()
///   defer runtime.destroy()
///   let context = runtime.new_context()
///   defer context.destroy()
///
///   let setup = context.eval(
///     "globalThis.pending = 0; Promise.resolve(41).then(v => { globalThis.pending = v + 1; });",
///   )
///   defer setup.destroy()
///
///   while runtime.is_job_pending() {
///     ignore(runtime.execute_pending_job())
///   }
///
///   let result = context.eval("pending")
///   defer result.destroy()
///   inspect(result.to_int32(context), content="42")
/// }
/// ```
pub fn Runtime::execute_pending_job(self : Runtime) -> Int32 {
  quickjs_runtime_execute_pending_job(self)
}

///|
/// Executes one pending job and reports which context owned it.
///
/// Returns the raw status together with a borrowed handle to the owning
/// context. The returned handle is a separate alias: destroying it releases
/// only the alias and never frees the original context. `None` means there
/// was no job or the job failed; use `Runtime::is_job_pending()` and the
/// context exception state for details.
///
/// # Example
/// ```mbt check
/// test {
///   let runtime = @core.Runtime::new()
///   defer runtime.destroy()
///   let context = runtime.new_context()
///   defer context.destroy()
///
///   let setup = context.eval(
///     "globalThis.owner = 'A'; Promise.resolve(1).then(v => { globalThis.done = v; });",
///   )
///   defer setup.destroy()
///
///   while runtime.is_job_pending() {
///     let result = runtime.execute_pending_job_with_context()
///     assert_true(result.0 > 0)
///     match result.1 {
///       None => fail("job did not report its context")
///       Some(job_context) => {
///         defer job_context.destroy()
///         let owner = job_context.eval("owner")
///         defer owner.destroy()
///         inspect(owner.to_string_lossy(job_context), content="A")
///       }
///     }
///   }
///
///   let done = context.eval("done")
///   defer done.destroy()
///   inspect(done.to_int32(context), content="1")
/// }
/// ```
pub fn Runtime::execute_pending_job_with_context(
  self : Runtime,
) -> (Int32, Context?) {
  ignore(quickjs_runtime_execute_pending_job_ex(self))
  let status = quickjs_runtime_last_job_status(self)
  if status > 0 && quickjs_runtime_has_job_context(self) {
    (status, Some(quickjs_runtime_take_job_context(self)))
  } else {
    (status, None)
  }
}

///|
/// Creates a new execution context owned by this runtime.
///
/// This is the usual entry point for evaluating scripts and constructing
/// JavaScript values. Each context gets its own globals while still sharing
/// the runtime scheduler and memory configuration.
pub fn Runtime::new_context(self : Runtime) -> Context {
  Context::new(self)
}

///|
/// Enables filesystem-backed ES module loading for contexts owned by this
/// runtime. Relative specifiers are resolved against the importing module;
/// when the entry has no directory component, `base_dir` is used instead.
/// This replaces any module loader previously registered with
/// `Runtime::set_module_loader`.
pub fn Runtime::enable_fs_module_loader(
  self : Runtime,
  base_dir~ : String = "",
) -> Unit {
  let bytes = @ffi.to_cstr(base_dir)
  ignore(quickjs_runtime_enable_fs_module_loader(self, bytes, cstr_len(bytes)))
}

///|
/// Removes the ES module loader, whether filesystem-backed or MoonBit-backed.
pub fn Runtime::disable_module_loader(self : Runtime) -> Unit {
  ignore(quickjs_runtime_disable_module_loader(self))
}
