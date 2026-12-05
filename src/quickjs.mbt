///|
/// Public facade for `justjavac/quickjs`.
///
/// The implementation lives in `justjavac/quickjs/core`; this package only
/// re-exports it so existing users keep importing `@quickjs` and calling
/// `@quickjs.Runtime::new()`, `@quickjs.Context::eval()`, and so on.
pub using @core {
  type Context,
  type EvalOptions,
  type InterruptFlag,
  type QuickJsError,
  type Runtime,
  type Value,
  eval_flag_async,
  eval_flag_backtrace_barrier,
  eval_flag_compile_only,
  eval_flag_strict,
  eval_type_direct,
  eval_type_global,
  eval_type_indirect,
  eval_type_module,
  promise_state_fulfilled,
  promise_state_pending,
  promise_state_rejected,
}
