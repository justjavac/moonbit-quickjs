# scripts

Maintenance scripts for this repository.

## vendor_quickjs.py / vendor_quickjs.mbtx

Regenerates the vendored QuickJS C sources under `src/native/` from an upstream
QuickJS checkout. The package compiles these sources as `native-stub` files, so
this script replaces the old workflow that downloaded prebuilt `quickjs.lib` /
`libquickjs.a` artifacts from GitHub Actions.

There are two equivalent implementations: `vendor_quickjs.py` (Python 3) and
`vendor_quickjs.mbtx` (MoonBit script). Both produce byte-identical files and
share the same `--source` / `--check` interface. Keep them in sync when changing
the upstream pin, patch set, or generated headers.

What it writes:

- `src/native/{quickjs,cutils,dtoa,libregexp,libunicode}.c` (patched, with
  `#include "quickjs_build.h"` injected)
- the private headers they include (`cutils.h`, `libunicode-table.h`,
  `quickjs-opcode.h`, ...)
- `src/native/quickjs_build.h`, `src/native/compat/msvc_compat.h`,
  `src/native/compat/sys/time.h`

It deliberately does **not** overwrite `src/native/quickjs.h` — that is the exported
header, already carrying its MSVC fix. The script verifies the fix is present.

Usage:

```text
git clone https://github.com/bellard/quickjs.git target/quickjs-src
git -C target/quickjs-src checkout 3d5e064e9dd67c70f7962836505a7fa067bf0a4e
python scripts/vendor_quickjs.py --source target/quickjs-src
python scripts/vendor_quickjs.py --check --source target/quickjs-src
moon run scripts/vendor_quickjs.mbtx --source target/quickjs-src
moon run scripts/vendor_quickjs.mbtx --check --source target/quickjs-src
moon test --target native
```

Notes:

- `--source` defaults to `target/quickjs-src` (gitignored).
- The pinned upstream revision is recorded as `UPSTREAM_TAG` in the script.
- Every source transformation is applied identically on all platforms; the
  script aborts if a patch no longer matches upstream.
- The `.mbtx` script is run from the repository root: `moon run` sets the working
  directory to the project root, which the script uses to locate `src/native/`.
- Requirements: Python 3 or a MoonBit toolchain, plus a local QuickJS checkout.
  No `gh`, no Node.js, no CMake, and no `-fPIC` juggling — the C sources are
  compiled by `moon` itself with the same flags as the rest of the native build.
