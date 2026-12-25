///|
/// Creates a new QuickJS context from the given runtime.
#borrow(runtime)
extern "C" fn quickjs_context_new(runtime : Runtime) -> Context = "moonbit_quickjs_context_new"

///|
/// Creates a context without any JavaScript intrinsics installed.
#borrow(runtime)
extern "C" fn quickjs_context_new_raw(runtime : Runtime) -> Context = "moonbit_quickjs_context_new_raw"

///|
/// Adds one named JavaScript intrinsic to a raw context.
#borrow(context, name)
extern "C" fn quickjs_context_add_intrinsic(
  context : Context,
  name : Bytes,
  name_len : Int32,
) -> Int32 = "moonbit_quickjs_context_add_intrinsic"

///|
/// Releases the native context handle immediately.
#borrow(context)
extern "C" fn quickjs_context_destroy(context : Context) -> Unit = "moonbit_quickjs_context_destroy"

///|
/// Evaluates JavaScript source in the given context.
#borrow(context, code, filename)
extern "C" fn quickjs_context_eval(
  context : Context,
  code : Bytes,
  code_len : Int32,
  filename : Bytes,
  flags : Int32,
) -> Value = "moonbit_quickjs_context_eval"

///|
/// Defines a JavaScript global function backed by a MoonBit host callback.
#borrow(context, name, dispatch, callback)
extern "C" fn quickjs_context_define_host_function(
  context : Context,
  name : Bytes,
  name_len : Int32,
  dispatch : FuncRef[((Bytes, Bytes) -> Bytes, Bytes, Bytes) -> Bytes],
  callback : (Bytes, Bytes) -> Bytes,
) -> Int32 = "moonbit_quickjs_context_define_host_function"

///|
/// Returns the current global object for the context.
#borrow(context)
extern "C" fn quickjs_context_get_global_object(context : Context) -> Value = "moonbit_quickjs_context_get_global_object"

///|
/// Reports whether the context currently has a pending exception.
#borrow(context)
extern "C" fn quickjs_context_has_exception(context : Context) -> Bool = "moonbit_quickjs_context_has_exception"

///|
/// Retrieves and clears the current pending exception.
#borrow(context)
extern "C" fn quickjs_context_get_exception(context : Context) -> Value = "moonbit_quickjs_context_get_exception"

///|
/// Converts the current pending exception into a message string.
#borrow(context)
extern "C" fn quickjs_context_exception_message(context : Context) -> Bytes = "moonbit_quickjs_context_exception_message"

///|
/// Creates a new plain JavaScript object.
#borrow(context)
extern "C" fn quickjs_context_new_object(context : Context) -> Value = "moonbit_quickjs_context_new_object"

///|
/// Creates a new JavaScript array.
#borrow(context)
extern "C" fn quickjs_context_new_array(context : Context) -> Value = "moonbit_quickjs_context_new_array"

///|
/// Creates a JavaScript string from UTF-8 input.
#borrow(context, text)
extern "C" fn quickjs_context_new_string(
  context : Context,
  text : Bytes,
  text_len : Int32,
) -> Value = "moonbit_quickjs_context_new_string"

///|
/// Creates a JavaScript 32-bit integer value.
#borrow(context)
extern "C" fn quickjs_context_new_int32(
  context : Context,
  value : Int32,
) -> Value = "moonbit_quickjs_context_new_int32"

///|
/// Creates a JavaScript floating-point value.
#borrow(context)
extern "C" fn quickjs_context_new_float64(
  context : Context,
  value : Double,
) -> Value = "moonbit_quickjs_context_new_float64"

///|
/// Creates a JavaScript boolean value.
#borrow(context)
extern "C" fn quickjs_context_new_bool(
  context : Context,
  value : Bool,
) -> Value = "moonbit_quickjs_context_new_bool"

///|
/// Returns a wrapped JavaScript `null` value.
#borrow(context)
extern "C" fn quickjs_context_new_null(context : Context) -> Value = "moonbit_quickjs_context_new_null"

///|
/// Returns a wrapped JavaScript `undefined` value.
#borrow(context)
extern "C" fn quickjs_context_new_undefined(context : Context) -> Value = "moonbit_quickjs_context_new_undefined"

///|
/// Parses JSON text into a JavaScript value.
#borrow(context, text, filename)
extern "C" fn quickjs_context_parse_json(
  context : Context,
  text : Bytes,
  text_len : Int32,
  filename : Bytes,
) -> Value = "moonbit_quickjs_context_parse_json"

///|
/// Serializes a JavaScript value with `JSON.stringify`.
#borrow(context, value)
extern "C" fn quickjs_context_json_stringify(
  context : Context,
  value : Value,
) -> Value = "moonbit_quickjs_context_json_stringify"

///|
/// Converts a JavaScript value into a 32-bit integer, reporting failures.
#borrow(context, value, out)
extern "C" fn quickjs_value_try_to_int32(
  context : Context,
  value : Value,
  out : Ref[Int32],
) -> Int32 = "moonbit_quickjs_value_try_to_int32"

///|
/// Converts a JavaScript value into a float, reporting failures.
#borrow(context, value, out)
extern "C" fn quickjs_value_try_to_float64(
  context : Context,
  value : Value,
  out : Ref[Double],
) -> Int32 = "moonbit_quickjs_value_try_to_float64"

///|
/// Converts a JavaScript value into a boolean, reporting failures.
#borrow(context, value, out)
extern "C" fn quickjs_value_try_to_bool(
  context : Context,
  value : Value,
  out : Ref[Int32],
) -> Int32 = "moonbit_quickjs_value_try_to_bool"

///|
/// Converts a JavaScript value into a 32-bit integer.
#borrow(context, value)
extern "C" fn quickjs_value_to_int32(context : Context, value : Value) -> Int32 = "moonbit_quickjs_value_to_int32"

///|
/// Converts a JavaScript value into a floating-point number.
#borrow(context, value)
extern "C" fn quickjs_value_to_float64(
  context : Context,
  value : Value,
) -> Double = "moonbit_quickjs_value_to_float64"

///|
/// Converts a JavaScript value into a boolean.
#borrow(context, value)
extern "C" fn quickjs_value_to_bool(context : Context, value : Value) -> Bool = "moonbit_quickjs_value_to_bool"

///|
/// Converts a JavaScript value into exact UTF-8 bytes, including NULs.
#borrow(context, value, out_len)
extern "C" fn quickjs_value_to_bytes_exact(
  context : Context,
  value : Value,
  out_len : Ref[Int32],
) -> Bytes = "moonbit_quickjs_value_to_bytes_exact"

///|
/// Returns the state of a Promise, or -1 when the value is not a Promise.
#borrow(context, value)
extern "C" fn quickjs_value_promise_state(
  context : Context,
  value : Value,
) -> Int32 = "moonbit_quickjs_value_promise_state"

///|
/// Returns the fulfilled value or rejection reason of a settled Promise.
#borrow(context, value)
extern "C" fn quickjs_value_promise_result(
  context : Context,
  value : Value,
) -> Value = "moonbit_quickjs_value_promise_result"

///|
/// Detaches an ArrayBuffer in place.
#borrow(context, value)
extern "C" fn quickjs_value_detach_array_buffer(
  context : Context,
  value : Value,
) -> Int32 = "moonbit_quickjs_value_detach_array_buffer"

///|
/// Compiles JavaScript source (script or standalone ES module) directly to bytecode.
#borrow(context, code, filename, out_len)
extern "C" fn quickjs_context_compile_bytecode(
  context : Context,
  code : Bytes,
  code_len : Int32,
  filename : Bytes,
  is_module : Int32,
  out_len : Ref[Int32],
) -> Bytes = "moonbit_quickjs_context_compile_bytecode"

///|
/// Serializes a compiled function or module value into QuickJS bytecode.
#borrow(context, value, out_len)
extern "C" fn quickjs_context_write_object_bytecode(
  context : Context,
  value : Value,
  out_len : Ref[Int32],
) -> Bytes = "moonbit_quickjs_context_write_object_bytecode"

///|
/// Deserializes QuickJS bytecode into a function or module value.
#borrow(context, bytecode)
extern "C" fn quickjs_context_read_object_bytecode(
  context : Context,
  bytecode : Bytes,
  bytecode_len : Int32,
  rom_data : Int32,
) -> Value = "moonbit_quickjs_context_read_object_bytecode"

///|
/// Instantiates and evaluates a compiled bytecode function or ES module.
#borrow(context, func_obj)
extern "C" fn quickjs_context_eval_function(
  context : Context,
  func_obj : Value,
) -> Value = "moonbit_quickjs_context_eval_function"

///|
/// Returns the module namespace object for an ES module handle.
#borrow(context, module_value)
extern "C" fn quickjs_context_module_namespace(
  context : Context,
  module_value : Value,
) -> Value = "moonbit_quickjs_context_module_namespace"
