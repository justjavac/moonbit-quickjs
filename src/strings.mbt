///|
/// Returns the byte length of a `@ffi.to_cstr()` buffer.
///
/// `to_cstr` appends exactly one trailing NUL, so subtracting it recovers the
/// full UTF-8 length, including any embedded NUL bytes in the original string.
fn cstr_len(bytes : Bytes) -> Int32 {
  bytes.length() - 1
}

///|
/// Decodes exact UTF-8 bytes into a string, replacing malformed sequences.
fn decode_utf8(bytes : BytesView) -> String {
  @encoding.decoder(UTF8).decode_lossy(bytes)
}
