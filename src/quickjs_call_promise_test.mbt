///|
test "Value::call supports >8 args, this binding, and error propagation" {
  let runtime = @quickjs.Runtime::new()
  defer runtime.destroy()
  let context = runtime.new_context()
  defer context.destroy()

  let obj = context.eval(
    "({ base: 100, sum(...xs) { return this.base + xs.reduce((a, b) => a + b, 0); }, boom() { throw new Error('kaboom'); } })",
  )
  defer obj.destroy()

  let sum_fn = obj.get_property(context, "sum")
  defer sum_fn.destroy()
  assert_true(sum_fn.is_function(context))
  assert_false(obj.is_function(context))

  let args : Array[@quickjs.Value] = []
  for i = 1; i <= 10; i = i + 1 {
    args.push(context.new_int32(i))
  }
  defer (for a in args {
    a.destroy()
  })
  let res = match sum_fn.try_call(context, obj, args) {
    Ok(v) => v
    Err(err) => abort(err.message())
  }
  defer res.destroy()
  inspect(res.to_int32(context), content="155")

  let boom_fn = obj.get_property(context, "boom")
  defer boom_fn.destroy()
  match boom_fn.try_call(context, obj, []) {
    Ok(v) => {
      v.destroy()
      abort("expected boom to throw")
    }
    Err(err) => assert_true(err.message().contains("kaboom"))
  }

  let arr = context.eval("[1, 2, 3]")
  defer arr.destroy()
  assert_true(arr.is_array(context))
  assert_false(obj.is_array(context))
}

///|
test "Promise capability resolves and rejects with real JS Error instances" {
  let runtime = @quickjs.Runtime::new()
  defer runtime.destroy()
  let context = runtime.new_context()
  defer context.destroy()

  let (p1, resolve1, reject1) = match context.new_promise_capability() {
    Ok(t) => t
    Err(err) => abort(err.message())
  }
  defer p1.destroy()
  defer resolve1.destroy()
  defer reject1.destroy()
  assert_eq(p1.promise_state(context), @quickjs.promise_state_pending)

  let undef = context.undefined()
  defer undef.destroy()
  let ok_val = context.new_string("resolved-value")
  defer ok_val.destroy()
  let call_res = resolve1.call(context, undef, [ok_val])
  defer call_res.destroy()
  assert_false(call_res.is_exception())
  assert_eq(p1.promise_state(context), @quickjs.promise_state_fulfilled)
  let settled = p1.promise_result(context)
  defer settled.destroy()
  inspect(settled.to_string_lossy(context), content="resolved-value")

  // Reject with real JS Error and verify JS catch sees `instanceof Error`
  let (p2, resolve2, reject2) = match context.new_promise_capability() {
    Ok(t) => t
    Err(err) => abort(err.message())
  }
  defer p2.destroy()
  defer resolve2.destroy()
  defer reject2.destroy()

  let global = context.global_object()
  defer global.destroy()
  ignore(global.set_property(context, "pendingErr", p2))
  let check_promise = context.eval(
    "pendingErr.catch(e => (e instanceof Error) + ':' + e.message)",
  )
  defer check_promise.destroy()

  let js_err = context.new_error("upstream timeout")
  defer js_err.destroy()
  assert_true(js_err.is_error(context))
  let rej_res = reject2.call(context, undef, [js_err])
  defer rej_res.destroy()
  while runtime.is_job_pending() {
    assert_true(runtime.execute_pending_job() >= 0)
  }
  assert_eq(
    check_promise.promise_state(context),
    @quickjs.promise_state_fulfilled,
  )
  let msg = check_promise.promise_result(context)
  defer msg.destroy()
  inspect(msg.to_string_lossy(context), content="true:upstream timeout")

  // Context::throw_error sets a real Error exception on the context
  let thrown = context.throw_error("host aborted")
  defer thrown.destroy()
  assert_true(thrown.is_exception())
  let exc = context.get_exception()
  defer exc.destroy()
  assert_true(exc.is_error(context))
  inspect(exc.to_string_lossy(context), content="Error: host aborted")
}

///|
test "call, predicates, error constructors, and promise capability handle edge cases safely" {
  let runtime = @quickjs.Runtime::new()
  defer runtime.destroy()
  let context = runtime.new_context()
  defer context.destroy()

  // Value::call with 0 args and Value::try_call on non-function
  let no_arg_fn = context.eval("() => 99")
  defer no_arg_fn.destroy()
  let undef = context.undefined()
  defer undef.destroy()
  let res0 = no_arg_fn.call(context, undef, [])
  defer res0.destroy()
  inspect(res0.to_int32(context), content="99")

  let not_fn = context.new_int32(7)
  defer not_fn.destroy()
  assert_false(not_fn.is_error(context))
  match not_fn.try_call(context, undef, []) {
    Ok(v) => {
      v.destroy()
      abort("expected calling non-function to fail")
    }
    Err(err) => assert_true(err.message().contains("not a function"))
  }

  // Value::is_array on revoked Proxy returns false without leaking or clobbering exceptions
  let revoked = context.eval(
    "(() => { const p = Proxy.revocable([], {}); p.revoke(); return p.proxy; })()",
  )
  defer revoked.destroy()
  assert_false(revoked.is_array(context))
  let after_probe = context.eval("1 + 1")
  defer after_probe.destroy()
  inspect(after_probe.to_int32(context), content="2")

  let pre = context.eval("throw new Error('keep-me')")
  defer pre.destroy()
  assert_false(revoked.is_array(context))
  assert_true(context.exception_message().contains("keep-me"))

  // Empty and embedded-NUL error messages
  let empty_err = context.new_error("")
  defer empty_err.destroy()
  assert_true(empty_err.is_error(context))
  let empty_msg = empty_err.get_property(context, "message")
  defer empty_msg.destroy()
  inspect(empty_msg.to_string_lossy(context), content="")

  let nul_err = context.new_error("a\u{0000}b")
  defer nul_err.destroy()
  let nul_msg = nul_err.get_property(context, "message")
  defer nul_msg.destroy()
  inspect(nul_msg.to_string_lossy(context).length(), content="3")

  // Re-entrant host callback destroying caller handles during Value::call must not UAF
  let target = context.eval("(arg) => { destroyNow(); return arg.label; }")
  let payload = context.eval("({ label: 'survived' })")
  assert_true(
    context.define_host_function("destroyNow", fn(_name, _args) {
      target.destroy()
      payload.destroy()
      "true"
    }),
  )
  let reentrant = match target.try_call(context, undef, [payload]) {
    Ok(v) => v
    Err(err) => abort(err.message())
  }
  defer reentrant.destroy()
  inspect(reentrant.to_string_lossy(context), content="survived")

  // Cross-runtime Value rejected cleanly
  let other_rt = @quickjs.Runtime::new()
  defer other_rt.destroy()
  let other_ctx = other_rt.new_context()
  defer other_ctx.destroy()
  let foreign_val = other_ctx.new_int32(1)
  defer foreign_val.destroy()
  assert_false(foreign_val.is_function(context))
  assert_false(foreign_val.is_array(context))
  assert_false(foreign_val.is_error(context))
  match no_arg_fn.try_call(context, undef, [foreign_val]) {
    Ok(v) => {
      v.destroy()
      abort("expected cross-runtime arg to fail")
    }
    Err(err) => assert_true(err.message().contains("different Runtime"))
  }

  // new_promise_capability fails cleanly when Promise intrinsic is absent
  let base_ctx = match runtime.new_context_with_intrinsics(["base"]) {
    Ok(c) => c
    Err(err) => abort(err.message())
  }
  defer base_ctx.destroy()
  match base_ctx.new_promise_capability() {
    Ok((p, r, j)) => {
      p.destroy()
      r.destroy()
      j.destroy()
      abort("expected missing promise intrinsic to fail")
    }
    Err(err) => assert_true(err.message().contains("Promise"))
  }
}
