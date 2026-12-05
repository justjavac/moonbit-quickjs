///|
fn print_usage() -> Unit {
  println("Usage: moon run test262/cmd/main -- [OPTIONS] [PATHS...]")
  println("")
  println("Options:")
  println(
    "  --test262 <dir>       Path to tc39/test262 checkout (default: target/test262)",
  )
  println(
    "  --mode <mode>         Strictness mode: default | strict | both (default: default)",
  )
  println("  --limit <n>           Stop after processing <n> test files")
  println("  --max-failures <n>    Max failure details to print (default: 20)")
  println("  -v, --verbose         Print every pass/fail result")
  println("  -h, --help            Show this help message")
  println("")
  println("Examples:")
  println("  moon run test262/cmd/main -- language/expressions/addition")
  println("  moon run test262/cmd/main -- built-ins/JSON built-ins/Math")
  println(
    "  moon run test262/cmd/main -- --mode both --limit 500 language/statements",
  )
}

///|
fn detect_default_root() -> String {
  if @fs.path_exists("target/test262") {
    "target/test262"
  } else if @fs.path_exists("../target/test262") {
    "../target/test262"
  } else {
    "target/test262"
  }
}

///|
fn resolve_target_path(test_dir : String, arg : String) -> String {
  if @fs.path_exists(arg) {
    arg
  } else {
    @test262.join_path(test_dir, arg)
  }
}

///|
fn main {
  let args = @env.args()
  let mut root = detect_default_root()
  let mut mode : @test262.RunMode = Default
  let mut limit = 0
  let mut max_failures = 20
  let mut verbose = false
  let targets : Array[String] = []

  let mut i = 1
  while i < args.length() {
    let arg = args[i]
    match arg {
      "-h" | "--help" => {
        print_usage()
        return
      }
      "-v" | "--verbose" => {
        verbose = true
        i += 1
      }
      "--test262" => {
        if i + 1 >= args.length() {
          println("Error: --test262 requires a directory path")
          @env.exit(2)
        }
        root = args[i + 1]
        i += 2
      }
      "--mode" => {
        if i + 1 >= args.length() {
          println("Error: --mode requires one of: default, strict, both")
          @env.exit(2)
        }
        mode = match args[i + 1] {
          "default" => Default
          "strict" => Strict
          "both" => Both
          other => {
            println(
              "Error: unknown mode '\{other}' (expected default|strict|both)",
            )
            @env.exit(2)
          }
        }
        i += 2
      }
      "--limit" => {
        if i + 1 >= args.length() {
          println("Error: --limit requires an integer")
          @env.exit(2)
        }
        limit = @string.parse_int(args[i + 1][:]) catch {
          _ => {
            println("Error: invalid --limit value '\{args[i + 1]}'")
            @env.exit(2)
          }
        }
        i += 2
      }
      "--max-failures" => {
        if i + 1 >= args.length() {
          println("Error: --max-failures requires an integer")
          @env.exit(2)
        }
        max_failures = @string.parse_int(args[i + 1][:]) catch {
          _ => {
            println("Error: invalid --max-failures value '\{args[i + 1]}'")
            @env.exit(2)
          }
        }
        i += 2
      }
      _ => {
        targets.push(arg)
        i += 1
      }
    }
  }

  let harness_dir = @test262.join_path(root, "harness")
  let test_dir = @test262.join_path(root, "test")
  if !@fs.path_exists(harness_dir) || !@fs.path_exists(test_dir) {
    println("Test262 checkout not found at '\{root}'.")
    println("Clone tc39/test262 first:")
    println(
      "  git clone --depth 1 https://github.com/tc39/test262.git target/test262",
    )
    @env.exit(1)
  }

  let files : Array[String] = []
  if targets.length() == 0 {
    let found = @test262.collect_test_files(test_dir) catch {
      err => {
        println("Error scanning \{test_dir}: \{Repr(err)}")
        @env.exit(1)
      }
    }
    for f in found {
      files.push(f)
    }
  } else {
    for target in targets {
      let resolved = resolve_target_path(test_dir, target)
      if !@fs.path_exists(resolved) {
        println("Error: path not found: \{target} (tried \{resolved})")
        @env.exit(1)
      }
      let found = @test262.collect_test_files(resolved) catch {
        err => {
          println("Error scanning \{resolved}: \{Repr(err)}")
          @env.exit(1)
        }
      }
      for f in found {
        files.push(f)
      }
    }
  }

  let start_ms = @env.now()
  let summary = @test262.run_test_files(
    files,
    harness_dir,
    mode~,
    limit~,
    verbose~,
  )
  let elapsed_ms = @env.now() - start_ms

  println(
    "test262: \{summary.passed} passed, \{summary.failed} failed, \{summary.skipped} skipped (total \{summary.total}) in \{elapsed_ms}ms",
  )

  if summary.failures.length() > 0 {
    let shown = if summary.failures.length() > max_failures {
      max_failures
    } else {
      summary.failures.length()
    }
    println("")
    println("Failures (showing \{shown} of \{summary.failures.length()}):")
    for idx in 0..<shown {
      let f = summary.failures[idx]
      println("  - \{f.path}: \{f.message}")
    }
  }

  if summary.failed > 0 {
    @env.exit(1)
  }
}
