///|
test "binary buffers round-trip ArrayBuffer, Uint8Array, subviews, empty and detached" {
  let runtime = @quickjs.Runtime::new()
  defer runtime.destroy()
  let context = runtime.new_context()
  defer context.destroy()

  let payload = b"\x00\x01\x02hello\xFE\xFF"

  let ab = context.new_array_buffer(payload)
  defer ab.destroy()
  assert_true(ab.is_array_buffer(context))
  assert_false(ab.is_typed_array(context))
  match ab.to_bytes(context) {
    Ok(bytes) => assert_eq(bytes, payload)
    Err(err) => abort(err.message())
  }

  let u8 = context.new_uint8_array(payload)
  defer u8.destroy()
  assert_true(u8.is_typed_array(context))
  assert_false(u8.is_array_buffer(context))
  match u8.to_bytes(context) {
    Ok(bytes) => assert_eq(bytes, payload)
    Err(err) => abort(err.message())
  }

  // Empty buffers must succeed with length 0
  let empty_ab = context.new_array_buffer(b"")
  defer empty_ab.destroy()
  assert_true(empty_ab.is_array_buffer(context))
  match empty_ab.to_bytes(context) {
    Ok(bytes) => assert_eq(bytes.length(), 0)
    Err(err) => abort(err.message())
  }

  let empty_u8 = context.new_uint8_array(b"")
  defer empty_u8.destroy()
  assert_true(empty_u8.is_typed_array(context))
  match empty_u8.to_bytes(context) {
    Ok(bytes) => assert_eq(bytes.length(), 0)
    Err(err) => abort(err.message())
  }

  // Subarray view must respect byteOffset and byteLength
  let sub = context.eval("new Uint8Array([10, 20, 30, 40, 50]).subarray(1, 4)")
  defer sub.destroy()
  match sub.to_bytes(context) {
    Ok(bytes) => assert_eq(bytes, b"\x14\x1E\x28")
    Err(err) => abort(err.message())
  }

  // Detached ArrayBuffer must report false for is_array_buffer and Err for to_bytes
  ab.detach_array_buffer(context)
  assert_false(ab.is_array_buffer(context))
  match ab.to_bytes(context) {
    Ok(_) => abort("expected detached ArrayBuffer to fail")
    Err(err) => assert_true(err.message().length() > 0)
  }

  // Non-buffer value must report Err
  let num = context.new_int32(123)
  defer num.destroy()
  assert_false(num.is_array_buffer(context))
  assert_false(num.is_typed_array(context))
  match num.to_bytes(context) {
    Ok(_) => abort("expected number.to_bytes to fail")
    Err(err) => assert_true(err.message().length() > 0)
  }
}

///|
test "binary buffers handle multi-byte TypedArray subviews, detached views, DataView, and copy isolation" {
  let runtime = @quickjs.Runtime::new()
  defer runtime.destroy()
  let context = runtime.new_context()
  defer context.destroy()

  // Multi-byte TypedArray subview with non-zero byteOffset copies byte range, not element count
  let i16_sub = context.eval(
    "const raw = new Uint8Array([0, 1, 2, 3, 4, 5, 6, 7]); new Uint16Array(raw.buffer, 2, 2)",
  )
  defer i16_sub.destroy()
  assert_true(i16_sub.is_typed_array(context))
  match i16_sub.to_bytes(context) {
    Ok(bytes) => assert_eq(bytes, b"\x02\x03\x04\x05")
    Err(err) => abort(err.message())
  }

  // Detached TypedArray reports false for is_typed_array and preserves detached error message
  let detached_u8 = context.eval(
    "globalThis.__detU8 = new Uint8Array([1, 2, 3]); globalThis.__detU8",
  )
  defer detached_u8.destroy()
  let backing = detached_u8.get_property(context, "buffer")
  defer backing.destroy()
  backing.detach_array_buffer(context)
  assert_false(detached_u8.is_typed_array(context))
  match detached_u8.to_bytes(context) {
    Ok(_) => abort("expected detached TypedArray to fail")
    Err(err) => assert_true(err.message().contains("detached"))
  }

  // DataView is rejected by is_array_buffer, is_typed_array, and to_bytes
  let dv = context.eval("new DataView(new ArrayBuffer(4))")
  defer dv.destroy()
  assert_false(dv.is_array_buffer(context))
  assert_false(dv.is_typed_array(context))
  match dv.to_bytes(context) {
    Ok(_) => abort("expected DataView.to_bytes to fail")
    Err(err) => assert_true(err.message().length() > 0)
  }

  // Copy isolation: mutating JS Uint8Array after to_bytes does not mutate returned MoonBit Bytes
  let u8 = context.new_uint8_array(b"\x01\x02\x03")
  defer u8.destroy()
  let copied = match u8.to_bytes(context) {
    Ok(bytes) => bytes
    Err(err) => abort(err.message())
  }
  let global = context.global_object()
  defer global.destroy()
  ignore(global.set_property(context, "__mutU8", u8))
  let mutated = context.eval("__mutU8[0] = 99")
  defer mutated.destroy()
  assert_eq(copied, b"\x01\x02\x03")
}

///|
test "binary buffer predicates and to_bytes preserve pre-existing pending exceptions" {
  let runtime = @quickjs.Runtime::new()
  defer runtime.destroy()
  let context = runtime.new_context()
  defer context.destroy()

  let ab = context.new_array_buffer(b"ok")
  defer ab.destroy()
  let u8 = context.new_uint8_array(b"ok")
  defer u8.destroy()
  let obj = context.new_object()
  defer obj.destroy()

  let boom = context.eval("throw new Error('pre-existing')")
  defer boom.destroy()
  assert_true(boom.is_exception())

  assert_false(obj.is_array_buffer(context))
  assert_false(obj.is_typed_array(context))
  assert_true(ab.is_array_buffer(context))
  assert_true(u8.is_typed_array(context))
  match ab.to_bytes(context) {
    Ok(bytes) => assert_eq(bytes, b"ok")
    Err(err) => abort(err.message())
  }
  match u8.to_bytes(context) {
    Ok(bytes) => assert_eq(bytes, b"ok")
    Err(err) => abort(err.message())
  }

  // The pre-existing exception must still be intact
  assert_true(context.exception_message().contains("pre-existing"))
}
