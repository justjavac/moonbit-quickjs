///|
/// Strictness mode for running tests without `onlyStrict`/`noStrict`/`raw`.
#derive(Eq, Debug)
pub(all) enum RunMode {
  Default
  Strict
  Both
}

///|
/// Result of executing a single Test262 file.
#derive(Eq, Debug)
pub(all) enum TestOutcome {
  Passed
  Skipped(String)
  Failed(String)
}

///|
/// Recorded failure for summary reporting.
#derive(Eq, Debug)
pub(all) struct TestFailure {
  path : String
  message : String
}

///|
/// Aggregated counts and failure records for a Test262 run.
#derive(Debug)
pub(all) struct RunSummary {
  mut total : Int32
  mut passed : Int32
  mut failed : Int32
  mut skipped : Int32
  skip_reasons : Map[String, Int32]
  failures : Array[TestFailure]
}

///|
/// Creates an empty run summary.
pub fn RunSummary::new() -> RunSummary {
  {
    total: 0,
    passed: 0,
    failed: 0,
    skipped: 0,
    skip_reasons: {},
    failures: [],
  }
}

///|
/// In-memory cache of Test262 harness files (`assert.js`, `sta.js`, etc.).
pub struct HarnessCache {
  harness_dir : String
  files : Map[String, String]
}

///|
/// Creates a harness cache backed by `harness_dir` (e.g. `target/test262/harness`).
pub fn HarnessCache::new(harness_dir : String) -> HarnessCache {
  { harness_dir, files: {}, }
}

///|
/// Inserts a harness file directly in memory (useful for unit tests).
pub fn HarnessCache::insert(
  self : HarnessCache,
  name : String,
  content : String,
) -> Unit {
  self.files[name] = content
}

///|
/// Loads a harness file by name, caching its contents in memory.
pub fn HarnessCache::load(self : HarnessCache, name : String) -> String raise {
  match self.files.get(name) {
    Some(cached) => cached
    None => {
      let full_path = join_path(self.harness_dir, name)
      let content = @fs.read_file_to_string(full_path)
      self.files[name] = content
      content
    }
  }
}

///|
/// Joins two path segments with `/`, avoiding duplicate separators.
pub fn join_path(base : String, child : String) -> String {
  if base.length() == 0 {
    return child
  }
  if base.has_suffix("/") || base.has_suffix("\\") {
    "\{base}\{child}"
  } else {
    "\{base}/\{child}"
  }
}

///|
/// Recursively collects all `.js` files under `path` (or returns `[path]` if it is a file).
pub fn collect_test_files(path : String) -> Array[String] raise {
  let out : Array[String] = []
  collect_test_files_into(path, out)
  out.sort()
  out
}

///|
fn collect_test_files_into(path : String, out : Array[String]) -> Unit raise {
  if @fs.is_file(path) {
    if path.has_suffix(".js") {
      out.push(path)
    }
    return
  }
  if @fs.is_dir(path) {
    let entries = @fs.read_dir(path)
    for entry in entries {
      collect_test_files_into(join_path(path, entry), out)
    }
  }
}

///|
/// Minimal JavaScript host shim injected before Test262 harness files.
/// Uses a null-prototype state object so tests that define setters on
/// `Object.prototype` or `Array.prototype` cannot break async `print()` capture.
let host_shim_js : String =
  #|globalThis.__test262_state = Object.create(null);
  #|globalThis.__test262_state.done = false;
  #|globalThis.__test262_state.failure = "";
  #|globalThis.__test262_state.log = "";
  #|globalThis.print = function(msg) {
  #|  const text = String(msg);
  #|  const st = globalThis.__test262_state;
  #|  if (text.startsWith("Test262:AsyncTestFailure:")) {
  #|    if (!st.failure) st.failure = text;
  #|  } else if (text === "Test262:AsyncTestComplete") {
  #|    st.done = true;
  #|  }
  #|  st.log = st.log ? st.log + " | " + text : text;
  #|};
  #|globalThis.$262 = {
  #|  global: globalThis,
  #|};
  #|

///|
/// Extracts the error type name and display message from a JS exception value.
fn value_error_type(
  context : @quickjs.Context,
  val : @quickjs.Value,
) -> (String, String) {
  let message = val.to_string_lossy(context)
  if val.is_object() {
    let name_val = val.get_property(context, "name")
    defer name_val.destroy()
    if !name_val.is_exception() && name_val.is_string() {
      return (name_val.to_string_lossy(context), message)
    }
  }
  let inferred = match message.find(":") {
    Some(idx) => message[:idx].trim(chars=" \t").to_owned()
    None => message
  }
  (inferred, message)
}

///|
/// Extracts the error type name from the context's pending exception.
fn exception_type_name(context : @quickjs.Context) -> (String, String) {
  let exc = context.get_exception()
  defer exc.destroy()
  value_error_type(context, exc)
}

///|
/// Evaluates a harness file in `context`, returning an error message on failure.
fn eval_harness_script(
  context : @quickjs.Context,
  filename : String,
  code : String,
) -> String? {
  let res = context.eval(code, filename~)
  defer res.destroy()
  if res.is_exception() {
    Some("harness \{filename} threw: \{context.exception_message()}")
  } else {
    None
  }
}

///|
/// Drains the QuickJS Promise job queue with a step limit to prevent hangs.
fn drain_jobs(runtime : @quickjs.Runtime) -> Unit {
  let mut steps = 0
  while runtime.is_job_pending() && steps < 10000 {
    ignore(runtime.execute_pending_job())
    steps += 1
  }
}

///|
/// Checks the captured `print()` output for async Test262 completion or failure.
fn check_async_output(context : @quickjs.Context) -> String? {
  let status = context.eval(
    (
      #|(function() {
      #|  const st = globalThis.__test262_state;
      #|  if (!st) return "MISSING:no state";
      #|  if (st.failure) return "FAIL:" + st.failure;
      #|  if (st.done) return "OK";
      #|  return "MISSING:" + st.log;
      #|})()
    ),
    filename="<test262-async-check>",
  )
  defer status.destroy()
  if status.is_exception() {
    return Some("async check failed: \{context.exception_message()}")
  }
  let text = status.to_string_lossy(context)
  if text == "OK" {
    None
  } else if text.has_prefix("FAIL:") {
    Some(text[5:].to_owned())
  } else {
    Some("async test did not complete (\{text})")
  }
}

///|
/// Executes one strictness variant of a Test262 source file.
fn run_variant(
  path : String,
  source : String,
  meta : TestMetadata,
  harness : HarnessCache,
  strict : Bool,
) -> String? {
  let is_raw = meta.has_flag("raw")
  let is_async = meta.has_flag("async")
  let is_module = meta.has_flag("module")
  let eval_type = if is_module {
    @quickjs.eval_type_module
  } else {
    @quickjs.eval_type_global
  }

  let runtime = @quickjs.Runtime::new()
  defer runtime.destroy()
  runtime.set_max_stack_size(1048576UL)
  runtime.enable_fs_module_loader()
  if meta.has_flag("CanBlockIsFalse") {
    runtime.set_can_block(false)
  }

  let context = runtime.new_context()
  defer context.destroy()

  if !is_raw {
    if eval_harness_script(context, "<test262-shim>", host_shim_js) is Some(err) {
      return Some(err)
    }
    let harness_files : Array[String] = ["assert.js", "sta.js"]
    if is_async {
      harness_files.push("doneprintHandle.js")
    }
    for inc in meta.includes {
      if !harness_files.contains(inc) {
        harness_files.push(inc)
      }
    }
    for name in harness_files {
      let content = harness.load(name) catch {
        err => return Some("failed to load harness \{name}: \{Repr(err)}")
      }
      if eval_harness_script(context, name, content) is Some(err) {
        return Some(err)
      }
    }
  }

  let code = if strict && !is_raw && !is_module {
    "\"use strict\";\n\{source}"
  } else {
    source
  }

  match meta.negative {
    Some(neg) =>
      if neg.phase == "parse" {
        let compiled = context.eval(
          code,
          filename=path,
          flags=eval_type | @quickjs.eval_flag_compile_only,
        )
        defer compiled.destroy()
        if !compiled.is_exception() {
          return Some("expected parse \{neg.error_type}, but compiled cleanly")
        }
        let (actual_type, msg) = exception_type_name(context)
        if actual_type != neg.error_type {
          return Some(
            "expected parse \{neg.error_type}, got \{actual_type} (\{msg})",
          )
        }
        None
      } else {
        // For runtime negative tests, verify it parses cleanly first.
        // For module `resolution` errors, QuickJS loads imported fixtures
        // during compile-only, so skip the pre-check.
        if neg.phase == "runtime" {
          let compiled = context.eval(
            code,
            filename=path,
            flags=eval_type | @quickjs.eval_flag_compile_only,
          )
          let parse_failed = compiled.is_exception()
          compiled.destroy()
          if parse_failed {
            let (actual_type, msg) = exception_type_name(context)
            return Some(
              "expected \{neg.phase} \{neg.error_type}, but failed during parse with \{actual_type} (\{msg})",
            )
          }
        }

        let res = context.eval(code, filename=path, flags=eval_type)
        defer res.destroy()
        if res.is_exception() {
          let (actual_type, msg) = exception_type_name(context)
          if actual_type != neg.error_type {
            return Some(
              "expected \{neg.phase} \{neg.error_type}, got \{actual_type} (\{msg})",
            )
          }
          return None
        }
        drain_jobs(runtime)
        if is_module &&
          res.promise_state(context) == @quickjs.promise_state_rejected {
          let reason = res.promise_result(context)
          defer reason.destroy()
          let (actual_type, msg) = value_error_type(context, reason)
          if actual_type != neg.error_type {
            return Some(
              "expected \{neg.phase} \{neg.error_type}, got \{actual_type} (\{msg})",
            )
          }
          return None
        }
        if is_async {
          match check_async_output(context) {
            Some(msg) =>
              if msg.contains(neg.error_type) {
                return None
              } else {
                return Some(
                  "expected \{neg.phase} \{neg.error_type}, got \{msg}",
                )
              }
            None =>
              return Some(
                "expected \{neg.phase} \{neg.error_type}, but async test passed",
              )
          }
        }
        Some("expected \{neg.phase} \{neg.error_type}, but succeeded")
      }
    None => {
      let res = context.eval(code, filename=path, flags=eval_type)
      defer res.destroy()
      if res.is_exception() {
        return Some(context.exception_message())
      }
      drain_jobs(runtime)
      if is_module {
        let state = res.promise_state(context)
        if state == @quickjs.promise_state_rejected {
          let reason = res.promise_result(context)
          defer reason.destroy()
          return Some(reason.to_string_lossy(context))
        }
        if state == @quickjs.promise_state_pending && !is_async {
          return Some("module promise remained pending")
        }
      }
      if is_async {
        return check_async_output(context)
      }
      None
    }
  }
}

///|
/// Runs a single Test262 test given its path and source text.
pub fn run_test_source(
  path : String,
  source : String,
  harness : HarnessCache,
  mode~ : RunMode = Default,
) -> TestOutcome {
  let meta = parse_frontmatter(source)
  if skip_reason(path, source, meta) is Some(reason) {
    return Skipped(reason)
  }

  let variants : Array[Bool] = if meta.has_flag("raw") ||
    meta.has_flag("module") {
    [false]
  } else if meta.has_flag("onlyStrict") {
    [true]
  } else if meta.has_flag("noStrict") {
    [false]
  } else {
    match mode {
      Default => [false]
      Strict => [true]
      Both => [false, true]
    }
  }

  for strict in variants {
    if run_variant(path, source, meta, harness, strict) is Some(err) {
      let tag = if strict { "[strict] " } else { "" }
      return Failed("\{tag}\{err}")
    }
  }
  Passed
}

///|
/// Executes a list of Test262 `.js` file paths and returns aggregated results.
pub fn run_test_files(
  files : Array[String],
  harness_dir : String,
  mode~ : RunMode = Default,
  limit~ : Int32 = 0,
  verbose~ : Bool = false,
) -> RunSummary {
  let summary = RunSummary::new()
  let harness = HarnessCache::new(harness_dir)

  for file in files {
    if limit > 0 && summary.total >= limit {
      break
    }
    summary.total += 1
    let source = @fs.read_file_to_string(file) catch {
      err => {
        summary.failed += 1
        summary.failures.push({
          path: file,
          message: "read error: \{Repr(err)}",
        })
        continue
      }
    }
    match run_test_source(file, source, harness, mode~) {
      Passed => {
        summary.passed += 1
        if verbose {
          println("PASS \{file}")
        }
      }
      Skipped(reason) => {
        summary.skipped += 1
        let prev = summary.skip_reasons.get(reason).unwrap_or(0)
        summary.skip_reasons[reason] = prev + 1
      }
      Failed(message) => {
        summary.failed += 1
        summary.failures.push({ path: file, message, })
        if verbose {
          println("FAIL \{file}: \{message}")
        }
      }
    }
  }
  summary
}
