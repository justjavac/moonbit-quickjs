///|
fn make_test_harness() -> @quickjs_test262.HarnessCache {
  let harness = @quickjs_test262.HarnessCache::new("")
  harness.insert(
    "assert.js",
    (
      #|function Test262Error(message) { this.message = message || ""; }
      #|Test262Error.prototype.name = "Test262Error";
      #|Test262Error.prototype.toString = function() {
      #|  return "Test262Error: " + this.message;
      #|};
      #|function assert(mustBeTrue, message) {
      #|  if (mustBeTrue !== true) {
      #|    throw new Test262Error(message || "Expected true");
      #|  }
      #|}
      #|assert.sameValue = function(actual, expected, message) {
      #|  if (!Object.is(actual, expected)) {
      #|    throw new Test262Error(
      #|      (message ? message + ": " : "") +
      #|        "Expected " + String(expected) + " but got " + String(actual)
      #|    );
      #|  }
      #|};
    ),
  )
  harness.insert(
    "sta.js",
    (
      #|function $DONOTEVALUATE() {
      #|  throw "Test262: This statement should not be evaluated.";
      #|}
    ),
  )
  harness.insert(
    "doneprintHandle.js",
    (
      #|function $DONE(error) {
      #|  if (error) {
      #|    print("Test262:AsyncTestFailure:" + String(error));
      #|  } else {
      #|    print("Test262:AsyncTestComplete");
      #|  }
      #|}
    ),
  )
  harness
}

///|
test "parse_frontmatter parses inline and multiline YAML fields" {
  let source =
    #|/*---
    #|esid: sec-example
    #|description: example test
    #|flags: [onlyStrict, async]
    #|includes:
    #|  - propertyHelper.js
    #|  - compareArray.js
    #|features: [BigInt, Promise.try]
    #|negative:
    #|  phase: runtime
    #|  type: TypeError
    #|---*/
    #|throw new TypeError("boom");
  let meta = @quickjs_test262.parse_frontmatter(source)
  debug_inspect(meta.flags, content="[\"onlyStrict\", \"async\"]")
  debug_inspect(
    meta.includes,
    content="[\"propertyHelper.js\", \"compareArray.js\"]",
  )
  debug_inspect(meta.features, content="[\"BigInt\", \"Promise.try\"]")
  debug_inspect(
    meta.negative,
    content="Some({ phase: \"runtime\", error_type: \"TypeError\" })",
  )
}

///|
test "skip_reason filters fixtures, intl, unsupported features, and host hooks" {
  let plain = @quickjs_test262.parse_frontmatter("")
  debug_inspect(
    @quickjs_test262.skip_reason("test/foo_FIXTURE.js", "", plain),
    content="Some(\"fixture\")",
  )
  debug_inspect(
    @quickjs_test262.skip_reason("test/intl402/Collator/basic.js", "", plain),
    content="Some(\"intl402\")",
  )
  let mod_meta = @quickjs_test262.parse_frontmatter(
    "/*---\nflags: [module]\n---*/",
  )
  debug_inspect(
    @quickjs_test262.skip_reason("test/language/module.js", "", mod_meta),
    content="None",
  )
  let detach_meta = @quickjs_test262.parse_frontmatter(
    "/*---\nincludes: [detachArrayBuffer.js]\n---*/",
  )
  debug_inspect(
    @quickjs_test262.skip_reason("test/detached.js", "", detach_meta),
    content="Some(\"host:$262.detachArrayBuffer\")",
  )
  let intl_meta = @quickjs_test262.parse_frontmatter(
    "/*---\nfeatures: [Temporal]\n---*/",
  )
  debug_inspect(
    @quickjs_test262.skip_reason("test/built-ins/temporal.js", "", intl_meta),
    content="Some(\"feature:Temporal\")",
  )
  debug_inspect(
    @quickjs_test262.skip_reason(
      "test/realm.js", "const r = $262.createRealm();", plain,
    ),
    content="Some(\"host:$262.createRealm\")",
  )
}

///|
test "parse_frontmatter handles CR-only line terminators" {
  let cr_source = "/*---\rincludes: [propertyHelper.js]\rflags: [onlyStrict]\r---*/\r1;"
  let meta = @quickjs_test262.parse_frontmatter(cr_source)
  debug_inspect(meta.includes, content="[\"propertyHelper.js\"]")
  debug_inspect(meta.flags, content="[\"onlyStrict\"]")
}

///|
test "run_test_source executes normal, strict, negative, raw, and async cases" {
  let harness = make_test_harness()

  let ok_src =
    #|/*---
    #|description: basic ES2025 Set union and RegExp.escape
    #|---*/
    #|assert.sameValue(1 + 2, 3);
    #|assert.sameValue(new Set([1, 2]).union(new Set([2, 3])).size, 3);
    #|assert.sameValue(RegExp.escape("a+b"), "\\x61\\+b");
  debug_inspect(
    @quickjs_test262.run_test_source("basic.js", ok_src, harness, mode=Both),
    content="Passed",
  )

  let strict_src =
    #|/*---
    #|flags: [onlyStrict]
    #|negative:
    #|  phase: runtime
    #|  type: ReferenceError
    #|---*/
    #|undeclaredVar = 1;
  debug_inspect(
    @quickjs_test262.run_test_source("strict.js", strict_src, harness),
    content="Passed",
  )

  let parse_neg_src =
    #|/*---
    #|negative:
    #|  phase: parse
    #|  type: SyntaxError
    #|---*/
    #|let let = 1;
  debug_inspect(
    @quickjs_test262.run_test_source("parse_neg.js", parse_neg_src, harness),
    content="Passed",
  )

  let async_src =
    #|/*---
    #|flags: [async]
    #|---*/
    #|Promise.resolve(42).then(v => {
    #|  assert.sameValue(v, 42);
    #|  $DONE();
    #|}, $DONE);
  debug_inspect(
    @quickjs_test262.run_test_source("async.js", async_src, harness),
    content="Passed",
  )

  let raw_src =
    #|/*---
    #|flags: [raw]
    #|---*/
    #|if (typeof assert !== "undefined") throw new Error("harness should not load in raw mode");
  debug_inspect(
    @quickjs_test262.run_test_source("raw.js", raw_src, harness),
    content="Passed",
  )

  let module_src =
    #|/*---
    #|flags: [module]
    #|---*/
    #|export const value = await Promise.resolve(42);
    #|assert.sameValue(value, 42);
  debug_inspect(
    @quickjs_test262.run_test_source("mod.js", module_src, harness),
    content="Passed",
  )

  let array_setter_async =
    #|/*---
    #|flags: [async]
    #|---*/
    #|Object.defineProperty(Array.prototype, "0", {
    #|  set() { throw new Error("should not hit Array.prototype[0]"); }
    #|});
    #|Promise.resolve().then(() => $DONE(), $DONE);
  debug_inspect(
    @quickjs_test262.run_test_source(
      "async_setter.js", array_setter_async, harness,
    ),
    content="Passed",
  )
}
