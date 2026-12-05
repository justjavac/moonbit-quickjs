///|
test "evaluated source and created strings preserve embedded NUL" {
  let runtime = @quickjs.Runtime::new()
  defer runtime.destroy()
  let context = runtime.new_context()
  defer context.destroy()

  let literal = context.eval("'a\u{0000}b'")
  defer literal.destroy()
  inspect(literal.to_string_lossy(context).length(), content="3")

  let created = context.new_string("a\u{0000}b")
  defer created.destroy()
  inspect(created.to_string_lossy(context).length(), content="3")
  match context.try_to_string(created) {
    Ok(text) => inspect(text.length(), content="3")
    Err(error) => abort(error.message())
  }
}

///|
test "JSON and property names preserve embedded NUL" {
  let runtime = @quickjs.Runtime::new()
  defer runtime.destroy()
  let context = runtime.new_context()
  defer context.destroy()

  let parsed = context.parse_json("{\"a\\u0000b\":\"x\\u0000y\"}")
  defer parsed.destroy()
  let read_back = parsed.get_property(context, "a\u{0000}b")
  defer read_back.destroy()
  inspect(read_back.to_string_lossy(context).length(), content="3")

  let object = context.new_object()
  defer object.destroy()
  let value = context.new_string("payload")
  defer value.destroy()
  match object.try_set_property(context, "a\u{0000}b", value) {
    Ok(_) => ()
    Err(error) => abort(error.message())
  }
  let found = object.get_property(context, "a\u{0000}b")
  defer found.destroy()
  inspect(found.to_string_lossy(context), content="payload")
}
