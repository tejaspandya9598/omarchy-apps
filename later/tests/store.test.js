const { describe, test } = require("node:test")
const assert = require("node:assert/strict")
const fs = require("node:fs")
const path = require("node:path")
const T = require("./load-tasks.js")
const { folder, quickshell } = require("./helpers.js")

const storeUrl = "file://" + path.join(__dirname, "..", "Store.qml")

// Opens two copies of Store.qml on `file`, as two monitors' bars do, in a
// Quickshell of their own, runs the steps 400 ms apart and returns what the
// last one evaluates to. Steps are QML source that sees `a`, `b` and `T`.
// { fullDisk: folder } first puts a full disk there, holding the list "one".
async function run(t, file, ...steps) {
  const options = typeof steps[0] === "object" ? steps.shift() : {}
  const dir = folder(t)
  fs.copyFileSync(path.join(__dirname, "..", "Tasks.js"), path.join(dir, "Tasks.js"))
  fs.writeFileSync(path.join(dir, "shell.qml"), `
    import QtQuick
    import Quickshell
    import "Tasks.js" as T
    ShellRoot {
      id: root
      property var a
      property var b
      property int step: 0
      property var steps: [${steps.map(s => `function() { return ${s} }`).join(",")}]
      Component.onCompleted: {
        var component = Qt.createComponent("${storeUrl}")
        if (component.status !== Component.Ready) {
          console.log("RESULT " + JSON.stringify({ failed: component.errorString() }))
          Qt.callLater(Qt.quit)
          return
        }
        a = component.createObject(root)
        b = component.createObject(root)
      }
      Timer {
        interval: 400; running: !!root.b; repeat: true
        onTriggered: {
          var result = root.steps[root.step++]()
          if (root.step < root.steps.length) return
          console.log("RESULT " + JSON.stringify(result))
          Qt.quit()
        }
      }
    }`)
  return (await quickshell(dir, { LATER_TASKS: file }, options)).result
}

const state = "({ ready: a.ready, problem: a.problem, texts: a.tasks.map(function(x) { return x.text }) })"
const addTo = (store, text) => `${store}.apply(T.add(${store}.tasks, "${text}"))`
const one = T.add([], "one")

// Each test waits on a Quickshell of its own, so run a few at a time.
describe("the store", { concurrency: 4 }, () => {
  test("a missing file is an empty list", async t => {
    const file = path.join(folder(t), "later", "tasks.json")
    assert.deepEqual(await run(t, file, state), { ready: true, problem: "", texts: [] })
    assert.equal(fs.existsSync(path.dirname(file)), false)
  })

  test("apply saves, creating the folder", async t => {
    const file = path.join(folder(t), "later", "tasks.json")
    assert.deepEqual(await run(t, file, addTo("a", "one"), state), { ready: true, problem: "", texts: ["one"] })
    assert.equal(fs.readFileSync(file, "utf8"), T.serialize(one))
  })

  test("a damaged file is never overwritten", async t => {
    const file = path.join(folder(t), "tasks.json")
    fs.writeFileSync(file, "{oops")
    assert.deepEqual(await run(t, file, addTo("a", "one"), state), { ready: false, problem: "unreadable", texts: [] })
    assert.equal(fs.readFileSync(file, "utf8"), "{oops")
  })

  test("a file without read permission is never overwritten", async t => {
    const file = path.join(folder(t), "tasks.json")
    fs.writeFileSync(file, T.serialize(one))
    fs.chmodSync(file, 0o000)
    assert.deepEqual(await run(t, file, addTo("a", "two"), state), { ready: false, problem: "unreadable", texts: [] })
    fs.chmodSync(file, 0o600)
    assert.equal(fs.readFileSync(file, "utf8"), T.serialize(one))
  })

  test("a file damaged while it's open is never overwritten", async t => {
    const file = path.join(folder(t), "tasks.json")
    fs.writeFileSync(file, T.serialize(one))
    const damage = `Quickshell.execDetached(["sh", "-c", "printf '{oops' > '${file}'"])`
    const result = await run(t, file, damage, addTo("a", "two"), state)
    assert.equal(result.problem, "unreadable")
    assert.equal(fs.readFileSync(file, "utf8"), "{oops")
  })

  test("a repaired file loads again", async t => {
    const dir = folder(t), file = path.join(dir, "tasks.json"), good = path.join(dir, "good.json")
    fs.writeFileSync(file, "{oops")
    fs.writeFileSync(good, T.serialize(one))
    assert.deepEqual(await run(t, file, `Quickshell.execDetached(["cp", "${good}", "${file}"])`, "a.refresh()", state),
      { ready: true, problem: "", texts: ["one"] })
  })

  test("a failed save is reported and the change isn't made", async t => {
    const dir = folder(t), file = path.join(dir, "tasks.json")
    fs.writeFileSync(file, T.serialize(one))
    fs.chmodSync(dir, 0o555)
    const result = await run(t, file, `({ saved: ${addTo("a", "two")}, now: ${state} })`)
    fs.chmodSync(dir, 0o755)
    assert.deepEqual(result, { saved: false, now: { ready: true, problem: "unsaved", texts: ["one"] } })
  })

  test("a full disk is reported and the change isn't made", async t => {
    const dir = folder(t), file = path.join(dir, "tasks.json")
    const result = await run(t, file, { fullDisk: dir }, `({ saved: ${addTo("a", "two")}, now: ${state} })`)
    assert.deepEqual(result, { saved: false, now: { ready: true, problem: "unsaved", texts: ["one"] } })
  })

  test("the same change works once the folder can be written again", async t => {
    const dir = folder(t), file = path.join(dir, "tasks.json")
    fs.writeFileSync(file, T.serialize(one))
    fs.chmodSync(dir, 0o555)
    const result = await run(t, file, addTo("a", "two"), `Quickshell.execDetached(["chmod", "755", "${dir}"])`,
      "a.refresh()", addTo("a", "two"), state)
    assert.deepEqual(result, { ready: true, problem: "", texts: ["one", "two"] })
    assert.deepEqual(T.parse(fs.readFileSync(file, "utf8")).tasks.map(x => x.text), ["one", "two"])
  })

  test("a failed save on one monitor doesn't undo the other's later ones", async t => {
    const dir = folder(t), file = path.join(dir, "tasks.json")
    fs.writeFileSync(file, T.serialize(one))
    fs.chmodSync(dir, 0o555)
    await run(t, file, addTo("a", "lost"), `Quickshell.execDetached(["chmod", "755", "${dir}"])`,
      `(b.refresh(), ${addTo("b", "from b")})`, `(a.refresh(), ${addTo("a", "from a")})`)
    assert.deepEqual(T.parse(fs.readFileSync(file, "utf8")).tasks.map(x => x.text), ["one", "from b", "from a"])
  })

  test("two copies keep each other's changes", async t => {
    const file = path.join(folder(t), "later", "tasks.json")
    const result = await run(t, file, addTo("a", "one"), "b.refresh()", addTo("b", "two"), "a.refresh()", state)
    assert.deepEqual(result.texts, ["one", "two"])
    assert.deepEqual(T.parse(fs.readFileSync(file, "utf8")).tasks.map(x => x.text), ["one", "two"])
  })

  test("refresh has the new list as soon as it returns", async t => {
    const file = path.join(folder(t), "tasks.json")
    assert.deepEqual(await run(t, file, `(${addTo("a", "one")}, b.refresh(), ${addTo("b", "two")}, a.refresh(), ${state})`),
      { ready: true, problem: "", texts: ["one", "two"] })
  })
})
