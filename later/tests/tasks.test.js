const test = require("node:test")
const assert = require("node:assert/strict")
const T = require("./load-tasks.js")

const list = (...texts) => texts.reduce((t, x) => T.add(t, x), [])
const texts = t => t.map(x => x.text)
const open = t => T.rows(t, false).filter(r => r.kind === "task").map(r => r.text)

test("add appends a trimmed task", () => {
  assert.deepEqual(T.add([], "  Renew passport "), [{ id: 1, text: "Renew passport", note: "", done: false }])
  assert.deepEqual(texts(list("a", "b")), ["a", "b"])
})

test("add ignores blank text", () => assert.deepEqual(T.add([], "  \n "), []))

test("pasted line breaks become spaces", () => {
  assert.equal(T.add([], "a\r\n  b\tc")[0].text, "a b c")
  assert.equal(T.setNote(list("a"), 1, "x\ny")[0].note, "x y")
})

test("ids stay unique after a removal", () => {
  const t = T.add(T.remove(list("a", "b", "c"), 2), "d")
  assert.deepEqual(texts(t), ["a", "c", "d"])
  assert.equal(new Set(t.map(x => x.id)).size, 3)
})

test("rename keeps the old text when given none", () => {
  assert.equal(T.rename(list("a"), 1, "b")[0].text, "b")
  assert.equal(T.rename(list("a"), 1, " ")[0].text, "a")
})

test("an empty note clears it", () =>
  assert.equal(T.setNote(T.setNote(list("a"), 1, "n"), 1, "")[0].note, ""))

test("unticking returns a task to the bottom", () => {
  const t = T.toggle(T.toggle(list("a", "b", "c"), 1), 1)
  assert.deepEqual(T.rows(t, false).map(r => r.text), ["b", "c", "a"])
})

test("move reorders among open tasks and stops at the ends", () => {
  const t = T.toggle(list("a", "x", "b"), 2)
  assert.deepEqual(open(T.move(t, 3, -1)), ["b", "a"])
  assert.deepEqual(open(T.move(t, 1, 1)), ["b", "a"])
  assert.deepEqual(open(T.move(t, 1, -1)), ["a", "b"])
  assert.deepEqual(open(T.move(t, 3, 1)), ["a", "b"])
})

test("a done task doesn't move", () => {
  const t = T.toggle(T.toggle(list("a", "b"), 1), 2)
  assert.deepEqual(T.move(t, 1, 1), t)
})

test("rows put Done last, collapsed, newest first when open", () => {
  const t = T.toggle(T.toggle(list("a", "b", "c"), 1), 2)
  assert.deepEqual(T.rows(t, false).slice(1), [{ kind: "done", count: 2, open: false }])
  assert.deepEqual(T.rows(t, true).slice(2).map(r => r.text), ["b", "a"])
  assert.equal(T.rows(list("a"), true).length, 1)
  assert.equal(T.activeCount(t), 1)
})

test("a list survives saving and loading", () => {
  const t = T.toggle(T.setNote(list("a", "<b>é</b>"), 2, "n"), 1)
  assert.deepEqual(T.parse(T.serialize(t)), { ok: true, tasks: t })
})

test("a missing note or done is filled in", () =>
  assert.deepEqual(T.parse('{"version":1,"tasks":[{"id":4,"text":"a"}]}'),
    { ok: true, tasks: [{ id: 4, text: "a", note: "", done: false }] }))

test("line breaks written by hand are left as they are", () => {
  const raw = T.serialize([{ id: 1, text: "a", note: "x\n\ny", done: false }])
  assert.equal(T.serialize(T.parse(raw).tasks), raw)
})

test("an empty file is an empty list", () => assert.deepEqual(T.parse(" \n"), { ok: true, tasks: [] }))

test("anything Later doesn't understand is refused", () => {
  for (const raw of ["{", "[]", "null", '{"version":2,"tasks":[]}', '{"version":1}',
    '{"version":1,"tasks":[{"id":1}]}', '{"version":1,"tasks":[{"id":1,"text":" "}]}',
    '{"version":1,"tasks":[{"id":"1","text":"a"}]}', '{"version":1,"tasks":[{"id":1,"text":"a","note":{"b":1}}]}',
    '{"version":1,"tasks":[{"id":1,"text":"a","done":"yes"}]}', '{"version":1,"tasks":[null]}',
    '{"version":1,"tasks":[{"id":1,"text":"a"},{"id":1,"text":"b"}]}',
    '{"version":1,"tasks":[{"id":1,"text":"a","due":"2027-02-01"}]}', '{"version":1,"tasks":[],"owner":"me"}'])
    assert.equal(T.parse(raw).ok, false, raw)
})

test("changes leave the input alone", () => {
  const t = list("a", "b"), before = JSON.stringify(t)
  T.toggle(t, 1); T.move(t, 1, 1); T.rename(t, 1, "z"); T.setNote(t, 1, "n"); T.remove(t, 1)
  assert.equal(JSON.stringify(t), before)
})
