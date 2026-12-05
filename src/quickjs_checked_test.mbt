///|
fn[T, E] is_error(result : Result[T, E]) -> Bool {
  match result {
    Ok(_) => false
    Err(_) => true
  }
}

///|
fn[T, E] is_success(result : Result[T, E]) -> Bool {
  !is_error(result)
}

///|
test "eval_checked returns values and typed errors" {
  let runtime = @quickjs.Runtime::new()
  defer runtime.destroy()
  let context = runtime.new_context()
  defer context.destroy()

  match context.eval_checked("40 + 2") {
    Ok(value) => {
      defer value.destroy()
      inspect(value.to_int32(context), content="42")
    }
    Err(error) => abort(error.message())
  }

  match context.eval_checked("throw new Error('boom')") {
    Ok(value) => {
      value.destroy()
      abort("expected an error")
    }
    Err(error) => assert_true(error.message().contains("boom"))
  }
}

///|
test "parse_json_checked reports malformed input" {
  let runtime = @quickjs.Runtime::new()
  defer runtime.destroy()
  let context = runtime.new_context()
  defer context.destroy()

  match context.parse_json_checked("{\"answer\":42}") {
    Ok(value) => {
      defer value.destroy()
      let answer = value.get_property(context, "answer")
      defer answer.destroy()
      inspect(answer.to_int32(context), content="42")
    }
    Err(error) => abort(error.message())
  }

  match context.parse_json_checked("{not json}") {
    Ok(value) => {
      value.destroy()
      abort("expected an error")
    }
    Err(_error) => assert_true(true)
  }
}

///|
test "checked conversions reject Symbol and throwing coercion" {
  let runtime = @quickjs.Runtime::new()
  defer runtime.destroy()
  let context = runtime.new_context()
  defer context.destroy()

  let symbol = context.eval("Symbol('x')")
  defer symbol.destroy()
  assert_true(is_error(symbol.try_to_int32(context)))
  assert_true(is_error(symbol.try_to_float64(context)))
  assert_true(is_success(symbol.try_to_bool(context)))

  let throwing = context.eval("({ valueOf() { throw new Error('nope') } })")
  defer throwing.destroy()
  match throwing.try_to_int32(context) {
    Ok(_) => abort("expected conversion failure")
    Err(error) => assert_true(error.message().contains("nope"))
  }
}

///|
test "checked property writes reject invalid targets" {
  let runtime = @quickjs.Runtime::new()
  defer runtime.destroy()
  let context = runtime.new_context()
  defer context.destroy()

  let target = context.new_int32(1)
  defer target.destroy()
  let value = context.new_int32(2)
  defer value.destroy()

  assert_true(is_error(target.try_set_property(context, "answer", value)))
  assert_true(is_error(target.try_set_index(context, 0, value)))

  let object = context.new_object()
  defer object.destroy()
  assert_true(is_success(object.try_set_property(context, "answer", value)))
  assert_true(is_success(object.try_set_index(context, 0, value)))
}

///|
test "try_to_string preserves ordinary strings" {
  let runtime = @quickjs.Runtime::new()
  defer runtime.destroy()
  let context = runtime.new_context()
  defer context.destroy()

  let value = context.new_string("moonbit")
  defer value.destroy()
  match context.try_to_string(value) {
    Ok(text) => inspect(text, content="moonbit")
    Err(error) => abort(error.message())
  }
}

///|
test "checked conversions accept coercible values" {
  let runtime = @quickjs.Runtime::new()
  defer runtime.destroy()
  let context = runtime.new_context()
  defer context.destroy()

  let number = context.eval("42")
  defer number.destroy()
  match number.try_to_int32(context) {
    Ok(value) => inspect(value, content="42")
    Err(error) => abort(error.message())
  }

  let float_value = context.eval("1.5")
  defer float_value.destroy()
  match float_value.try_to_float64(context) {
    Ok(value) => inspect(value, content="1.5")
    Err(error) => abort(error.message())
  }

  let boolean = context.eval("true")
  defer boolean.destroy()
  match boolean.try_to_bool(context) {
    Ok(value) => assert_true(value)
    Err(error) => abort(error.message())
  }
}

///|
test "conversion errors carry codes and fall back without a pending exception" {
  let runtime = @quickjs.Runtime::new()
  defer runtime.destroy()
  let context = runtime.new_context()
  defer context.destroy()

  let throwing = context.eval(
    "({ toString() { throw new Error('bad string') } })",
  )
  defer throwing.destroy()
  match context.try_to_string(throwing) {
    Ok(_) => abort("expected a string conversion failure")
    Err(error) => {
      assert_true(error.message().contains("bad string"))
      inspect(error.code(), content="-1")
    }
  }

  let exception = context.eval("throw new Error('cleared')")
  defer exception.destroy()
  assert_true(exception.is_exception())
  ignore(context.exception_message())
  match exception.try_to_bool(context) {
    Ok(_) => abort("expected an exception value to fail conversion")
    Err(error) => {
      inspect(error.message(), content="QuickJS operation failed")
      inspect(error.code(), content="-1")
    }
  }
}
