///|
test "host callback passes arguments as JSON and returns values" {
  let runtime = @quickjs.Runtime::new()
  defer runtime.destroy()
  let context = runtime.new_context()
  defer context.destroy()

  let calls = Ref("")
  assert_true(
    context.define_host_function("hostCall", fn(name, args) {
      calls.val = name + "|" + args
      "{\"sum\":42}"
    }),
  )
  assert_true(
    context.define_host_function("version", fn(name, args) {
      ignore(name)
      ignore(args)
      "1"
    }),
  )

  let result = context.eval("hostCall('x', 2, true).sum + version()")
  guard_success(context, result, "failed to call host callbacks")
  defer result.destroy()
  inspect(result.to_int32(context), content="43")
  inspect(calls.val, content="hostCall|[\"x\",2,true]")
}

///|
test "host callback supports nested names and replacement" {
  let runtime = @quickjs.Runtime::new()
  defer runtime.destroy()
  let context = runtime.new_context()
  defer context.destroy()

  assert_true(
    context.define_host_function("Fus.hostCall", fn(name, args) {
      ignore(args)
      "{\"version\":1,\"name\":\"" + name + "\"}"
    }),
  )

  let first = context.eval("Fus.hostCall().version")
  guard_success(context, first, "failed to call nested host callback")
  defer first.destroy()
  inspect(first.to_int32(context), content="1")

  assert_true(
    context.define_host_function("Fus.hostCall", fn(name, args) {
      ignore(name)
      ignore(args)
      "{\"version\":2}"
    }),
  )

  let second = context.eval("Fus.hostCall().version")
  guard_success(context, second, "failed to call replaced host callback")
  defer second.destroy()
  inspect(second.to_int32(context), content="2")
}

///|
test "invalid host callback JSON surfaces as JavaScript exception" {
  let runtime = @quickjs.Runtime::new()
  defer runtime.destroy()
  let context = runtime.new_context()
  defer context.destroy()

  assert_true(
    context.define_host_function("badHost", fn(name, args) {
      ignore(name)
      ignore(args)
      "not json"
    }),
  )

  let result = context.eval("badHost()")
  assert_true(result.is_exception())
  result.destroy()
  let message = context.exception_message()
  inspect(message.length() > 0, content="true")
}
