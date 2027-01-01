const { describe, test } = require("node:test")
const assert = require("node:assert/strict")
const fs = require("node:fs")
const path = require("node:path")
const T = require("./load-tasks.js")
const { folder, quickshell } = require("./helpers.js")

const shell = path.join(process.env.OMARCHY_PATH || "/usr/share/omarchy", "shell")
const harness = path.join(__dirname, "harness")
const plugin = path.join(__dirname, "..")

// Omarchy's shell kit with the test's shell.qml and KeyboardPanel in place of
// its own, so the panel's real keys and drawing run without a compositor.
function config(t) {
  const dir = folder(t)
  for (const name of fs.readdirSync(shell))
    if (name !== "shell.qml" && name !== "Ui") fs.symlinkSync(path.join(shell, name), path.join(dir, name))
  fs.mkdirSync(path.join(dir, "Ui"))
  for (const name of fs.readdirSync(path.join(shell, "Ui")))
    if (name !== "KeyboardPanel.qml") fs.symlinkSync(path.join(shell, "Ui", name), path.join(dir, "Ui", name))
  fs.copyFileSync(path.join(harness, "KeyboardPanel.qml"), path.join(dir, "Ui", "KeyboardPanel.qml"))
  fs.copyFileSync(path.join(harness, "shell.qml"), path.join(dir, "shell.qml"))
  return dir
}

const key = (name, modifier) => ["key", name, modifier]
const type = words => ["type", words]
const toggle = ["toggle"]
// Where the first task is drawn.
const firstRow = 97
const list = (...texts) => texts.reduce((tasks, text) => T.add(tasks, text), [])

// Opens the panel on `tasks` (a list, a file's raw text, or { fullDisk: true }
// for the list "one" on a full disk), plays the steps,
// and returns what it shows, with the saved list as `saved`.
async function play(t, tasks, ...steps) {
  const dir = folder(t), file = path.join(dir, "tasks.json")
  const fullDisk = tasks.fullDisk ? dir : undefined
  if (typeof tasks === "string") fs.writeFileSync(file, tasks)
  else if (tasks.length > 0) fs.writeFileSync(file, T.serialize(tasks))
  const { result, output } = await quickshell(config(t), {
    LATER_TASKS: file, LATER_PANEL: "file://" + path.join(plugin, "Panel.qml"),
    LATER_STEPS: JSON.stringify([toggle, ["wait"], ...steps, ["wait"], ["wait"]])
  }, { fullDisk })
  const complaints = output.split("\n").filter(l => /WARN|ERROR/.test(l) && /(Panel|TaskRow|Store)\.qml|Tasks\.js/.test(l)
    && !(fullDisk && /Atomic commit failed/.test(l)))
  assert.deepEqual(complaints, [])
  result.raw = fs.existsSync(file) ? fs.readFileSync(file, "utf8") : ""
  result.saved = T.parse(result.raw).tasks
  return result
}

const texts = result => result.saved.map(task => task.text)

describe("the panel", { concurrency: 4 }, () => {
  test("opens with the cursor in the add box", async t => {
    const r = await play(t, list("a"))
    assert.deepEqual([r.opened, r.typing, r.cursor], [true, true, -1])
  })

  test("Enter adds a task and keeps the box ready for another", async t => {
    const r = await play(t, [], type("one"), key("Return"), type("two"), key("Return"))
    assert.deepEqual(r.rows, ["one", "two"])
    assert.deepEqual(texts(r), ["one", "two"])
    assert.deepEqual([r.box, r.typing], ["", true])
  })

  test("Tab switches between the box and the list", async t => {
    const there = await play(t, list("a", "b"), key("Tab"))
    assert.deepEqual([there.cursor, there.listening], [0, true])
    const back = await play(t, list("a", "b"), key("Tab"), key("Tab"))
    assert.deepEqual([back.cursor, back.typing], [-1, true])
  })

  test("Tab stays in the box when the list is empty", async t => {
    const r = await play(t, [], key("Tab"), type("a"))
    assert.deepEqual([r.typing, r.box], [true, "a"])
  })

  test("s and w, or the arrows, move the highlight", async t => {
    assert.equal((await play(t, list("a", "b", "c"), key("Tab"), type("ssw"))).cursor, 1)
    assert.equal((await play(t, list("a", "b", "c"), key("Down"), key("Down"), key("Down"), key("Up"))).cursor, 1)
    assert.equal((await play(t, list("a", "b"), key("Tab"), type("ssss"))).cursor, 1)
  })

  test("w from the first task goes back to the box", async t => {
    const r = await play(t, list("a"), key("Tab"), type("w"), type("new"))
    assert.deepEqual([r.cursor, r.box], [-1, "new"])
  })

  test("Shift moves the task and the highlight follows", async t => {
    const down = await play(t, list("a", "b", "c"), key("Tab"), type("S"))
    assert.deepEqual([texts(down), down.cursor], [["b", "a", "c"], 1])
    const up = await play(t, list("a", "b", "c"), key("Tab"), type("ssW"))
    assert.deepEqual([texts(up), up.cursor], [["a", "c", "b"], 1])
    const arrows = await play(t, list("a", "b", "c"), key("Tab"), key("Down", "shift"), key("Down", "shift"), key("Up", "shift"))
    assert.deepEqual([texts(arrows), arrows.cursor], [["b", "a", "c"], 1])
  })

  test("Space ticks a task and the highlight stays put", async t => {
    const r = await play(t, list("a", "b", "c"), key("Tab"), key("Space"))
    assert.deepEqual([r.rows, r.cursor, r.listening], [["b", "c", "Done 1"], 0, true])
    assert.equal(r.saved.find(task => task.text === "a").done, true)
  })

  test("Done opens, and unticking there brings a task back", async t => {
    const r = await play(t, T.toggle(list("a", "b"), 1), key("Tab"), type("s"), key("Return"), type("s"), key("Return"))
    assert.deepEqual(r.rows, ["b", "a"])
  })

  test("Done is folded again the next time it opens", async t => {
    const r = await play(t, T.toggle(list("a", "b"), 1), key("Tab"), type("s"), key("Space"), toggle, toggle)
    assert.deepEqual(r.rows, ["b", "Done 1"])
  })

  test("x and Delete remove a task, and the last one leads back to the box", async t => {
    const r = await play(t, list("a", "b", "c"), key("Tab"), type("x"), key("Delete"))
    assert.deepEqual([r.rows, r.cursor], [["c"], 0])
    const none = await play(t, list("a"), key("Tab"), type("x"), type("new"))
    assert.deepEqual([none.rows, none.box], [[], "new"])
  })

  test("x on the Done heading removes nothing", async t => {
    const r = await play(t, T.toggle(list("a"), 1), key("Tab"), type("xSer"))
    assert.deepEqual([r.rows, r.editing], [["Done 1"], ""])
  })

  test("e renames", async t => {
    const r = await play(t, list("a", "b"), key("Tab"), type("s"), type("e"), type(" swell"), key("Return"))
    assert.deepEqual([texts(r), r.cursor, r.editing, r.listening], [["a", "b swell"], 1, "", true])
  })

  test("r adds a note", async t => {
    const r = await play(t, list("a"), key("Tab"), type("r"), type("was asleep"), key("Return"))
    assert.deepEqual([r.saved[0].note, r.listening], ["was asleep", true])
  })

  test("Escape cancels an edit and leaves the panel open", async t => {
    const r = await play(t, list("a"), key("Tab"), type("e"), type("junk"), key("Escape"))
    assert.deepEqual([texts(r), r.editing, r.opened, r.listening], [["a"], "", true, true])
  })

  test("Escape closes the panel from the box and from the list", async t => {
    assert.equal((await play(t, list("a"), key("Escape"))).opened, false)
    assert.equal((await play(t, list("a"), key("Tab"), key("Escape"))).opened, false)
  })

  test("closing keeps a half-typed task for next time", async t => {
    const r = await play(t, list("a"), type("half"), toggle, toggle)
    assert.deepEqual([r.box, r.typing, r.rows], ["half", true, ["a"]])
  })

  test("closing saves an open note or rename", async t => {
    const note = await play(t, list("a"), key("Tab"), type("r"), type("half"), toggle)
    assert.equal(note.saved[0].note, "half")
    const name = await play(t, list("a"), key("Tab"), type("e"), type("bc"), toggle, toggle)
    assert.deepEqual([name.rows, name.editing], [["abc"], ""])
  })

  test("clicking a checkbox ticks it, and clicking the words only highlights", async t => {
    assert.deepEqual((await play(t, list("a", "b"), ["click", 28, firstRow])).rows, ["b", "Done 1"])
    const words = await play(t, list("a", "b"), ["click", 200, firstRow])
    assert.deepEqual([words.rows, words.cursor], [["a", "b"], 0])
  })

  test("clicking another task saves the edit in progress", async t => {
    const r = await play(t, list("a", "b"), key("Tab"), type("s"), type("e"), type("c"), ["click", 200, firstRow])
    assert.deepEqual([texts(r), r.cursor, r.editing], [["a", "bc"], 0, ""])
  })

  test("a long list scrolls to keep the highlight in view", async t => {
    const many = list(...Array.from({ length: 40 }, (_, i) => "task " + i))
    const down = await play(t, many, key("Tab"), type("s".repeat(30)))
    assert.deepEqual([down.cursor, down.inView], [30, true])
    const ticked = await play(t, many, key("Tab"), type("s".repeat(30)), key("Space"))
    assert.deepEqual([ticked.cursor, ticked.inView, ticked.scrolled], [30, true, down.scrolled])
    const up = await play(t, many, key("Tab"), type("s".repeat(39)), type("w".repeat(30)))
    assert.deepEqual([up.cursor, up.inView], [9, true])
  })

  test("a damaged file can't be typed over, and Escape still closes", async t => {
    const r = await play(t, "{oops", type("a"), key("Return"))
    assert.deepEqual([r.raw, r.rows, r.box], ["{oops", [], ""])
    assert.equal((await play(t, "{oops", key("Escape"))).opened, false)
  })

  test("moving the mouse over the list leaves the keyboard in the box", async t => {
    const r = await play(t, list("a", "b"), type("Fix e"), ["point", 200, firstRow], ["point", 210, firstRow + 4], type("xhaust"))
    assert.deepEqual([r.rows, r.box, r.typing, r.cursor], [["a", "b"], "Fix exhaust", true, -1])
  })

  test("a pointer that moved while the panel was closed doesn't take the keyboard", async t => {
    const r = await play(t, list("a", "b", "c"), ["click", 28, firstRow], toggle, ["point", 200, firstRow + 28], toggle,
      ["point", 200, firstRow + 29], type("fix exhaust"))
    assert.deepEqual([r.rows, r.box], [["b", "c", "Done 1"], "fix exhaust"])
  })

  test("pointing highlights once the list has the keyboard", async t => {
    const r = await play(t, list("a", "b", "c"), key("Tab"), ["point", 200, firstRow], ["point", 200, firstRow + 28], type("x"))
    assert.deepEqual(r.rows, ["a", "c"])
  })

  test("holding x or Space acts once", async t => {
    const many = list("a", "b", "c", "d", "e", "f", "g")
    assert.equal((await play(t, many, key("Tab"), ["hold", "X"])).rows.length, 6)
    assert.deepEqual((await play(t, many, key("Tab"), ["hold", "Space"])).rows.at(-1), "Done 1")
    assert.equal((await play(t, many, key("Tab"), type("x"), type("x"))).rows.length, 5)
  })

  test("holding s keeps going", async t => {
    assert.equal((await play(t, list("a", "b", "c", "d", "e", "f", "g"), key("Tab"), ["hold", "S"])).cursor, 5)
  })

  const rewrite = tasks => ["write", typeof tasks === "string" ? tasks : T.serialize(tasks)]
  const settle = [["wait"], ["wait"], ["wait"], ["wait"]]

  test("an edit stays with its task when the list changes underneath it", async t => {
    const tasks = list("a", "b", "c")
    const r = await play(t, tasks, key("Tab"), type("s"), type("e"), type("Z"), rewrite(T.remove(tasks, 1)), ...settle, key("Return"))
    assert.deepEqual([texts(r), r.cursor], [["bZ", "c"], 0])
  })

  test("an edit whose task is gone ends up in the box", async t => {
    const tasks = list("a", "b", "c")
    const r = await play(t, tasks, key("Tab"), type("s"), type("e"), type("Z"), rewrite(T.remove(tasks, 2)), ...settle)
    assert.deepEqual([texts(r), r.editing, r.box, r.typing], [["a", "c"], "", "bZ", true])
  })

  test("an edit isn't stuck when the file is damaged underneath it", async t => {
    const r = await play(t, list("a", "b"), key("Tab"), type("s"), type("e"), type("Z"), rewrite("{oops"), ...settle, key("Escape"))
    assert.deepEqual([r.raw, r.editing, r.box, r.opened], ["{oops", "", "bZ", false])
  })

  test("a task that can't be saved stays in the box, with a warning", async t => {
    const r = await play(t, { fullDisk: true }, type("two"), key("Return"))
    assert.deepEqual([r.rows, r.box], [["one"], "two"])
    assert.ok(Object.keys(r.words).some(words => words.startsWith("Couldn't save")))
  })

  test("a note that can't be saved on closing goes to the box", async t => {
    const r = await play(t, { fullDisk: true }, key("Tab"), type("r"), type("words"), toggle, toggle)
    assert.deepEqual([r.rows, r.box, r.editing], [["one"], "words", ""])
  })

  test("a new task is scrolled into view, and the list opens at the top", async t => {
    const many = list(...Array.from({ length: 40 }, (_, i) => "task " + i))
    assert.ok((await play(t, many, type("new"), key("Return"))).scrolled > 600)
    assert.equal((await play(t, many, type("new"), key("Return"), toggle, toggle)).scrolled, 0)
  })

  test("task text and notes are shown as they were typed", async t => {
    const r = await play(t, T.setNote(list("<b>hi</b>"), 1, "<img src=x>"), key("Tab"))
    assert.deepEqual([r.words["<b>hi</b>"], r.words["<img src=x>"]], ["plain", "plain"])
  })

  test("a damaged file is reported", async t => {
    const r = await play(t, "{oops")
    assert.ok(Object.keys(r.words).some(words => words.startsWith("Can't read")))
  })
})
