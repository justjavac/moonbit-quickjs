///|
/// Forces this package into the native link graph.
///
/// The package contains no MoonBit API: `src/core` calls this once so that the
/// C stubs above are linked even though all `extern` declarations live in
/// `src/core`.
pub fn link() -> Unit {
  ()
}
