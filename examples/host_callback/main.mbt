///|
fn main {
  let runtime = @quickjs.Runtime::new()
  defer runtime.destroy()
  let context = runtime.new_context()
  defer context.destroy()

  let calls = Ref(0)
  let installed = context.define_host_function("Fus.readFile", fn(name, args) {
    ignore(name)
    calls.val = calls.val + 1
    "{\"args\":\{args},\"calls\":\{calls.val}}"
  })
  guard installed else {
    println("failed to install host callback: \{context.exception_message()}")
    return
  }

  let result = context.eval("Fus.readFile('docs/intro.md').calls")
  defer result.destroy()
  guard !result.is_exception() else {
    println(context.exception_message())
    return
  }
  println("host calls = \{result.to_int32(context)}")
}
