# quickjs

MoonBit bindings for the QuickJS JavaScript engine. This package exposes three public handles:

- `Runtime` for allocator state and pending jobs
- `Context` for execution scope and exception state
- `Value` for JavaScript values

Destroy values before contexts, and destroy contexts before the runtime.

## Quick Start

```mbt check
///|
test {
  let runtime = @quickjs.Runtime::new()
  let context = runtime.new_context()

  let result = context.eval("1 + 2")
  guard !result.is_exception() else {
    let message = context.exception_message()
    result.destroy()
    fail(message)
  }

  inspect(result.to_int32(context), content="3")

  result.destroy()
  context.destroy()
  runtime.destroy()
}
```

## Host callbacks

`define_host_function` installs a JavaScript global whose implementation runs
in MoonBit. The callback receives the registered name and a JSON array string
of all JavaScript arguments. Its return value must be JSON text, which QuickJS
parses back into a value. Dotted names create nested globals.

```mbt check
///|
test {
  let runtime = @quickjs.Runtime::new()
  defer runtime.destroy()
  let context = runtime.new_context()
  defer context.destroy()

  let installed = context.define_host_function("Fus.hostCall", fn(name, args) {
    ignore(name)
    "{\"args\":\{args}}"
  })
  assert_true(installed)

  let result = context.eval("Fus.hostCall(1, 'moonbit').args[1]")
  defer result.destroy()
  inspect(result.to_string_lossy(context), content="moonbit")
}
```

## Checked errors and scoped lifetimes

The checked API returns `Result` instead of sentinel values, and scope helpers
make the explicit `Value` lifetime automatic:

```mbt check
///|
test {
  let runtime = @quickjs.Runtime::new()
  defer runtime.destroy()
  let context = runtime.new_context()
  defer context.destroy()

  match context.eval_checked("41 + 1") {
    Ok(value) => {
      defer value.destroy()
      inspect(value.to_int32(context), content="42")
    }
    Err(error) => fail(error.message())
  }

  let answer = context.with_eval("6 * 7", value => value.to_int32(context))
  inspect(answer, content="42")
}
```

`Value::try_to_int32()`, `try_to_float64()`, `try_to_bool()`,
`try_set_property()`, and `try_set_index()` return `Result[_, QuickJsError]`.
`Runtime::scope()` and `Runtime::with_context()` provide the same pattern for
runtimes and contexts.

## Interrupts and sandboxing

Attach an `InterruptFlag` to stop an untrusted script that never returns, and
build a context with only the intrinsics you allow:

```mbt check
///|
test {
  let runtime = @quickjs.Runtime::new()
  defer runtime.destroy()
  let flag = @quickjs.InterruptFlag::new()
  runtime.set_interrupt(flag)

  let context = runtime.new_context()
  defer context.destroy()
  assert_true(
    context.define_host_function("trip", (_, _) => {
      flag.set(true)
      "true"
    }),
  )

  let value = context.eval("trip(); while (true) {}")
  defer value.destroy()
  assert_true(value.is_exception())
  ignore(context.exception_message())

  flag.set(false)
  runtime.clear_interrupt()
  let restricted = runtime.new_context_with_intrinsics(["base", "eval"])
  match restricted {
    Err(error) => fail(error.message())
    Ok(context) => {
      defer context.destroy()
      let json = context.eval("typeof JSON")
      defer json.destroy()
      inspect(json.to_string_lossy(context), content="undefined")
    }
  }
}
```

## Module loader

`Runtime::set_module_loader()` supplies source text for ES module specifiers.
Returning `None` produces a normal QuickJS reference error.

```mbt check
///|
test {
  let runtime = @quickjs.Runtime::new()
  defer runtime.destroy()
  assert_true(
    runtime.set_module_loader(name => {
      if name == "answer" {
        Some("export const answer = 42;")
      } else {
        None
      }
    }),
  )
  let context = runtime.new_context()
  defer context.destroy()
  let value = context.eval_checked(
    "import { answer } from 'answer'; answer",
    options=@quickjs.EvalOptions::for_module(),
  )
  match value {
    Ok(promise) => {
      defer promise.destroy()
      while runtime.is_job_pending() {
        ignore(runtime.execute_pending_job())
      }
    }
    Err(error) => fail(error.message())
  }
}
```

## Features

- Native-only MoonBit package built on top of a small FFI surface
- QuickJS engine compiled from vendored C sources on Windows, Linux, and macOS
- Explicit lifecycle management plus `Runtime::scope()` / `with_context()` helpers
- Checked evaluation, conversion, and property APIs with `QuickJsError`
- Interrupt flags, intrinsic allowlists, and a MoonBit-backed ES module loader
- Length-aware string boundaries that preserve embedded NUL bytes
- Routines for evaluation, JSON parsing, property access, and Promise jobs
- Host callbacks exposed as JavaScript globals with JSON argument and result bridging
