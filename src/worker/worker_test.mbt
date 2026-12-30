///|
test "worker runs scripts with JSON input and Promise result" {
  let worker = @worker.Worker::new()
  defer worker.close()
  assert_true(worker.add_script("lib.js", "globalThis.twice = (x) => x * 2;"))
  assert_true(worker.set_input_json("{\"n\":21}", global_name="payload"))
  assert_true(
    worker.set_expression(
      "Promise.resolve(globalThis.twice(globalThis.payload.n)).then(v => String(v))",
    ),
  )
  assert_true(worker.start(timeout_ms=10000L))
  match worker.wait(timeout_ms=10000L) {
    @worker.WorkerState::Succeeded => assert_eq(worker.take_result(), "42")
    @worker.WorkerState::Failed =>
      fail("worker failed: " + worker.take_result())
    @worker.WorkerState::Running => {
      worker.cancel()
      fail("worker timed out")
    }
  }
}

///|
test "worker reports script errors and invalid input" {
  let script_error = @worker.Worker::new()
  defer script_error.close()
  assert_true(
    script_error.add_script("throw.js", "throw new Error('WORKER_BOOM_123');"),
  )
  assert_true(script_error.set_expression("'unreachable'"))
  assert_true(script_error.start(timeout_ms=5000L))
  match script_error.wait(timeout_ms=5000L) {
    @worker.WorkerState::Failed => {
      let text = script_error.take_result()
      assert_true(text.contains("WORKER_BOOM_123"))
      assert_true(text.contains("worker: script error"))
    }
    @worker.WorkerState::Running => fail("script error worker timed out")
    @worker.WorkerState::Succeeded =>
      fail("script error worker unexpectedly succeeded")
  }

  let bad_input = @worker.Worker::new()
  defer bad_input.close()
  assert_true(bad_input.add_script("ok.js", "globalThis.ok = true;"))
  assert_true(bad_input.set_input_json("{not json"))
  assert_true(bad_input.set_expression("'unreachable'"))
  assert_true(bad_input.start(timeout_ms=5000L))
  match bad_input.wait(timeout_ms=5000L) {
    @worker.WorkerState::Failed =>
      assert_true(bad_input.take_result().contains("worker: input JSON"))
    @worker.WorkerState::Running => fail("bad input worker timed out")
    @worker.WorkerState::Succeeded =>
      fail("bad input worker unexpectedly succeeded")
  }
}

///|
test "worker timeout and cancellation interrupt runaway scripts" {
  let timed_out = @worker.Worker::new()
  defer timed_out.close()
  assert_true(timed_out.add_script("loop.js", "while (true) {}"))
  assert_true(timed_out.set_expression("'done'"))
  assert_true(timed_out.start(timeout_ms=30L))
  match timed_out.wait(timeout_ms=5000L) {
    @worker.WorkerState::Failed =>
      assert_true(timed_out.take_result().length() > 0)
    @worker.WorkerState::Running => fail("runaway script did not time out")
    @worker.WorkerState::Succeeded =>
      fail("runaway script unexpectedly succeeded")
  }

  let cancelled = @worker.Worker::new()
  defer cancelled.close()
  assert_true(cancelled.add_script("loop.js", "while (true) {}"))
  assert_true(cancelled.set_expression("'done'"))
  assert_true(cancelled.start(timeout_ms=10000L))
  cancelled.cancel()
  match cancelled.wait(timeout_ms=5000L) {
    @worker.WorkerState::Failed =>
      assert_true(cancelled.take_result() == "worker: cancelled")
    @worker.WorkerState::Running => fail("cancelled script did not stop")
    @worker.WorkerState::Succeeded =>
      fail("cancelled script unexpectedly succeeded")
  }
}

///|
test "watchdog interrupts a runtime and stack probe reports space" {
  let runtime = @core.Runtime::new()
  defer runtime.destroy()
  let context = runtime.new_context()
  defer context.destroy()
  let flag = @core.InterruptFlag::new()
  runtime.set_interrupt(flag)
  defer runtime.clear_interrupt()
  let watchdog = @worker.watchdog_start(flag, 30L)
  defer watchdog.stop()
  let value = context.eval("while (true) {}")
  defer value.destroy()
  assert_true(value.is_exception())
  flag.set(false)
  let next = context.eval("1 + 2")
  defer next.destroy()
  inspect(next.to_int32(context), content="3")
  assert_true(@worker.stack_avail_bytes() > 0L)
}
