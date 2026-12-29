// run.mjs - runs each case of the .wasm files in a program of its own. test_map.py builds them.
import { readFileSync } from "node:fs"
let failed = 0, all = 0
for (const file of process.argv.slice(2)) {
  const module = new WebAssembly.Module(readFileSync(file))
  const start = () => {
    const js = { say: (p, n) => console.log(new TextDecoder("latin1").decode(new Uint8Array(it.exports.memory.buffer, p, n))) }
    const env = new Proxy({}, { get: (_, name) => () => { throw new Error("not made up: " + String(name)) } })
    const it = new WebAssembly.Instance(module, { js, env })
    if (it.exports.library) {                       // the car's library: its functions are called by their places in it
      const t = it.exports.__indirect_function_table
      t.grow(0x80000)
      for (let k = 0, at; (at = it.exports.library(k, 0)) !== 0; k++) t.set(at, t.get(it.exports.library(k, 1)))
    }
    return it
  }
  for (let i = 0, n = start().exports.count(); i < n; i++) {
    let bad
    try { bad = start().exports.test(i) } catch (e) { console.log("  " + e.stack.split("\n").slice(0, 5).join("\n  ")); bad = 1 }
    all++
    if (bad) { failed++; console.log("  FAILED") }
  }
}
console.log(failed ? `${failed} of ${all} FAILED` : `all ${all} passed`)
process.exit(failed ? 1 : 0)
