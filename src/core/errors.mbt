///|
/// A structured QuickJS error returned by the checked API.
///
/// `message()` returns the pending JavaScript exception text when one exists;
/// `code()` returns the raw QuickJS status code when the failure came from a
/// conversion or property operation. When no exception is pending the message
/// is `QuickJS operation failed` and the code is `-1`.
///
/// # Example
/// ```mbt check
/// test {
///   let runtime = @core.Runtime::new()
///   defer runtime.destroy()
///   let context = runtime.new_context()
///   defer context.destroy()
///
///   match context.eval_checked("throw new Error('boom')") {
///     Ok(value) => {
///       defer value.destroy()
///       fail("expected an error")
///     }
///     Err(error) => {
///       assert_true(error.message().contains("boom"))
///       inspect(error.code(), content="-1")
///     }
///   }
/// }
/// ```
pub struct QuickJsError {
  text : String
  status : Int32
}

///|
/// Creates a QuickJS error.
pub fn QuickJsError::new(text : String, status~ : Int32 = -1) -> QuickJsError {
  { text, status, }
}

///|
/// Returns the human-readable error message.
pub fn QuickJsError::message(self : QuickJsError) -> String {
  self.text
}

///|
/// Returns the raw QuickJS status code, or `-1` when no code is available.
pub fn QuickJsError::code(self : QuickJsError) -> Int32 {
  self.status
}

///|
/// Turns the pending context exception into a `QuickJsError`.
fn error_from_context(context : Context) -> QuickJsError {
  if quickjs_context_has_exception(context) {
    QuickJsError::new(context.exception_message())
  } else {
    QuickJsError::new("QuickJS operation failed")
  }
}

///|
/// Options for evaluating JavaScript source.
pub struct EvalOptions {
  filename : String
  flags : Int32
}

///|
/// Creates evaluation options.
///
/// The defaults match `Context::eval()`: a global script named `<eval>`.
pub fn EvalOptions::new(
  filename~ : String = "<eval>",
  flags~ : Int32 = eval_type_global,
) -> EvalOptions {
  { filename, flags, }
}

///|
/// Creates options for evaluating an ES module.
///
/// The returned options use `eval_type_module`, so `import` and `export`
/// syntax is accepted. Module evaluation returns a Promise; drive the runtime
/// job queue with `Runtime::execute_pending_job()` before reading results.
/// See `Runtime::set_module_loader()` for a complete example.
pub fn EvalOptions::for_module(filename~ : String = "<module>") -> EvalOptions {
  EvalOptions::new(filename~, flags=eval_type_module)
}
