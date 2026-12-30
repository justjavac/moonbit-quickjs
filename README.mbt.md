# quickjs

MoonBit bindings for the [QuickJS](https://bellard.org/quickjs/) JavaScript engine — run JavaScript from native MoonBit code.

## Advantages

- Self-contained: the QuickJS engine is vendored as C source and compiled by the MoonBit native backend; no prebuilt libraries, Node.js, or extra setup required
- Cross-platform: supports Windows, Linux, and macOS with the same C compiler as the final executable
- Clear ownership: `Runtime`, `Context`, and `Value` manage the allocator and job queue, execution scope, and JavaScript values respectively
- Safe by design: `Result`-based error APIs, scoped lifetime helpers, interrupt flags, intrinsic allowlists, and an ES module loader
- Broad coverage: script evaluation, JSON interop, object/array property access, Promise jobs, host callbacks, and NUL-safe strings
- Background workers: optional `justjavac/quickjs/worker` subpackage with large-stack threads, JSON input, Promise pumping, timeout/cancel, watchdog timers, and native stack probing

## Usage

Install:

```bash
moon add justjavac/quickjs
```

Evaluate JavaScript and handle errors:

```mbt check
///|
test {
  let runtime = @quickjs.Runtime::new()
  defer runtime.destroy()
  let context = runtime.new_context()
  defer context.destroy()

  match context.eval_checked("1 + 2") {
    Ok(value) => {
      defer value.destroy()
      inspect(value.to_int32(context), content="3")
    }
    Err(error) => fail(error.message())
  }
}
```

Scoped helpers release handles automatically:

```mbt check
///|
test {
  let runtime = @quickjs.Runtime::new()
  defer runtime.destroy()
  let answer = runtime.with_context(context =>
    context.with_eval("6 * 7", value => value.to_int32(context))
  )
  inspect(answer, content="42")
}
```

More examples live in [`examples/`](https://github.com/justjavac/moonbit-quickjs/tree/main/examples); the full reference is in [`README.md`](https://github.com/justjavac/moonbit-quickjs/blob/main/README.md).

Only the native target is supported (`supported_targets = "+native"`). Destroy handles in `Value` → `Context` → `Runtime` order.
