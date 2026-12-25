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

///|
test "wall-clock timeout interrupts infinite loop on single thread and resets cleanly" {
  let runtime = @quickjs.Runtime::new()
  defer runtime.destroy()
  let flag = @quickjs.InterruptFlag::new()
  runtime.set_interrupt(flag)

  let context = runtime.new_context()
  defer context.destroy()

  flag.set_timeout_ms(25UL)
  let stuck = context.eval("let i = 0; while (true) { i++; }")
  defer stuck.destroy()
  assert_true(stuck.is_exception())
  assert_true(flag.is_timed_out())
  assert_true(context.exception_message().contains("interrupted"))

  // Reset allows immediate reuse of the same runtime and context
  flag.reset()
  assert_false(flag.is_timed_out())
  flag.set_timeout_ms(2000UL)
  let ok = context.eval("6 * 7")
  defer ok.destroy()
  assert_false(ok.is_exception())
  assert_false(flag.is_timed_out())
  inspect(ok.to_int32(context), content="42")
  flag.clear_timeout()
}

///|
test "timeout clear, zero disable, re-arm, manual interaction, and overflow guard" {
  let runtime = @quickjs.Runtime::new()
  defer runtime.destroy()
  let flag = @quickjs.InterruptFlag::new()
  runtime.set_interrupt(flag)

  let context = runtime.new_context()
  defer context.destroy()

  // Trigger timeout, then verify clear_timeout resets timed_out and resumes eval
  flag.set_timeout_ms(15UL)
  let stuck = context.eval("while (true) {}")
  defer stuck.destroy()
  assert_true(stuck.is_exception())
  assert_true(flag.is_timed_out())
  ignore(context.exception_message())

  flag.clear_timeout()
  assert_false(flag.is_timed_out())
  let resumed = context.eval("1 + 2")
  defer resumed.destroy()
  inspect(resumed.to_int32(context), content="3")

  // Re-arming directly after a timeout clears timed_out
  flag.set_timeout_ms(15UL)
  let stuck2 = context.eval("while (true) {}")
  defer stuck2.destroy()
  assert_true(flag.is_timed_out())
  ignore(context.exception_message())
  flag.set_timeout_ms(2000UL)
  assert_false(flag.is_timed_out())
  let ok_rearm = context.eval("10 + 5")
  defer ok_rearm.destroy()
  inspect(ok_rearm.to_int32(context), content="15")

  // Manual interrupt leaves is_timed_out() false, and clear_timeout / set_timeout_ms(0) preserve manual flag
  flag.set(true)
  flag.clear_timeout()
  let manual_stop = context.eval("while (true) {}")
  defer manual_stop.destroy()
  assert_true(manual_stop.is_exception())
  assert_false(flag.is_timed_out())
  ignore(context.exception_message())

  flag.set_timeout_ms(0UL)
  let still_stopped = context.eval("while (true) {}")
  defer still_stopped.destroy()
  assert_true(still_stopped.is_exception())
  assert_false(flag.is_timed_out())
  ignore(context.exception_message())

  // reset() clears both manual flag and timeout
  flag.reset()
  // Max UInt64 timeout must saturate instead of wrapping around and tripping immediately
  flag.set_timeout_ms(0xFFFF_FFFF_FFFF_FFFFUL)
  let max_ok = context.eval("40 + 2")
  defer max_ok.destroy()
  assert_false(max_ok.is_exception())
  assert_false(flag.is_timed_out())
  inspect(max_ok.to_int32(context), content="42")
  flag.reset()
}
