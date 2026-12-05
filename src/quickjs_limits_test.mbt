///|
test "memory limit aborts unbounded allocation" {
  let runtime = @quickjs.Runtime::new()
  defer runtime.destroy()
  runtime.set_memory_limit(1000000U.to_uint64())
  let context = runtime.new_context()
  defer context.destroy()

  let value = context.eval(
    "let text = ''; while (true) { text += 'aaaaaaaaaaaaaaaaaaaaaaaaaaaaaa'; }",
  )
  defer value.destroy()
  assert_true(value.is_exception())
  // QuickJS 2026-06-04 uses a null exception marker in the out-of-memory
  // path to avoid recursion, which has no printable message.
  inspect(context.exception_message(), content="")
}
