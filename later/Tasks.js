.pragma library

// The list's rules, free of QML so `bin/test` can run them in node. A task is
// { id, text, note, done }. Every function returns a new list and leaves the
// one it was given alone.
//
// Open tasks are in the order the user gave them. Ticking or unticking moves
// a task to the end, so an unticked one lands at the bottom of the open tasks
// and the done ones are in the order they were finished.

function oneLine(text) {
  return String(text === undefined || text === null ? "" : text).replace(/\s+/g, " ").trim()
}

function onlyHas(object, keys) {
  return Object.keys(object).every(function(key) { return keys.indexOf(key) >= 0 })
}

function indexOf(tasks, id) {
  return tasks.findIndex(function(task) { return task.id === id })
}

function changed(tasks, id, change) {
  return tasks.map(function(task) { return task.id === id ? Object.assign({}, task, change) : task })
}

// Anything unexpected is refused rather than dropped, because the next save
// would write the list back without it.
function parse(raw) {
  var refused = { ok: false, tasks: [] }
  if (String(raw).trim() === "") return { ok: true, tasks: [] }

  var data
  try { data = JSON.parse(raw) } catch (e) { return refused }
  if (!data || data.version !== 1 || !Array.isArray(data.tasks)) return refused
  if (!onlyHas(data, ["version", "tasks"])) return refused

  var seen = {}
  var tasks = []
  for (var i = 0; i < data.tasks.length; i++) {
    var task = data.tasks[i]
    if (!task || !Number.isInteger(task.id) || seen[task.id]) return refused
    if (!onlyHas(task, ["id", "text", "note", "done"])) return refused
    if (typeof task.text !== "string" || oneLine(task.text) === "") return refused
    if (task.note !== undefined && typeof task.note !== "string") return refused
    if (task.done !== undefined && typeof task.done !== "boolean") return refused
    seen[task.id] = true
    tasks.push({ id: task.id, text: task.text, note: task.note || "", done: !!task.done })
  }
  return { ok: true, tasks: tasks }
}

function serialize(tasks) {
  return JSON.stringify({ version: 1, tasks: tasks }, null, 2) + "\n"
}

function add(tasks, text) {
  var line = oneLine(text)
  if (line === "") return tasks
  var id = tasks.reduce(function(highest, task) { return Math.max(highest, task.id) }, 0) + 1
  return tasks.concat([{ id: id, text: line, note: "", done: false }])
}

function rename(tasks, id, text) {
  var line = oneLine(text)
  return line === "" ? tasks : changed(tasks, id, { text: line })
}

function setNote(tasks, id, note) {
  return changed(tasks, id, { note: oneLine(note) })
}

function toggle(tasks, id) {
  var at = indexOf(tasks, id)
  if (at < 0) return tasks
  return remove(tasks, id).concat([Object.assign({}, tasks[at], { done: !tasks[at].done })])
}

function remove(tasks, id) {
  return tasks.filter(function(task) { return task.id !== id })
}

// Swaps an open task with the next open one in that direction, stepping over
// any done ones between them.
function move(tasks, id, delta) {
  var from = indexOf(tasks, id)
  if (from < 0 || tasks[from].done) return tasks
  var to = from + delta
  while (to >= 0 && to < tasks.length && tasks[to].done) to += delta
  if (to < 0 || to >= tasks.length) return tasks

  var next = tasks.slice()
  next[from] = tasks[to]
  next[to] = tasks[from]
  return next
}

function activeCount(tasks) {
  return tasks.filter(function(task) { return !task.done }).length
}

// What the panel shows, top to bottom: the open tasks, then a Done heading
// if there's anything under it, then the done tasks while it's expanded.
function rows(tasks, doneOpen) {
  function row(task) { return Object.assign({ kind: "task" }, task) }
  var finished = tasks.filter(function(task) { return task.done }).reverse()
  var shown = tasks.filter(function(task) { return !task.done }).map(row)
  if (finished.length > 0) shown.push({ kind: "done", count: finished.length, open: doneOpen })
  return doneOpen ? shown.concat(finished.map(row)) : shown
}
