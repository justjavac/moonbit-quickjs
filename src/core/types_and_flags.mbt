///|
/// Owns the underlying QuickJS runtime and scheduler state.
///
/// A `Runtime` is the root handle for every other object in this package.
/// Create one runtime first, derive one or more contexts from it, and destroy
/// the runtime after every context and value has already been released.
///
/// # Lifecycle
///
/// - Create the runtime with `Runtime::new()`
/// - Create contexts with `Runtime::new_context()`
/// - Destroy all `Value` and `Context` handles before `Runtime::destroy()`
///
/// # Example
/// ```mbt check
/// test {
///   let runtime = @core.Runtime::new()
///   let context = runtime.new_context()
///   let result = context.eval("1 + 2")
///   inspect(result.to_int32(context), content="3")
///   result.destroy()
///   context.destroy()
///   runtime.destroy()
/// }
/// ```
#external
pub type Runtime

///|
/// A shared flag that can interrupt long-running JavaScript on a runtime.
///
/// Create one flag, attach it with `Runtime::set_interrupt()`, and set it from
/// the host (for example from a deadline timer) to abort the current script.
/// Clearing the flag lets the same runtime be reused afterwards.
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
///   assert_true(
///     context.define_host_function("stop", (_, _) => {
///       flag.set(true)
///       "true"
///     }),
///   )
///   let value = context.eval("stop(); while (true) {}")
///   defer value.destroy()
///   assert_true(value.is_exception())
///
///   flag.set(false)
///   runtime.clear_interrupt()
///   let recovered = context.eval("1 + 1")
///   defer recovered.destroy()
///   inspect(recovered.to_int32(context), content="2")
/// }
/// ```
#external
pub type InterruptFlag

///|
/// Represents a QuickJS execution context created from a runtime.
///
/// Contexts hold JavaScript globals, evaluation state, and exception state.
/// Multiple contexts can share a runtime while keeping their own global object.
/// Destroy the context after every value created from it has been destroyed.
///
/// # Example
/// ```mbt check
/// test {
///   let runtime = @core.Runtime::new()
///   let context = runtime.new_context()
///   let value = context.eval("'moon' + 'bit'")
///   inspect(value.to_string_lossy(context), content="moonbit")
///   value.destroy()
///   context.destroy()
///   runtime.destroy()
/// }
/// ```
#external
pub type Context

///|
/// Wraps a JavaScript value produced by QuickJS.
///
/// A `Value` may represent primitives, objects, arrays, exceptions, or
/// special values such as `null` and `undefined`. Values use explicit
/// lifetime management, so call `Value::destroy()` once the handle is no
/// longer needed.
///
/// # Example
/// ```mbt check
/// test {
///   let runtime = @core.Runtime::new()
///   let context = runtime.new_context()
///   let value = context.new_bool(true)
///   inspect(value.to_bool(context), content="true")
///   value.destroy()
///   context.destroy()
///   runtime.destroy()
/// }
/// ```
#external
pub type Value

///|
/// Evaluates code as a global script.
///
/// Use this as the default mode for ordinary snippets that should run against
/// the current context global object. Evaluation types occupy the low bits of
/// the QuickJS flag word and can be combined with `eval_flag_*` constants.
pub let eval_type_global : Int32 = 0

///|
/// Evaluates code as an ES module.
///
/// Combine this with module source text when you want `import` or `export`
/// syntax to be parsed by QuickJS.
pub let eval_type_module : Int32 = 1

///|
/// Marks the source as a direct `eval(...)` call.
///
/// This mirrors QuickJS evaluation semantics for code that should behave like
/// a direct JavaScript `eval`.
pub let eval_type_direct : Int32 = 2

///|
/// Marks the source as an indirect `eval(...)` call.
///
/// This is useful when you need QuickJS to apply indirect-eval scoping rules.
pub let eval_type_indirect : Int32 = 3

///|
/// Requests strict-mode parsing during evaluation.
///
/// Combine this flag with an evaluation type such as `eval_type_global`.
/// For example, `eval_type_global | eval_flag_strict` evaluates a top-level
/// script in strict mode.
///
/// # Example
/// ```mbt check
/// test {
///   let runtime = @core.Runtime::new()
///   defer runtime.destroy()
///   let context = runtime.new_context()
///   defer context.destroy()
///
///   let value = context.eval(
///     "function f() { return this; } f()",
///     flags=@core.eval_type_global | @core.eval_flag_strict,
///   )
///   defer value.destroy()
///   inspect(value.is_undefined(), content="true")
/// }
/// ```
pub let eval_flag_strict : Int32 = 1 << 3

///|
/// Compiles the source without executing it immediately.
///
/// This is typically combined with one of the evaluation type constants when
/// the host wants syntax validation or precompilation without running the
/// script body immediately.
pub let eval_flag_compile_only : Int32 = 1 << 5

///|
/// Prevents the current stack trace from crossing this evaluation boundary.
///
/// This can be useful when embedding QuickJS and controlling how errors are
/// surfaced back to host code, especially when you want the embedding layer to
/// hide internal helper frames.
pub let eval_flag_backtrace_barrier : Int32 = 1 << 6

///|
/// Enables async function and top-level async related evaluation behavior.
///
/// Use this when the evaluated source should participate in QuickJS async
/// execution semantics, such as scheduling Promise jobs that the host will
/// later drive with `Runtime::execute_pending_job()`.
pub let eval_flag_async : Int32 = 1 << 7

///|
/// Indicates a JavaScript Promise that is still pending.
pub let promise_state_pending : Int32 = 0

///|
/// Indicates a JavaScript Promise that has been fulfilled with a value.
pub let promise_state_fulfilled : Int32 = 1

///|
/// Indicates a JavaScript Promise that has been rejected with a reason.
pub let promise_state_rejected : Int32 = 2
