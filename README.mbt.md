# quickjs

MoonBit bindings for the QuickJS JavaScript engine. This package exposes three public handles:

- `Runtime` for allocator state and pending jobs
- `Context` for execution scope and exception state
- `Value` for JavaScript values

Destroy values before contexts, and destroy contexts before the runtime.

## Quick Start

```mbt check
test {
  let runtime = Runtime::new()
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
test {
  let runtime = Runtime::new()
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

## Features

- Native-only MoonBit package built on top of a small FFI surface
- QuickJS engine compiled from vendored C sources on Windows, Linux, and macOS
- Explicit lifecycle management for runtimes, contexts, and values
- Routines for evaluation, JSON parsing, property access, and Promise jobs
- Host callbacks exposed as JavaScript globals with JSON argument and result bridging
