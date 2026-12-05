///|
fn resolve_module_dir() -> String {
  match @env.current_dir() {
    Some(cwd) => {
      let norm = cwd.replace_all(old="\\", new="/")
      if norm.has_suffix("/examples") {
        "esm_modules"
      } else if norm.has_suffix("/esm_modules") {
        "."
      } else {
        "examples/esm_modules"
      }
    }
    None => "examples/esm_modules"
  }
}

///|
fn main {
  let module_dir = resolve_module_dir()
  let runtime = @quickjs.Runtime::new()
  defer runtime.destroy()
  runtime.enable_fs_module_loader(base_dir=module_dir)

  let context = runtime.new_context()
  defer context.destroy()

  let code =
    #|import { add, answer } from "./math.mjs";
    #|import config from "./config.json" with { type: "json" };
    #|const dynamic = await import("./math.mjs");
    #|globalThis.summary = `${config.engine} esm=${config.esm} answer=${answer} sum=${dynamic.add(20, 22)} main=${import.meta.main}`;
  let promise = context.eval(
    code,
    filename="\{module_dir}/entry.mjs",
    flags=@quickjs.eval_type_module,
  )
  defer promise.destroy()

  if promise.is_exception() {
    println("module error: \{context.exception_message()}")
    return
  }

  while runtime.is_job_pending() {
    ignore(runtime.execute_pending_job())
  }

  if promise.promise_state(context) == @quickjs.promise_state_rejected {
    let reason = promise.promise_result(context)
    defer reason.destroy()
    println("module rejected: \{reason.to_string_lossy(context)}")
    return
  }

  let summary = context.eval("globalThis.summary")
  defer summary.destroy()
  println(summary.to_string_lossy(context))
}
