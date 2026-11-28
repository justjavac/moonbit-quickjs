///|
/// Features skipped either because QuickJS 2026-06-04 does not implement them
/// (matching upstream `test262.conf` plus post-2026-06-04 TC39 proposals) or
/// because they depend on native host hooks (`$262.createRealm`, `$262.gc`,
/// `$262.agent`, `IsHTMLDDA`, or OS Atomics disabled on Windows).
let skipped_features : Array[String] = [
  // Not enabled in upstream QuickJS 2026-06-04 test262.conf
  "arbitrary-module-namespace-names", "Array.fromAsync", "Atomics.waitAsync", "await-dictionary",
  "canonical-tz", "decorators", "explicit-resource-management", "immutable-arraybuffer",
  "import-bytes", "import-defer", "import-text", "Intl-enumeration", "intl-normative-optional",
  "Intl.DateTimeFormat-datetimestyle", "Intl.DateTimeFormat-dayPeriod", "Intl.DateTimeFormat-extend-timezonename",
  "Intl.DateTimeFormat-formatRange", "Intl.DateTimeFormat-fractionalSecondDigits",
  "Intl.DisplayNames", "Intl.DisplayNames-v2", "Intl.DurationFormat", "Intl.Era-monthcode",
  "Intl.ListFormat", "Intl.Locale", "Intl.Locale-info", "Intl.NumberFormat-unified",
  "Intl.NumberFormat-v3", "Intl.RelativeTimeFormat", "Intl.Segmenter", "joint-iteration",
  "legacy-regexp", "nonextensible-applies-to-private", "ShadowRealm", "source-phase-imports",
  "source-phase-imports-module-source", "tail-call-optimization", "Temporal",
  // Added to tc39/test262 after bellard/quickjs 2026-06-04
   "Iterator.prototype.join", "iterator-chunking", "error-stack-accessor",
  // Require C-level $262 host hooks or OS threads / Atomics (disabled on Windows)
   "Atomics", "Atomics.pause", "SharedArrayBuffer", "cross-realm", "IsHTMLDDA", "host-gc-required",
]

///|
/// Paths explicitly excluded in upstream `bellard/quickjs` `test262.conf`
/// `[exclude]` (incompatible `caller` checks and non-standard SpiderMonkey
/// staging tests).
let upstream_excluded_suffixes : Array[String] = [
  "built-ins/Function/prototype/restricted-property-caller.js", "built-ins/Function/prototype/restricted-property-arguments.js",
  "built-ins/ThrowTypeError/unique-per-realm-function-proto.js", "staging/sm/Array/frozen-dense-array.js",
  "staging/sm/Iterator/from/wrap-next-not-object-throws.js", "staging/sm/extensions/censor-strict-caller.js",
  "staging/sm/JSON/parse-with-source.js", "staging/sm/Function/builtin-no-construct.js",
  "staging/sm/Function/function-caller-restrictions.js", "staging/sm/Function/function-toString-builtin-name.js",
  "staging/sm/extensions/arguments-property-access-in-function.js", "staging/sm/extensions/function-caller-skips-eval-frames.js",
  "staging/sm/extensions/function-properties.js", "staging/sm/regress/regress-577648-1.js",
  "staging/sm/regress/regress-577648-2.js", "staging/sm/regress/regress-584355.js",
  "staging/sm/regress/regress-586482-1.js", "staging/sm/regress/regress-586482-2.js",
  "staging/sm/regress/regress-586482-3.js", "staging/sm/regress/regress-586482-4.js",
  "staging/sm/regress/regress-699682.js", "staging/sm/RegExp/toString.js", "staging/sm/RegExp/source.js",
  "staging/sm/RegExp/escape.js", "staging/sm/statements/regress-642975.js", "staging/sm/syntax/syntax-parsed-arrow-then-directive.js",
  "staging/sm/Function/function-toString-builtin.js", "staging/sm/Date/dst-offset-caching-1-of-8.js",
  "staging/sm/Date/dst-offset-caching-2-of-8.js", "staging/sm/Date/dst-offset-caching-3-of-8.js",
  "staging/sm/Date/dst-offset-caching-4-of-8.js", "staging/sm/Date/dst-offset-caching-5-of-8.js",
  "staging/sm/Date/dst-offset-caching-6-of-8.js", "staging/sm/Date/dst-offset-caching-7-of-8.js",
  "staging/sm/Date/dst-offset-caching-8-of-8.js",
]

///|
/// Returns a skip reason if the test case cannot or should not be executed
/// by this MoonBit QuickJS runner, or `None` if it should run.
pub fn skip_reason(
  path : String,
  source : String,
  meta : TestMetadata,
) -> String? {
  let normalized = path.replace_all(old="\\", new="/")
  if normalized.contains("_FIXTURE") {
    return Some("fixture")
  }
  if normalized.contains("/intl402/") || normalized.has_prefix("intl402/") {
    return Some("intl402")
  }
  for suffix in upstream_excluded_suffixes {
    if normalized.has_suffix(suffix) {
      return Some("upstream-exclude")
    }
  }
  if meta.has_flag("non-deterministic") {
    return Some("flag:non-deterministic")
  }
  for feature in meta.features {
    if skipped_features.contains(feature) {
      return Some("feature:\{feature}")
    }
    if feature.has_prefix("Intl.") ||
      feature.has_prefix("Temporal.") ||
      feature.has_prefix("decorators") {
      return Some("feature:\{feature}")
    }
  }
  // Skip tests depending on C-level $262 host hooks not exposed to JS yet.
  if meta.includes.contains("detachArrayBuffer.js") ||
    source.contains("$262.detachArrayBuffer") {
    return Some("host:$262.detachArrayBuffer")
  }
  if source.contains("$262.evalScript") {
    return Some("host:$262.evalScript")
  }
  if source.contains("$262.createRealm") {
    return Some("host:$262.createRealm")
  }
  if source.contains("$262.agent") {
    return Some("host:$262.agent")
  }
  if source.contains("$262.gc") {
    return Some("host:$262.gc")
  }
  if source.contains("$262.IsHTMLDDA") {
    return Some("host:$262.IsHTMLDDA")
  }
  None
}
