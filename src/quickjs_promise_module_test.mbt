///|
test "Promise state and result track settlement" {
  let runtime = @quickjs.Runtime::new()
  defer runtime.destroy()
  let context = runtime.new_context()
  defer context.destroy()

  let fulfilled = context.eval("Promise.resolve(42)")
  defer fulfilled.destroy()
  assert_eq(fulfilled.promise_state(context), @quickjs.promise_state_fulfilled)
  let result = fulfilled.promise_result(context)
  defer result.destroy()
  inspect(result.to_int32(context), content="42")

  let rejected = context.eval("Promise.reject(new Error('nope'))")
  defer rejected.destroy()
  assert_eq(rejected.promise_state(context), @quickjs.promise_state_rejected)
  let reason = rejected.promise_result(context)
  defer reason.destroy()
  assert_true(reason.to_string_lossy(context).contains("nope"))

  let ordinary = context.new_int32(7)
  defer ordinary.destroy()
  inspect(ordinary.promise_state(context), content="-1")
  let no_result = ordinary.promise_result(context)
  defer no_result.destroy()
  inspect(no_result.to_string_lossy(context), content="undefined")
}

///|
test "ArrayBuffer values can be detached" {
  let runtime = @quickjs.Runtime::new()
  defer runtime.destroy()
  let context = runtime.new_context()
  defer context.destroy()

  let buffer = context.eval(
    "globalThis.buffer = new Uint8Array([1, 2, 3]).buffer",
  )
  defer buffer.destroy()
  buffer.detach_array_buffer(context)

  let length = context.eval("globalThis.buffer.byteLength")
  defer length.destroy()
  inspect(length.to_int32(context), content="0")
}

///|
test "fs probe" {
  let runtime = @quickjs.Runtime::new()
  defer runtime.destroy()
  let module_dir = "examples/esm_modules"
  runtime.enable_fs_module_loader(base_dir=module_dir)
  let context = runtime.new_context()
  defer context.destroy()
  let source = "import { answer } from './math.mjs'; globalThis.loaded = answer;"
  let filename = "\{module_dir}/entry.mjs"
  let value = context.eval(source, filename~, flags=@quickjs.eval_type_module)
  defer value.destroy()
  while runtime.is_job_pending() {
    ignore(runtime.execute_pending_job())
  }
  let loaded = context.eval("globalThis.loaded")
  defer loaded.destroy()
  inspect(loaded.to_int32(context), content="42")
  runtime.disable_module_loader()
  let missing = context.eval(
    "import { x } from './missing.mjs'; globalThis.x = x;",
    filename="\{module_dir}/disabled.mjs",
    flags=@quickjs.eval_type_module,
  )
  defer missing.destroy()
  assert_true(missing.is_exception())
}
