///|
fn[T, E] expect_ok(result : Result[T, E]) -> T {
  match result {
    Ok(value) => value
    Err(_) => abort("expected Ok")
  }
}

///|
test "raw contexts only expose selected intrinsics" {
  let runtime = @quickjs.Runtime::new()
  defer runtime.destroy()
  let context = expect_ok(runtime.new_context_with_intrinsics(["base", "eval"]))
  defer context.destroy()

  let missing = context.eval("typeof JSON")
  defer missing.destroy()
  if missing.is_exception() {
    abort(context.exception_message())
  }
  inspect(missing.to_string_lossy(context), content="undefined")

  let arithmetic = context.eval("40 + 2")
  defer arithmetic.destroy()
  inspect(arithmetic.to_int32(context), content="42")

  assert_true(context.add_intrinsic("json"))
  let added = context.eval("typeof JSON")
  defer added.destroy()
  inspect(added.to_string_lossy(context), content="object")

  assert_true(!context.add_intrinsic("not_an_intrinsic"))
}

///|
test "unknown intrinsics are rejected when creating a context" {
  let runtime = @quickjs.Runtime::new()
  defer runtime.destroy()
  match runtime.new_context_with_intrinsics(["not_an_intrinsic"]) {
    Ok(context) => {
      context.destroy()
      abort("expected an unknown intrinsic error")
    }
    Err(error) =>
      inspect(
        error.message(),
        content="unknown QuickJS intrinsic: not_an_intrinsic",
      )
  }
}

///|
test "module loader resolves imports from MoonBit" {
  let runtime = @quickjs.Runtime::new()
  defer runtime.destroy()
  assert_true(
    runtime.set_module_loader(fn(name) {
      if name == "answer" {
        Some("export const answer = 42;")
      } else {
        None
      }
    }),
  )

  let context = runtime.new_context()
  defer context.destroy()
  let source = "import { answer } from 'answer'; globalThis.loaded = answer;"
  let evaluated = match
    context.eval_checked(source, options=@quickjs.EvalOptions::for_module()) {
    Ok(value) => value
    Err(error) => abort(error.message())
  }
  defer evaluated.destroy()
  while runtime.is_job_pending() {
    ignore(runtime.execute_pending_job())
  }

  let loaded = context.eval("globalThis.loaded")
  defer loaded.destroy()
  inspect(loaded.to_int32(context), content="42")
}

///|
test "unknown modules raise a normal QuickJS error" {
  let runtime = @quickjs.Runtime::new()
  defer runtime.destroy()
  assert_true(runtime.set_module_loader(fn(_name) { None }))
  let context = runtime.new_context()
  defer context.destroy()

  let source = "import { value } from 'missing'; globalThis.value = value;"
  match
    context.eval_checked(source, options=@quickjs.EvalOptions::for_module()) {
    Ok(value) => value.destroy()
    Err(error) => assert_true(error.message().contains("module not found"))
  }
}
