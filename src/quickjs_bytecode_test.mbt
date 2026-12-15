///|
test "bytecode compile, serialize, and execute across separate runtimes" {
  // Compile in build-time runtime A
  let rt_build = @quickjs.Runtime::new()
  let ctx_build = rt_build.new_context()
  let bytecode = match ctx_build.compile("const x = 19; const y = 23; x + y;") {
    Ok(bytes) => bytes
    Err(err) => abort(err.message())
  }
  ctx_build.destroy()
  rt_build.destroy()
  assert_true(bytecode.length() > 0)

  // Execute in runtime B (copied bytecode)
  let rt_run = @quickjs.Runtime::new()
  defer rt_run.destroy()
  let ctx_run = rt_run.new_context()
  defer ctx_run.destroy()
  let result = match ctx_run.eval_bytecode(bytecode) {
    Ok(v) => v
    Err(err) => abort(err.message())
  }
  defer result.destroy()
  inspect(result.to_int32(ctx_run), content="42")

  // Execute in runtime C with JS_READ_OBJ_ROM_DATA enabled
  let rt_rom = @quickjs.Runtime::new()
  defer rt_rom.destroy()
  let ctx_rom = rt_rom.new_context()
  defer ctx_rom.destroy()
  let rom_result = match ctx_rom.eval_bytecode(bytecode, rom_data=true) {
    Ok(v) => v
    Err(err) => abort(err.message())
  }
  defer rom_result.destroy()
  inspect(rom_result.to_int32(ctx_rom), content="42")
}

///|
test "write_object_bytecode serializes compile-only script handle" {
  let rt_build = @quickjs.Runtime::new()
  let ctx_build = rt_build.new_context()
  let compiled = ctx_build.eval(
    "6 * 7",
    flags=@quickjs.eval_type_global | @quickjs.eval_flag_compile_only,
  )
  let bytecode = match ctx_build.write_object_bytecode(compiled) {
    Ok(bytes) => bytes
    Err(err) => abort(err.message())
  }
  compiled.destroy()
  ctx_build.destroy()
  rt_build.destroy()

  let rt_run = @quickjs.Runtime::new()
  defer rt_run.destroy()
  let ctx_run = rt_run.new_context()
  defer ctx_run.destroy()
  let value = match ctx_run.eval_bytecode(bytecode) {
    Ok(v) => v
    Err(err) => abort(err.message())
  }
  defer value.destroy()
  inspect(value.to_int32(ctx_run), content="42")
}

///|
test "bytecode invalid or empty payload reports QuickJsError" {
  let runtime = @quickjs.Runtime::new()
  defer runtime.destroy()
  let context = runtime.new_context()
  defer context.destroy()

  match context.read_object_bytecode(b"") {
    Ok(v) => {
      v.destroy()
      abort("expected empty bytecode to fail")
    }
    Err(err) => assert_true(err.message().contains("empty"))
  }
  match context.read_object_bytecode(b"\xFF\x00\x01") {
    Ok(v) => {
      v.destroy()
      abort("expected corrupt bytecode to fail")
    }
    Err(err) => assert_true(err.message().length() > 0)
  }
}

///|
test "bytecode module loader resolves relative chunks, bare specifiers, and module namespace" {
  // Precompile four modules in a build-time Runtime
  let modules : Map[String, Bytes] = Map([])
  let rt_build = @quickjs.Runtime::new()
  let ctx_build = rt_build.new_context()
  let shared_bc = match
    ctx_build.compile(
      "export function wrap(s) { return '<main>' + s + '</main>'; }",
      filename="shared/format.mjs",
      is_module=true,
    ) {
    Ok(b) => b
    Err(err) => abort(err.message())
  }
  let chunk_bc = match
    ctx_build.compile(
      "import { wrap } from '../shared/format.mjs';\n" +
      "import env from 'virtual:env';\n" +
      "export const chunkUrl = import.meta.url;\n" +
      "export function render(name) { return wrap(env.prefix + ':' + name); }",
      filename="chunks/render.mjs",
      is_module=true,
    ) {
    Ok(b) => b
    Err(err) => abort(err.message())
  }
  let env_bc = match
    ctx_build.compile(
      "export default { prefix: 'app' };",
      filename="virtual:env",
      is_module=true,
    ) {
    Ok(b) => b
    Err(err) => abort(err.message())
  }
  let entry_bc = match
    ctx_build.compile(
      "import { render, chunkUrl } from './chunks/render.mjs';\n" +
      "export const meta = chunkUrl;\n" +
      "export default { render };",
      filename="index.mjs",
      is_module=true,
    ) {
    Ok(b) => b
    Err(err) => abort(err.message())
  }
  ctx_build.destroy()
  rt_build.destroy()

  modules["shared/format.mjs"] = shared_bc
  modules["chunks/render.mjs"] = chunk_bc
  modules["virtual:env"] = env_bc
  modules["index.mjs"] = entry_bc

  // Load and run in a fresh Runtime with rom_data=true
  let runtime = @quickjs.Runtime::new()
  defer runtime.destroy()
  assert_true(
    runtime.set_bytecode_module_loader(
      fn(name) { modules.get(name) },
      rom_data=true,
    ),
  )
  let context = runtime.new_context()
  defer context.destroy()

  let entry_mod = match
    context.read_object_bytecode(modules["index.mjs"], rom_data=true) {
    Ok(m) => m
    Err(err) => abort(err.message())
  }
  defer entry_mod.destroy()

  let eval_promise = match context.eval_function(entry_mod) {
    Ok(v) => v
    Err(err) => abort(err.message())
  }
  defer eval_promise.destroy()
  while runtime.is_job_pending() {
    assert_true(runtime.execute_pending_job() >= 0)
  }
  assert_eq(
    eval_promise.promise_state(context),
    @quickjs.promise_state_fulfilled,
  )

  let ns = match context.module_namespace(entry_mod) {
    Ok(v) => v
    Err(err) => abort(err.message())
  }
  defer ns.destroy()

  let meta = ns.get_property(context, "meta")
  defer meta.destroy()
  inspect(meta.to_string_lossy(context), content="file:///chunks/render.mjs")

  let global = context.global_object()
  defer global.destroy()
  ignore(global.set_property(context, "__entryNs", ns))
  let rendered = context.eval("__entryNs.default.render('ssr')")
  defer rendered.destroy()
  inspect(rendered.to_string_lossy(context), content="<main>app:ssr</main>")
}

///|
test "bytecode error paths, module lifecycle guards, circular imports, and URL scheme normalization" {
  let runtime = @quickjs.Runtime::new()
  defer runtime.destroy()
  let context = runtime.new_context()
  defer context.destroy()

  // 1. compile() syntax errors on script and module (no double "SyntaxError:" prefix)
  match context.compile("const = ;") {
    Ok(_) => abort("expected script syntax error")
    Err(err) => {
      assert_true(err.message().contains("SyntaxError"))
      assert_false(err.message().contains("SyntaxError: SyntaxError"))
    }
  }
  match
    context.compile("export const = ;", filename="bad.mjs", is_module=true) {
    Ok(_) => abort("expected module syntax error")
    Err(err) => {
      assert_true(err.message().contains("SyntaxError"))
      assert_false(err.message().contains("SyntaxError: SyntaxError"))
    }
  }

  // 2. write_object_bytecode error on non-serializable runtime JS closure
  let closure = context.eval("() => 1")
  defer closure.destroy()
  match context.write_object_bytecode(closure) {
    Ok(_) => abort("expected runtime closure serialization to fail")
    Err(err) => assert_true(err.message().length() > 0)
  }

  // 3. eval_bytecode error path and corrupt bytecode with rom_data=true
  match context.eval_bytecode(b"\xFF\x00\x01", rom_data=true) {
    Ok(v) => {
      v.destroy()
      abort("expected corrupt rom_data bytecode to fail")
    }
    Err(err) => assert_true(err.message().length() > 0)
  }

  // 4. eval_function on non-function and module_namespace on non-module
  let num = context.new_int32(5)
  defer num.destroy()
  match context.eval_function(num) {
    Ok(v) => {
      v.destroy()
      abort("expected eval_function on number to fail")
    }
    Err(err) => assert_true(err.message().length() > 0)
  }
  match context.module_namespace(num) {
    Ok(v) => {
      v.destroy()
      abort("expected module_namespace on number to fail")
    }
    Err(err) => assert_true(err.message().contains("not an ES module"))
  }

  // 5. module_namespace on unevaluated ES module fails cleanly (no segfault)
  let simple_mod_bc = match
    context.compile(
      "export const x = 1;",
      filename="simple.mjs",
      is_module=true,
    ) {
    Ok(b) => b
    Err(err) => abort(err.message())
  }
  let uneval_mod = match context.read_object_bytecode(simple_mod_bc) {
    Ok(m) => m
    Err(err) => abort(err.message())
  }
  defer uneval_mod.destroy()
  match context.module_namespace(uneval_mod) {
    Ok(v) => {
      v.destroy()
      abort("expected unevaluated module_namespace to fail")
    }
    Err(err) => assert_true(err.message().contains("not been evaluated"))
  }

  // 6. Calling eval_function twice after a failed module link fails cleanly (no segfault)
  let missing_dep_bc = match
    context.compile(
      "import { nope } from './missing.mjs'; export const v = nope;",
      filename="broken_entry.mjs",
      is_module=true,
    ) {
    Ok(b) => b
    Err(err) => abort(err.message())
  }
  assert_true(
    runtime.set_bytecode_module_loader(fn(_name) { None }, rom_data=false),
  )
  let broken_mod = match context.read_object_bytecode(missing_dep_bc) {
    Ok(m) => m
    Err(err) => abort(err.message())
  }
  defer broken_mod.destroy()
  match context.eval_function(broken_mod) {
    Ok(v) => {
      v.destroy()
      abort("expected missing dependency to fail")
    }
    Err(err) => assert_true(err.message().contains("not found"))
  }
  match context.eval_function(broken_mod) {
    Ok(v) => {
      v.destroy()
      abort("expected second eval_function after failed link to fail")
    }
    Err(err) => assert_true(err.message().contains("failed to resolve"))
  }

  // 7. Non-module bytecode and mismatched module filename rejected by bytecode loader
  let script_bc = match context.compile("1 + 1") {
    Ok(b) => b
    Err(err) => abort(err.message())
  }
  let wrong_name_bc = match
    context.compile("export const z = 1;", filename="wrong.mjs", is_module=true) {
    Ok(b) => b
    Err(err) => abort(err.message())
  }
  let import_script_bc = match
    context.compile(
      "import 'as_script';",
      filename="use_script.mjs",
      is_module=true,
    ) {
    Ok(b) => b
    Err(err) => abort(err.message())
  }
  let import_mismatch_bc = match
    context.compile(
      "import 'expected.mjs';",
      filename="use_mismatch.mjs",
      is_module=true,
    ) {
    Ok(b) => b
    Err(err) => abort(err.message())
  }
  assert_true(
    runtime.set_bytecode_module_loader(
      fn(name) {
        if name == "as_script" {
          Some(script_bc)
        } else if name == "expected.mjs" {
          Some(wrong_name_bc)
        } else {
          None
        }
      },
      rom_data=false,
    ),
  )
  match context.eval_bytecode(import_script_bc) {
    Ok(v) => {
      v.destroy()
      abort("expected non-module bytecode import to fail")
    }
    Err(err) => assert_true(err.message().contains("not an ES module"))
  }
  match context.eval_bytecode(import_mismatch_bc) {
    Ok(v) => {
      v.destroy()
      abort("expected mismatched module name to fail")
    }
    Err(err) => assert_true(err.message().contains("does not match"))
  }

  // 8. Circular ES module imports over bytecode module loader work cleanly
  let rt_circ = @quickjs.Runtime::new()
  defer rt_circ.destroy()
  let ctx_circ = rt_circ.new_context()
  defer ctx_circ.destroy()
  let a_bc = match
    ctx_circ.compile(
      "import { b } from './b.mjs'; export const a = 'A'; export function pair() { return a + b; }",
      filename="a.mjs",
      is_module=true,
    ) {
    Ok(b) => b
    Err(err) => abort(err.message())
  }
  let b_bc = match
    ctx_circ.compile(
      "import { a } from './a.mjs'; export const b = 'B'; export function checkA() { return a; }",
      filename="b.mjs",
      is_module=true,
    ) {
    Ok(b) => b
    Err(err) => abort(err.message())
  }
  assert_true(
    rt_circ.set_bytecode_module_loader(
      fn(name) {
        if name == "a.mjs" {
          Some(a_bc)
        } else if name == "b.mjs" {
          Some(b_bc)
        } else {
          None
        }
      },
      rom_data=false,
    ),
  )
  let mod_a = match ctx_circ.read_object_bytecode(a_bc) {
    Ok(m) => m
    Err(err) => abort(err.message())
  }
  defer mod_a.destroy()
  let circ_p = match ctx_circ.eval_function(mod_a) {
    Ok(v) => v
    Err(err) => abort(err.message())
  }
  defer circ_p.destroy()
  while rt_circ.is_job_pending() {
    assert_true(rt_circ.execute_pending_job() >= 0)
  }
  let circ_ns = match ctx_circ.module_namespace(mod_a) {
    Ok(v) => v
    Err(err) => abort(err.message())
  }
  defer circ_ns.destroy()
  let g_circ = ctx_circ.global_object()
  defer g_circ.destroy()
  ignore(g_circ.set_property(ctx_circ, "__circNs", circ_ns))
  let pair_val = ctx_circ.eval("__circNs.pair()")
  defer pair_val.destroy()
  inspect(pair_val.to_string_lossy(ctx_circ), content="AB")

  // 9. URL-schemed module bases (file:/// and https://) remain intact under set_module_loader
  let rt_url = @quickjs.Runtime::new()
  defer rt_url.destroy()
  let seen : Array[String] = []
  assert_true(
    rt_url.set_module_loader(fn(name) {
      seen.push(name)
      if name == "https://example.com/lib/dep.mjs" {
        Some("export const val = 42;")
      } else {
        None
      }
    }),
  )
  let ctx_url = rt_url.new_context()
  defer ctx_url.destroy()
  let url_p = match
    ctx_url.eval_checked(
      "import { val } from '../lib/dep.mjs'; globalThis.__urlVal = val;",
      options=@quickjs.EvalOptions::for_module(
        filename="https://example.com/app/index.mjs",
      ),
    ) {
    Ok(v) => v
    Err(err) => abort(err.message())
  }
  defer url_p.destroy()
  while rt_url.is_job_pending() {
    assert_true(rt_url.execute_pending_job() >= 0)
  }
  let url_val = ctx_url.eval("globalThis.__urlVal")
  defer url_val.destroy()
  inspect(url_val.to_int32(ctx_url), content="42")
  assert_eq(seen, ["https://example.com/lib/dep.mjs"])
}
