///|
test "runtime settings and pending jobs" {
  let runtime = @quickjs.Runtime::new()
  defer runtime.destroy()
  let context = runtime.new_context()
  defer context.destroy()

  runtime.set_info("moonbit-quickjs tests")
  runtime.set_memory_limit(64000000UL)
  runtime.set_gc_threshold(8000000UL)
  runtime.set_max_stack_size(1000000UL)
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

///|
test "eval and strings preserve embedded NUL bytes" {
  let runtime = @quickjs.Runtime::new()
  defer runtime.destroy()
  let context = runtime.new_context()
  defer context.destroy()

  let js = "const s = 'a\u{0000}b'; s.length === 3 && s.charCodeAt(1) === 0"
  let res = context.eval(js)
  guard_success(context, res, "failed to evaluate source containing NUL")
  defer res.destroy()
  inspect(res.to_bool(context), content="true")

  let s = context.new_string("x\u{0000}y")
  defer s.destroy()
  let global = context.global_object()
  defer global.destroy()
  ignore(global.set_property(context, "nulStr", s))
  let check = context.eval("nulStr.length === 3 && nulStr.charCodeAt(1) === 0")
  guard_success(context, check, "failed to inspect string with NUL")
  defer check.destroy()
  inspect(check.to_bool(context), content="true")
}

///|
test "promise inspection and arraybuffer detach" {
  let runtime = @quickjs.Runtime::new()
  defer runtime.destroy()
  let context = runtime.new_context()
  defer context.destroy()

  let fulfilled = context.eval("Promise.resolve(99)")
  guard_success(context, fulfilled, "failed to create fulfilled promise")
  defer fulfilled.destroy()
  inspect(
    fulfilled.promise_state(context) == @quickjs.promise_state_fulfilled,
    content="true",
  )
  let ok_val = fulfilled.promise_result(context)
  defer ok_val.destroy()
  inspect(ok_val.to_int32(context), content="99")

  let rejected = context.eval("Promise.reject(new RangeError('bad'))")
  guard_success(context, rejected, "failed to create rejected promise")
  defer rejected.destroy()
  inspect(
    rejected.promise_state(context) == @quickjs.promise_state_rejected,
    content="true",
  )
  let err_val = rejected.promise_result(context)
  defer err_val.destroy()
  inspect(err_val.to_string_lossy(context), content="RangeError: bad")

  let buf = context.eval("globalThis._ab = new ArrayBuffer(16); globalThis._ab")
  guard_success(context, buf, "failed to create ArrayBuffer")
  defer buf.destroy()
  buf.detach_array_buffer(context)
  let detached = context.eval("globalThis._ab.detached")
  guard_success(context, detached, "failed to read ArrayBuffer.detached")
  defer detached.destroy()
  inspect(detached.to_bool(context), content="true")
}

///|
test "filesystem ESM loader supports static, JSON, and dynamic imports" {
  let runtime = @quickjs.Runtime::new()
  defer runtime.destroy()
  runtime.enable_fs_module_loader(base_dir="examples/esm_modules")

  let context = runtime.new_context()
  defer context.destroy()

  let code =
    #|import { add, answer } from "./math.mjs";
    #|import config from "./config.json" with { type: "json" };
    #|const dyn = await import("./math.mjs");
    #|globalThis.esmResult = `${config.engine}:${answer}:${dyn.add(3, 4)}:${import.meta.main}`;
  let promise = context.eval(
    code,
    filename="examples/esm_modules/test_entry.mjs",
    flags=@quickjs.eval_type_module,
  )
  guard_success(context, promise, "failed to evaluate ES module")
  defer promise.destroy()

  while runtime.is_job_pending() {
    ignore(runtime.execute_pending_job())
  }
  inspect(
    promise.promise_state(context) == @quickjs.promise_state_fulfilled,
    content="true",
  )

  let out = context.eval("globalThis.esmResult")
  guard_success(context, out, "failed to read esmResult")
  defer out.destroy()
  inspect(out.to_string_lossy(context), content="QuickJS:42:7:true")

  runtime.disable_module_loader()
  let failed = context.eval(
    "import { x } from './unloaded.mjs';",
    filename="examples/esm_modules/test_disabled.mjs",
    flags=@quickjs.eval_type_module,
  )
  defer failed.destroy()
  assert_true(failed.is_exception())
}
