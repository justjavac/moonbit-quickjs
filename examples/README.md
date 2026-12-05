# Examples

This directory contains runnable examples for `justjavac/quickjs`.

From the repository root, you can run them with:

```text
moon -C examples run basic_eval
moon -C examples run json_bridge
moon -C examples run error_handling
moon -C examples run pending_jobs
moon -C examples run host_callback
moon -C examples run esm_modules
```

## `basic_eval`

Evaluates a small JavaScript expression and prints the result.

## `json_bridge`

Creates JavaScript values from MoonBit, reads properties back, and serializes
the result with `JSON.stringify`.

## `error_handling`

Shows how to detect evaluation failures and read the pending exception message.

## `pending_jobs`

Shows how to schedule a Promise callback and drive the QuickJS job queue from
MoonBit.

## `host_callback`

Defines a nested JavaScript global backed by a MoonBit closure and returns a
JSON object to the script.

## `esm_modules`

Enables the filesystem ES module loader and imports static, dynamic, and JSON
modules, including `import.meta.url` and `import.meta.main`.
