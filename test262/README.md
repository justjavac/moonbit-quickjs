# Test262 Runner

A cross-platform (Windows, Linux, macOS) MoonBit runner for the official
[TC39 Test262](https://github.com/tc39/test262) ECMAScript conformance suite,
built on top of `justjavac/quickjs`.

## 1. Fetch TC39 Test262

The Test262 repository contains ~50,000 test files and is intentionally not
committed into this package. Clone it on demand into the gitignored `target/`
directory:

```text
git clone --depth 1 https://github.com/tc39/test262.git target/test262
```

For a faster partial checkout (for example only `harness/`, `test/language/`,
and `test/built-ins/JSON/`):

```text
git clone --depth 1 --filter=blob:none --sparse https://github.com/tc39/test262.git target/test262
git -C target/test262 sparse-checkout set harness test/language/expressions test/built-ins/JSON test/built-ins/Math test/built-ins/Set
```

## 2. Run Tests

From the repository root (or inside `test262/`):

```text
# Run a specific subdirectory (release build recommended for large suites)
moon run --release test262/cmd/main -- language/expressions/addition

# Run multiple subdirectories
moon run --release test262/cmd/main -- built-ins/JSON built-ins/Math built-ins/Set

# Run in both sloppy and strict modes with a limit
moon run --release test262/cmd/main -- --mode both --limit 500 language/expressions

# Run the entire Test262 suite (takes several minutes in --release mode)
moon run --release test262/cmd/main
```

## Options

| Flag | Description |
| --- | --- |
| `--test262 <dir>` | Path to the `tc39/test262` checkout (default: `target/test262`) |
| `--mode <default\|strict\|both>` | Strictness mode for tests without `onlyStrict`/`noStrict`/`raw` |
| `--limit <n>` | Stop after processing `<n>` files |
| `--max-failures <n>` | Maximum failure details printed in the summary (default: `20`) |
| `-v`, `--verbose` | Print every passing and failing test |

## Scope & Skipped Tests

The runner parses Test262 YAML frontmatter (`flags`, `includes`, `features`,
`negative`) and supports normal, strict, `raw`, `module` (ESM static/dynamic
`import`, JSON modules, `import.meta`, top-level `await`), negative
(`parse` / `resolution` / `runtime`), and `async` (Promise job queue) tests.

Tests are automatically skipped when they require:
- Features disabled in upstream QuickJS `2026-06-04` (`Intl.*`, `Temporal`,
  `ShadowRealm`, `decorators`, `explicit-resource-management`, etc.) or
  proposals added to Test262 after `2026-06-04`
- Tests excluded in upstream `bellard/quickjs` `test262.conf`
- Native `$262` host globals not exposed to JS by `@quickjs`
  (`$262.detachArrayBuffer`, `$262.evalScript`, `$262.createRealm`, `$262.gc`,
  `$262.agent`, `IsHTMLDDA`, and `Atomics` / `SharedArrayBuffer`)
