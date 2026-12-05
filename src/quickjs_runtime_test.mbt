///|
test "runtime settings and pending jobs" {
  let runtime = @quickjs.Runtime::new()
  defer runtime.destroy()
  let context = runtime.new_context()
  defer context.destroy()

  runtime.set_info("moonbit-quickjs tests")
  runtime.set_memory_limit(64000000U.to_uint64())
  runtime.set_gc_threshold(8000000U.to_uint64())
  runtime.set_max_stack_size(1000000U.to_uint64())
  runtime.update_stack_top()
  runtime.set_can_block(false)
  runtime.set_can_block(true)
  runtime.run_gc()

  let global = context.global_object()
  defer global.destroy()
  assert_true(global.is_object())

  let setup = context.eval(
    "globalThis.pending = 0; Promise.resolve(41).then(v => { globalThis.pending = v + 1; });",
  )
  guard_success(context, setup, "failed to schedule Promise job")
  defer setup.destroy()

  assert_true(runtime.is_job_pending())
  ignore(runtime.execute_pending_job())
  assert_false(runtime.is_job_pending())

  let result = context.eval("pending")
  guard_success(context, result, "failed to read Promise result")
  defer result.destroy()
  inspect(result.to_int32(context), content="42")
}

///|
#warnings("-deprecated")
test "context constructor is equivalent to runtime.new_context" {
  let runtime = @quickjs.Runtime::new()
  defer runtime.destroy()

  let context = @quickjs.Context::new(runtime)
  defer context.destroy()

  let value = context.eval("6 * 7")
  guard_success(context, value, "failed to evaluate multiplication")
  defer value.destroy()
  inspect(value.to_int32(context), content="42")
}
