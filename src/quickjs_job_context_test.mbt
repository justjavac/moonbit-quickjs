///|
test "pending jobs report their owning context" {
  let runtime = @quickjs.Runtime::new()
  defer runtime.destroy()
  let first = runtime.new_context()
  defer first.destroy()
  let second = runtime.new_context()
  defer second.destroy()

  let setup_first = first.eval(
    "globalThis.owner = 'A'; Promise.resolve(1).then(v => { globalThis.done = v; });",
  )
  guard_success(first, setup_first, "failed to schedule first job")
  defer setup_first.destroy()
  let setup_second = second.eval(
    "globalThis.owner = 'B'; Promise.resolve(2).then(v => { globalThis.done = v; });",
  )
  guard_success(second, setup_second, "failed to schedule second job")
  defer setup_second.destroy()

  let mut seen_first = 0
  let mut seen_second = 0
  while runtime.is_job_pending() {
    let result = runtime.execute_pending_job_with_context()
    let status = result.0
    let owner = result.1
    assert_true(status > 0)
    match owner {
      None => abort("job did not report its context")
      Some(context) => {
        defer context.destroy()
        let value = context.eval("owner")
        defer value.destroy()
        if value.to_string_lossy(context) == "A" {
          seen_first = seen_first + 1
        } else if value.to_string_lossy(context) == "B" {
          seen_second = seen_second + 1
        }
      }
    }
  }
  inspect(seen_first, content="1")
  inspect(seen_second, content="1")

  let done_first = first.eval("done")
  defer done_first.destroy()
  let done_second = second.eval("done")
  defer done_second.destroy()
  inspect(done_first.to_int32(first), content="1")
  inspect(done_second.to_int32(second), content="2")
}

///|
test "an empty job queue reports no owning context" {
  let runtime = @quickjs.Runtime::new()
  defer runtime.destroy()
  let result = runtime.execute_pending_job_with_context()
  inspect(result.0, content="0")
  match result.1 {
    None => assert_true(true)
    Some(context) => {
      context.destroy()
      abort("no job should not report an owner")
    }
  }
}
