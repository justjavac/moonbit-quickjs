# quickjs

MoonBit bindings for the [QuickJS](https://bellard.org/quickjs/) JavaScript engine — run JavaScript from native MoonBit code.

## 优点

- 开箱即用：QuickJS 以 C 源码随包发布，由 MoonBit native 后端直接编译，无需预编译库、Node.js 或额外安装步骤
- 跨平台：支持 Windows、Linux 与 macOS，C 编译器与最终可执行文件保持一致
- API 清晰：`Runtime`、`Context`、`Value` 三个句柄分别管理内存/任务队列、执行作用域与 JS 值，所有权明确
- 安全可控：`Result` 错误 API、资源作用域辅助函数、中断标志、内置对象白名单与 ES 模块加载器
- 功能完整：脚本求值、JSON 互操作、对象/数组属性访问、Promise 任务、宿主回调与 NUL 字节安全字符串

## 使用

安装：

```bash
moon add justjavac/quickjs
```

求值并处理错误：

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

作用域辅助函数会自动释放句柄：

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

更多示例见 [`examples/`](https://github.com/justjavac/moonbit-quickjs/tree/main/examples)，完整说明见 [`README.md`](https://github.com/justjavac/moonbit-quickjs/blob/main/README.md)。

仅支持 native 目标（`supported_targets = "+native"`），按 `Value` → `Context` → `Runtime` 的顺序销毁句柄。
