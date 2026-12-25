///|
test "Value-level host functions pass Values directly, preserve this, and return borrowed args" {
  let runtime = @quickjs.Runtime::new()
  defer runtime.destroy()
  let context = runtime.new_context()
  defer context.destroy()

  // Returning a borrowed argument directly without cloning must keep JS object identity
  assert_true(
    context.define_function("host.echo", fn(_ctx, _this, args) {
      if args.length() < 1 {
        return Err("missing argument")
      }
      Ok(args[0])
    }),
  )
  let identity = context.eval(
    "const obj = { tag: 'same' }; host.echo(obj) === obj",
  )
  defer identity.destroy()
  assert_true(identity.to_bool(context))

  // Dotted path and `this` binding
  assert_true(
    context.define_function("host.math.addWithBase", fn(ctx, this_val, args) {
      let base = this_val.get_property(ctx, "base")
      defer base.destroy()
      let mut total = base.to_int32(ctx)
      for arg in args {
        total = total + arg.to_int32(ctx)
      }
      Ok(ctx.new_int32(total))
    }),
  )
  let sum = context.eval(
    "host.math.base = 100; host.math.addWithBase(1, 2, 3, 4)",
  )
  defer sum.destroy()
  inspect(sum.to_int32(context), content="110")

  // Invalid empty/trailing-dot paths fail cleanly
  assert_false(
    context.define_function("", fn(ctx, _this, _args) { Ok(ctx.undefined()) }),
  )
  assert_false(
    context.define_function("host.", fn(ctx, _this, _args) {
      Ok(ctx.undefined())
    }),
  )
}

///|
test "Context::new_function supports JS callbacks and Error propagation" {
  let runtime = @quickjs.Runtime::new()
  defer runtime.destroy()
  let context = runtime.new_context()
  defer context.destroy()

  let double_fn = context.new_function("doubleVal", fn(ctx, _this, args) {
    let n = args[0].to_int32(ctx)
    Ok(ctx.new_int32(n * 2))
  })
  defer double_fn.destroy()

  let fail_fn = context.new_function("failHost", fn(_ctx, _this, _args) {
    Err("host failure")
  })
  defer fail_fn.destroy()

  let global = context.global_object()
  defer global.destroy()
  ignore(global.set_property(context, "doubleVal", double_fn))
  ignore(global.set_property(context, "failHost", fail_fn))

  let mapped = context.eval("[1, 2, 3].map(doubleVal).join(',')")
  defer mapped.destroy()
  inspect(mapped.to_string_lossy(context), content="2,4,6")

  let fn_name = context.eval("doubleVal.name")
  defer fn_name.destroy()
  inspect(fn_name.to_string_lossy(context), content="doubleVal")

  let caught = context.eval(
    "(() => { try { failHost(); return 'no'; } catch (e) { return (e instanceof Error) + ':' + e.message; } })()",
  )
  defer caught.destroy()
  inspect(caught.to_string_lossy(context), content="true:host failure")
}

///|
test "Value-level host callbacks resist Array.prototype pollution, re-entrancy, realloc, and invalid inputs" {
  let runtime = @quickjs.Runtime::new()
  defer runtime.destroy()
  let context = runtime.new_context()
  defer context.destroy()

  // Register >4 functions to exercise callback table realloc growth
  for i = 0; i < 6; i = i + 1 {
    let idx = i
    assert_true(
      context.define_function("fns.f" + idx.to_string(), fn(ctx, _this, _args) {
        Ok(ctx.new_int32(idx))
      }),
    )
  }
  let sum6 = context.eval(
    "fns.f0() + fns.f1() + fns.f2() + fns.f3() + fns.f4() + fns.f5()",
  )
  defer sum6.destroy()
  inspect(sum6.to_int32(context), content="15")

  // Returning this_val directly and 0-arg calls
  assert_true(
    context.define_function("host.selfRef", fn(_ctx, this_val, _args) {
      Ok(this_val)
    }),
  )
  let self_ok = context.eval("host.selfRef() === host")
  defer self_ok.destroy()
  assert_true(self_ok.to_bool(context))

  // Array.prototype[0] read-only pollution in an isolated context must not break or double-free argument marshaling
  let polluted_ctx = runtime.new_context()
  defer polluted_ctx.destroy()
  assert_true(
    polluted_ctx.define_function("host.echoArg", fn(_ctx, _this, args) {
      Ok(args[0])
    }),
  )
  let polluted = polluted_ctx.eval(
    "Object.defineProperty(Array.prototype, 0, { value: 1, writable: false }); const box = { ok: 42 }; host.echoArg(box).ok",
  )
  defer polluted.destroy()
  inspect(polluted.to_int32(polluted_ctx), content="42")

  // Re-entrant registration inside a callback (both Value and JSON host callbacks)
  assert_true(
    context.define_function("host.registerNested", fn(ctx, _this, _args) {
      let ok1 = ctx.define_function("host.nestedValue", fn(c, _t, a) {
        Ok(c.new_int32(a[0].to_int32(c) + 1))
      })
      let ok2 = ctx.define_host_function("host.nestedJson", fn(_name, _args) {
        "\"ok\""
      })
      if !ok1 || !ok2 {
        return Err("nested registration failed")
      }
      Ok(ctx.undefined())
    }),
  )
  let nested = match
    context.eval_checked(
      "host.registerNested(); host.nestedValue(41) + ':' + host.nestedJson()",
    ) {
    Ok(v) => v
    Err(err) => abort(err.message())
  }
  defer nested.destroy()
  inspect(nested.to_string_lossy(context), content="42:ok")

  // Invalid paths, non-object parent, and embedded NUL must fail cleanly and roll back slots
  let bad_parent = context.eval("globalThis.notObj = 42;")
  defer bad_parent.destroy()
  assert_false(
    context.define_function(".leading", fn(ctx, _t, _a) { Ok(ctx.undefined()) }),
  )
  ignore(context.exception_message())
  assert_false(
    context.define_function("host..double", fn(ctx, _t, _a) {
      Ok(ctx.undefined())
    }),
  )
  ignore(context.exception_message())
  assert_false(
    context.define_function("notObj.child", fn(ctx, _t, _a) {
      Ok(ctx.undefined())
    }),
  )
  ignore(context.exception_message())
  assert_false(
    context.define_function("a\u{0000}.b", fn(ctx, _t, _a) {
      Ok(ctx.undefined())
    }),
  )
  ignore(context.exception_message())

  let bad_fn = context.new_function("bad\u{0000}name", fn(ctx, _t, _a) {
    Ok(ctx.undefined())
  })
  defer bad_fn.destroy()
  assert_true(bad_fn.is_exception())
  ignore(context.exception_message())

  // Still usable after failed registrations
  assert_true(
    context.define_function("host.afterErrors", fn(ctx, _t, _a) {
      Ok(ctx.new_int32(7))
    }),
  )
  let after_err = context.eval("host.afterErrors()")
  defer after_err.destroy()
  inspect(after_err.to_int32(context), content="7")

  // Cross-runtime Value return is rejected cleanly
  let other_rt = @quickjs.Runtime::new()
  defer other_rt.destroy()
  let other_ctx = other_rt.new_context()
  defer other_ctx.destroy()
  assert_true(
    context.define_function("host.foreign", fn(_ctx, _t, _a) {
      Ok(other_ctx.new_int32(1))
    }),
  )
  let foreign_call = context.eval(
    "(() => { try { host.foreign(); return 'no'; } catch (e) { return e.message; } })()",
  )
  defer foreign_call.destroy()
  assert_true(foreign_call.to_string_lossy(context).contains("another Runtime"))

  // Empty and embedded-NUL error messages
  assert_true(
    context.define_function("host.emptyErr", fn(_ctx, _t, _a) { Err("") }),
  )
  assert_true(
    context.define_function("host.nulErr", fn(_ctx, _t, _a) {
      Err("x\u{0000}y")
    }),
  )
  let err_lens = context.eval(
    "(() => { let a = -1, b = -1; try { host.emptyErr(); } catch (e) { a = e.message.length; } try { host.nulErr(); } catch (e) { b = e.message.length; } return a + ',' + b; })()",
  )
  defer err_lens.destroy()
  inspect(err_lens.to_string_lossy(context), content="0,3")
}
