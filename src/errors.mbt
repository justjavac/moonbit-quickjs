///|
/// A structured QuickJS error returned by the checked API.
///
/// `message` is the JavaScript exception text when one is pending, and
/// `code` is the raw QuickJS status code when the failure came from a
/// conversion or property operation.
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
pub fn EvalOptions::for_module(filename~ : String = "<module>") -> EvalOptions {
  EvalOptions::new(filename~, flags=eval_type_module)
}
