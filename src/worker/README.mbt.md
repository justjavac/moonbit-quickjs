# worker

Background QuickJS execution and runtime helpers for `justjavac/quickjs`: run scripts on a dedicated native thread with a large reserved stack, an isolated runtime, JSON input, Promise pumping, timeout and cancellation, plus a timer-backed interrupt watchdog and a native stack probe.

## Usage

```mbt check
///|
test {
  let worker = @worker.Worker::new()
  worker.close()
  inspect(worker.poll() is @worker.WorkerState::Failed, content="true")
}
```

Run a script with JSON input:

```mbt check
///|
test {
  let worker = @worker.Worker::new()
  defer worker.close()
  assert_true(worker.add_script("main.js", "globalThis.twice = x => x * 2"))
  assert_true(worker.set_input_json("{\"n\":21}", global_name="payload"))
  assert_true(
    worker.set_expression("String(globalThis.twice(globalThis.payload.n))"),
  )
  assert_true(worker.start(timeout_ms=5000L))
  match worker.wait(timeout_ms=5000L) {
    @worker.WorkerState::Succeeded =>
      inspect(worker.take_result(), content="42")
    @worker.WorkerState::Failed => fail(worker.take_result())
    @worker.WorkerState::Running => fail("worker timed out")
  }
}
```

Use `watchdog_start` with `@quickjs.Runtime::set_interrupt` to interrupt a runtime from a native timer thread, and `stack_avail_bytes` before setting `Runtime::set_max_stack_size` when running on a thread with a non-default stack size.