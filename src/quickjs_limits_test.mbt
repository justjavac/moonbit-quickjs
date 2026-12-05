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
  // The out-of-memory path avoids allocating an error object, so the
  // printable message is either empty or "InternalError: out of memory"
  // depending on the platform allocator.
  let message = context.exception_message()
  assert_true(message == "" || message.contains("out of memory"))
}
