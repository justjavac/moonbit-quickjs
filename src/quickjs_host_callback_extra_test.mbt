///|
test "host callbacks survive one hundred thousand calls" {
  let runtime = @quickjs.Runtime::new()
  defer runtime.destroy()
  let context = runtime.new_context()
  defer context.destroy()

  assert_true(context.define_host_function("ping", (_, args) => args))
  let total = context.with_eval(
    "let total = 0; for (let i = 0; i < 100000; i++) { if (ping(i)[0] >= 0) { total++; } }; total",
    value => value.to_int32(context),
  )
  assert_eq(total, 100000)
  runtime.run_gc()
}

///|
test "invalid host callback names are rejected" {
  let runtime = @quickjs.Runtime::new()
  defer runtime.destroy()
  let context = runtime.new_context()
  defer context.destroy()

  assert_true(!context.define_host_function("", (_, _) => "null"))
  ignore(context.exception_message())
  assert_true(!context.define_host_function("a.", (_, _) => "null"))
  ignore(context.exception_message())
  assert_true(!context.define_host_function("a..b", (_, _) => "null"))
  ignore(context.exception_message())
}

///|
test "host callbacks can re-enter JavaScript" {
  let runtime = @quickjs.Runtime::new()
  defer runtime.destroy()
  let context = runtime.new_context()
  defer context.destroy()

  assert_true(
    context.define_host_function("evaluate", (_, _) => {
      let value = context.eval("6 * 7")
      defer value.destroy()
      "{\"value\":\{value.to_int32(context)}}"
    }),
  )
  let answer = context.with_eval("evaluate().value", value => {
    value.to_int32(context)
  })
  assert_eq(answer, 42)
}
