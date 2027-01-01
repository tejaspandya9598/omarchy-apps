import QtQuick
import Quickshell
import Quickshell.Io
import qs.Commons
import qs.Ui
import "Status.js" as Status

// The time on a Tock that's hidden. Takes no room the rest of the time.
BarWidget {
  id: root
  moduleName: "linuxtej.tock"

  property var status: null
  property string label: ""

  visible: label !== ""
  implicitWidth: visible ? button.implicitWidth : 0
  implicitHeight: button.implicitHeight

  onStatusChanged: update()

  // Wakes when the shown second changes, and only while there's one to change.
  function update() {
    var now = Date.now()
    var running = status !== null && status.state === "running"
    label = Status.label(status, now)
    if (running) tick.interval = Math.max(20, Status.untilNext(status, now) + 5)
    tick.running = false
    if (running) tick.start()
  }

  Timer {
    id: tick
    property int ticks: 0
    onTriggered: {
      if (++ticks % 10 === 0) owner.reload()
      root.update()
    }
  }

  FileView {
    id: file
    path: (Quickshell.env("TOCK_RUNTIME") || Quickshell.env("XDG_RUNTIME_DIR")) + "/tock.json"
    watchChanges: true
    printErrors: false
    onFileChanged: reload()
    onLoaded: root.status = Status.parse(text())
    onLoadFailed: root.status = null
  }

  // A Tock that crashed leaves its file behind, so look whether it's alive.
  FileView {
    id: owner
    path: root.status ? "/proc/" + root.status.pid + "/comm" : ""
    printErrors: false
    onLoadFailed: if (path !== "") root.status = null
  }

  Translations { id: strings; directory: Qt.resolvedUrl("i18n") }

  WidgetButton {
    id: button
    anchors.fill: parent
    bar: root.bar
    text: root.label
    dimmed: root.status !== null && root.status.state === "paused"
    active: root.status !== null && root.status.state === "finished"
    tooltipText: strings.t("open")
    onPressed: if (root.bar) root.bar.run("tock --drop")
  }
}
