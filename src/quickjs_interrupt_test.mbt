///|
test "interrupt flag stops an infinite loop" {
  let runtime = @quickjs.Runtime::new()
  defer runtime.destroy()
  let flag = @quickjs.InterruptFlag::new()
  runtime.set_interrupt(flag)

  let context = runtime.new_context()
  defer context.destroy()
  assert_true(
    context.define_host_function("trip", fn(_name, _args) {
      flag.set(true)
      "true"
    }),
  )

  let value = context.eval("trip(); while (true) {}")
  defer value.destroy()
  assert_true(value.is_exception())
  assert_true(context.exception_message().contains("interrupted"))
}

///|
test "cleared interrupt flag allows the runtime to be reused" {
  let runtime = @quickjs.Runtime::new()
  defer runtime.destroy()
  let flag = @quickjs.InterruptFlag::new()
  runtime.set_interrupt(flag)
  flag.set(true)

  let context = runtime.new_context()
  defer context.destroy()
  let stopped = context.eval("1 + 1")
  defer stopped.destroy()
  assert_true(stopped.is_exception())
  ignore(context.exception_message())

  flag.set(false)
  runtime.clear_interrupt()
  let value = context.eval("20 + 22")
  defer value.destroy()
  inspect(value.to_int32(context), content="42")
}

///|
test "scope helpers destroy runtime, context and values" {
  let answer = @quickjs.Runtime::scope(fn(runtime) {
    runtime.with_context(fn(context) {
      context.with_eval("19 + 23", fn(value) { value.to_int32(context) })
    })
  })
  inspect(answer, content="42")
}
