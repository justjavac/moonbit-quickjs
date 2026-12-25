///|
/// Destroys the value and releases its native QuickJS handle.
///
/// Call this once the value is no longer needed. A convenient pattern is to
/// create the value and immediately register `defer value.destroy()` in the
/// surrounding scope.
pub fn Value::destroy(self : Value) -> Unit {
  quickjs_value_destroy(self)
}

///|
/// Creates another handle that refers to the same underlying JavaScript value.
///
/// This is useful when the same value needs to outlive another owner or be
/// stored in multiple places. The duplicated handle must be destroyed
/// independently from the original handle.
///
/// # Example
/// ```mbt check
/// test {
///   let runtime = @core.Runtime::new()
///   defer runtime.destroy()
///   let context = runtime.new_context()
///   defer context.destroy()
///
///   let original = context.new_string("moonbit")
///   defer original.destroy()
///   let copy = original.dup()
///   defer copy.destroy()
///   inspect(copy.to_string_lossy(context), content="moonbit")
/// }
/// ```
pub fn Value::dup(self : Value) -> Value {
  quickjs_value_dup(self)
}

///|
/// Reports whether this value is the QuickJS exception sentinel.
///
/// Values returned from failed `Context::eval()` or `Context::parse_json()`
/// calls can be checked with this method before performing conversions.
pub fn Value::is_exception(self : Value) -> Bool {
  quickjs_value_is_exception(self)
}

///|
/// Reports whether this value is JavaScript `null`.
///
/// This only matches the actual `null` value; missing properties and omitted
/// results often surface as `undefined` instead.
pub fn Value::is_null(self : Value) -> Bool {
  quickjs_value_is_null(self)
}

///|
/// Reports whether this value is JavaScript `undefined`.
///
/// This is useful when distinguishing omitted JavaScript results from explicit
/// `null` payloads returned by application code.
pub fn Value::is_undefined(self : Value) -> Bool {
  quickjs_value_is_undefined(self)
}

///|
/// Reports whether this value is a JavaScript boolean.
///
/// Use this before coercion when host code wants to preserve whether the
/// original JavaScript value was truly `true` or `false`.
pub fn Value::is_bool(self : Value) -> Bool {
  quickjs_value_is_bool(self)
}

///|
/// Reports whether this value is a JavaScript number.
///
/// QuickJS numeric values include both integer and floating-point
/// representations, so this is the broad predicate to test before numeric
/// conversion.
pub fn Value::is_number(self : Value) -> Bool {
  quickjs_value_is_number(self)
}

///|
/// Reports whether this value is a JavaScript string.
///
/// This checks the underlying JavaScript type directly instead of relying on
/// host-side string coercion.
pub fn Value::is_string(self : Value) -> Bool {
  quickjs_value_is_string(self)
}

///|
/// Reports whether this value is a JavaScript object.
///
/// Arrays also count as objects under QuickJS semantics.
pub fn Value::is_object(self : Value) -> Bool {
  quickjs_value_is_object(self)
}

///|
/// Reads a named property from an object-like JavaScript value.
///
/// The returned property is a new handle owned by the caller. If the property
/// access throws, for example because of a getter or proxy trap, the result is
/// the QuickJS exception sentinel. Missing properties usually produce
/// `undefined` rather than the sentinel.
///
/// # Example
/// ```mbt check
/// test {
///   let runtime = @core.Runtime::new()
///   defer runtime.destroy()
///   let context = runtime.new_context()
///   defer context.destroy()
///
///   let parsed = context.parse_json("{\"answer\":42}")
///   defer parsed.destroy()
///   let answer = parsed.get_property(context, "answer")
///   defer answer.destroy()
///   inspect(answer.to_int32(context), content="42")
/// }
/// ```
pub fn Value::get_property(
  self : Value,
  context : Context,
  name : String,
) -> Value {
  let name_bytes = @ffi.to_cstr(name)
  quickjs_value_get_property_str(
    context,
    self,
    name_bytes,
    cstr_len(name_bytes),
  )
}

///|
/// Writes a named property onto an object-like JavaScript value.
///
/// The return value is the raw QuickJS status code, where a negative value
/// indicates failure. This is the usual host-side way to populate objects
/// returned by `Context::new_object()`. The property handle remains owned by
/// the caller, so you should still destroy it after the write.
///
/// # Example
/// ```mbt check
/// test {
///   let runtime = @core.Runtime::new()
///   defer runtime.destroy()
///   let context = runtime.new_context()
///   defer context.destroy()
///
///   let object = context.new_object()
///   defer object.destroy()
///   let answer = context.new_int32(42)
///   defer answer.destroy()
///
///   ignore(object.set_property(context, "answer", answer))
///
///   let read_back = object.get_property(context, "answer")
///   defer read_back.destroy()
///   inspect(read_back.to_int32(context), content="42")
/// }
/// ```
pub fn Value::set_property(
  self : Value,
  context : Context,
  name : String,
  property : Value,
) -> Int32 {
  let name_bytes = @ffi.to_cstr(name)
  quickjs_value_set_property_str(
    context,
    self,
    name_bytes,
    cstr_len(name_bytes),
    property,
  )
}

///|
/// Reads an indexed property from an array-like JavaScript value.
///
/// The returned property is a new handle owned by the caller. This is useful
/// for traversing arrays, tuples, and array-like objects exposed from
/// JavaScript. Out-of-range indices produce `undefined`.
///
/// # Example
/// ```mbt check
/// test {
///   let runtime = @core.Runtime::new()
///   defer runtime.destroy()
///   let context = runtime.new_context()
///   defer context.destroy()
///
///   let parsed = context.parse_json("[10, 20, 30]")
///   defer parsed.destroy()
///   let third = parsed.get_index(context, 2)
///   defer third.destroy()
///   inspect(third.to_int32(context), content="30")
/// }
/// ```
pub fn Value::get_index(
  self : Value,
  context : Context,
  index : UInt32,
) -> Value {
  quickjs_value_get_property_uint32(context, self, index)
}

///|
/// Writes an indexed property onto an array-like JavaScript value.
///
/// The return value is the raw QuickJS status code, where a negative value
/// indicates failure. This pairs naturally with `Context::new_array()` when
/// building JavaScript arrays from MoonBit. As with `Value::set_property()`,
/// the passed `property` handle remains owned by the caller.
///
/// # Example
/// ```mbt check
/// test {
///   let runtime = @core.Runtime::new()
///   defer runtime.destroy()
///   let context = runtime.new_context()
///   defer context.destroy()
///
///   let array = context.new_array()
///   defer array.destroy()
///   let first = context.new_string("moon")
///   defer first.destroy()
///
///   ignore(array.set_index(context, 0, first))
///
///   let read_back = array.get_index(context, 0)
///   defer read_back.destroy()
///   inspect(read_back.to_string_lossy(context), content="moon")
/// }
/// ```
pub fn Value::set_index(
  self : Value,
  context : Context,
  index : UInt32,
  property : Value,
) -> Int32 {
  quickjs_value_set_property_uint32(context, self, index, property)
}

///|
/// Converts this value to a 32-bit integer, reporting coercion failures.
///
/// Failures such as `Symbol`, `BigInt`, or a throwing `valueOf()` return
/// `Err(QuickJsError)` instead of silently producing `0`.
///
/// # Example
/// ```mbt check
/// test {
///   let runtime = @core.Runtime::new()
///   defer runtime.destroy()
///   let context = runtime.new_context()
///   defer context.destroy()
///
///   let number = context.new_string("42")
///   defer number.destroy()
///   match number.try_to_int32(context) {
///     Ok(value) => inspect(value, content="42")
///     Err(error) => fail(error.message())
///   }
///
///   let symbol = context.eval("Symbol('x')")
///   defer symbol.destroy()
///   match symbol.try_to_int32(context) {
///     Ok(_) => fail("expected a conversion failure")
///     Err(error) => assert_true(error.message().length() > 0)
///   }
/// }
/// ```
pub fn Value::try_to_int32(
  self : Value,
  context : Context,
) -> Result[Int32, QuickJsError] {
  let out = Ref(0)
  let status = quickjs_value_try_to_int32(context, self, out)
  if status < 0 {
    Err(error_from_context(context))
  } else {
    Ok(out.val)
  }
}

///|
/// Converts this value to a float, reporting coercion failures.
///
/// Uses normal JavaScript numeric coercion; see `Value::try_to_int32()` for
/// an example of the success and failure pattern.
pub fn Value::try_to_float64(
  self : Value,
  context : Context,
) -> Result[Double, QuickJsError] {
  let out = Ref(0.0)
  let status = quickjs_value_try_to_float64(context, self, out)
  if status < 0 {
    Err(error_from_context(context))
  } else {
    Ok(out.val)
  }
}

///|
/// Converts this value to a boolean, reporting coercion failures.
///
/// Truthiness follows JavaScript semantics; see `Value::try_to_int32()` for
/// an example of the success and failure pattern.
pub fn Value::try_to_bool(
  self : Value,
  context : Context,
) -> Result[Bool, QuickJsError] {
  let out = Ref(0)
  let status = quickjs_value_try_to_bool(context, self, out)
  if status < 0 {
    Err(error_from_context(context))
  } else {
    Ok(out.val != 0)
  }
}

///|
/// Sets a named property, reporting failures instead of returning a raw code.
///
/// This checks the QuickJS status code and converts the pending exception into
/// a `QuickJsError` when the write fails, for example on a primitive target.
///
/// # Example
/// ```mbt check
/// test {
///   let runtime = @core.Runtime::new()
///   defer runtime.destroy()
///   let context = runtime.new_context()
///   defer context.destroy()
///
///   let object = context.new_object()
///   defer object.destroy()
///   let answer = context.new_int32(42)
///   defer answer.destroy()
///
///   match object.try_set_property(context, "answer", answer) {
///     Ok(_) => ()
///     Err(error) => fail(error.message())
///   }
///   let read_back = object.get_property(context, "answer")
///   defer read_back.destroy()
///   inspect(read_back.to_int32(context), content="42")
/// }
/// ```
pub fn Value::try_set_property(
  self : Value,
  context : Context,
  name : String,
  property : Value,
) -> Result[Unit, QuickJsError] {
  let status = self.set_property(context, name, property)
  if status < 0 {
    Err(error_from_context(context))
  } else {
    Ok(())
  }
}

///|
/// Sets an indexed property, reporting failures instead of returning a raw code.
///
/// The error handling follows `Value::try_set_property()`; use this variant
/// when populating arrays from MoonBit.
pub fn Value::try_set_index(
  self : Value,
  context : Context,
  index : UInt32,
  property : Value,
) -> Result[Unit, QuickJsError] {
  let status = self.set_index(context, index, property)
  if status < 0 {
    Err(error_from_context(context))
  } else {
    Ok(())
  }
}

///|
/// Converts this value to a 32-bit integer with the given context.
///
/// This delegates to `Context::to_int32()` and therefore follows the same
/// QuickJS coercion rules used during script execution.
pub fn Value::to_int32(self : Value, context : Context) -> Int32 {
  quickjs_value_to_int32(context, self)
}

///|
/// Converts this value to a floating-point number with the given context.
///
/// This is convenient when chaining property access and numeric conversion from
/// the value handle itself.
pub fn Value::to_float64(self : Value, context : Context) -> Double {
  quickjs_value_to_float64(context, self)
}

///|
/// Converts this value to a boolean with the given context.
///
/// The result follows normal JavaScript truthiness semantics through the owning
/// context.
pub fn Value::to_bool(self : Value, context : Context) -> Bool {
  quickjs_value_to_bool(context, self)
}

///|
/// Converts this value to a string with the given context.
///
/// Use this for host-facing logging and assertions when you want JavaScript
/// string coercion applied automatically. The conversion uses the exact
/// QuickJS string length, so embedded NUL bytes are preserved.
pub fn Value::to_string_lossy(self : Value, context : Context) -> String {
  let length = Ref(0)
  let bytes = quickjs_value_to_bytes_exact(context, self, length)
  decode_utf8(bytes[0:length.val])
}

///|
/// Returns the state of this Promise value, or `-1` when it is not a Promise.
/// See `Context::promise_state()` for a complete example.
pub fn Value::promise_state(self : Value, context : Context) -> Int32 {
  context.promise_state(self)
}

///|
/// Returns the fulfilled value or rejection reason of a settled Promise.
/// The caller owns the returned handle and should destroy it after use.
/// See `Context::promise_state()` for an example.
pub fn Value::promise_result(self : Value, context : Context) -> Value {
  context.promise_result(self)
}

///|
/// Detaches this `ArrayBuffer` value in place.
/// See `Context::detach_array_buffer()` for an example.
pub fn Value::detach_array_buffer(self : Value, context : Context) -> Unit {
  context.detach_array_buffer(self)
}

///|
/// Reports whether this value is a JavaScript function.
pub fn Value::is_function(self : Value, context : Context) -> Bool {
  quickjs_value_is_function(context, self)
}

///|
/// Reports whether this value is a JavaScript Array.
pub fn Value::is_array(self : Value, context : Context) -> Bool {
  quickjs_value_is_array(context, self)
}

///|
/// Reports whether this value is a JavaScript Error instance.
pub fn Value::is_error(self : Value, context : Context) -> Bool {
  quickjs_value_is_error(context, self)
}

///|
/// Invokes this JavaScript function with `this_val` and `args`.
///
/// The caller owns the returned `Value` handle (which may be an exception
/// sentinel) and must destroy it when finished.
pub fn Value::call(
  self : Value,
  context : Context,
  this_val : Value,
  args : Array[Value],
) -> Value {
  let fixed = FixedArray::from_array(args)
  quickjs_value_call(context, self, this_val, args.length(), fixed)
}

///|
/// Invokes this JavaScript function with `this_val` and `args`, returning
/// `Err(QuickJsError)` when the call throws.
pub fn Value::try_call(
  self : Value,
  context : Context,
  this_val : Value,
  args : Array[Value],
) -> Result[Value, QuickJsError] {
  let value = self.call(context, this_val, args)
  if value.is_exception() {
    value.destroy()
    Err(error_from_context(context))
  } else {
    Ok(value)
  }
}
