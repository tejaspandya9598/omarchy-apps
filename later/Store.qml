import QtQuick
import Quickshell
import Quickshell.Io
import "Tasks.js" as Tasks

// The list and the file it lives in. Every monitor's bar has a copy of its
// own, so `tasks` is always what the file holds: a change that can't be saved
// isn't made, and no copy is left holding a list the others don't have. Reads
// and saves finish before they return, as the file is small.
Item {
  id: root

  readonly property string path: Quickshell.env("LATER_TASKS")
    || (Quickshell.env("XDG_DATA_HOME") || Quickshell.env("HOME") + "/.local/share") + "/later/tasks.json"

  property var tasks: []
  // False until the file has been read, and while it can't be, so that
  // nothing is ever saved over a file whose contents aren't in `tasks`.
  property bool ready: false
  // "unreadable": the file is there but can't be read or understood.
  // "unsaved": the last change couldn't be saved, so it wasn't made.
  property string problem: ""

  // Saves a changed list, and says whether that worked. FileView reports a
  // save on a full disk as done, so only what can be read back counts.
  function apply(next) {
    if (!ready) return false
    var wanted = Tasks.serialize(next)
    if (wanted === Tasks.serialize(tasks)) return true
    file.setText(wanted)
    refresh()
    var saved = ready && file.text() === wanted
    if (ready) problem = saved ? "" : "unsaved"
    return saved
  }

  function refresh() {
    file.reload()
    file.waitForJob()
  }

  function load(raw) {
    var parsed = Tasks.parse(raw)
    if (!parsed.ok) { refuse(); return }
    if (!ready || Tasks.serialize(parsed.tasks) !== Tasks.serialize(tasks)) tasks = parsed.tasks
    ready = true
    if (problem === "unreadable") problem = ""
  }

  function refuse() {
    tasks = []
    ready = false
    problem = "unreadable"
  }

  FileView {
    id: file
    path: root.path
    atomicWrites: true
    blockWrites: true
    watchChanges: true
    printErrors: false
    onLoaded: root.load(text())
    onLoadFailed: function(error) {
      if (error === FileViewError.FileNotFound) root.load("")
      else root.refuse()
    }
    onFileChanged: root.refresh()
  }
}
