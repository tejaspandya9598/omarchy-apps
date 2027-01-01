import QtQuick
import QtTest
import Quickshell
import qs.Commons

// Opens the plugin's Panel.qml in an offscreen window and plays the steps in
// $LATER_STEPS at it, then prints what the panel looks like.
//   ["type", "words"]  ["key", "Return", "shift"]  ["hold", "X"]  ["click", x, y]
//   ["point", x, y]  ["toggle"]  ["shot", "file.png"]  ["write", "text"]  ["wait"]
ShellRoot {
  id: root
  property var panel
  property var steps: JSON.parse(Quickshell.env("LATER_STEPS"))

  function play(step) {
    var modifier = step[2] === "shift" ? Qt.ShiftModifier : Qt.NoModifier
    if (step[0] === "type")
      for (var i = 0; i < step[1].length; i++) input.keyClickChar(step[1][i], Qt.NoModifier, -1)
    else if (step[0] === "key") input.keyClick(Qt["Key_" + step[1]], modifier, -1)
    else if (step[0] === "hold") {
      for (var n = 0; n < 5; n++) input.keyPress(Qt["Key_" + step[1]], Qt.NoModifier, -1)
      input.keyRelease(Qt["Key_" + step[1]], Qt.NoModifier, -1)
    }
    else if (step[0] === "click") input.mouseClick(host, step[1], step[2], Qt.LeftButton, Qt.NoModifier, -1)
    else if (step[0] === "point") input.mouseMove(host, step[1], step[2], -1, Qt.NoButton, Qt.NoModifier)
    else if (step[0] === "toggle") panel.toggle()
    else if (step[0] === "shot") host.grabToImage(function(image) { image.saveToFile(step[1]) })
    else if (step[0] === "write") Quickshell.execDetached(["sh", "-c", 'printf %s "$1" > "$2"', "sh", step[1], Quickshell.env("LATER_TASKS")])
  }

  // Whether all of the highlighted row shows in the list it scrolls in.
  function inView(item, list) {
    if (item.hasCursor === true && item.row) {
      var y = item.mapToItem(list, 0, 0).y
      return y >= -0.5 && y + item.height <= list.height + 0.5
    }
    for (var i = 0; i < item.children.length; i++) {
      var found = inView(item.children[i], item.contentY !== undefined ? item : list)
      if (found !== undefined) return found
    }
    return undefined
  }

  // Every piece of text on show in the panel, with the format it's drawn in.
  function words(item, found) {
    if (!item.visible) return found
    if (item.textFormat !== undefined && item.text) found[item.text] = item.textFormat === Text.PlainText ? "plain" : "rich"
    for (var i = 0; i < item.children.length; i++) words(item.children[i], found)
    return found
  }

  function drawnRows(item) {
    if (item.row) return [item]
    return Array.prototype.concat.apply([], Array.from(item.children).map(drawnRows))
  }

  function scrolled(item) {
    if (item.contentY !== undefined) return item.contentY
    for (var i = 0; i < item.children.length; i++) {
      var found = scrolled(item.children[i])
      if (found !== undefined) return found
    }
    return undefined
  }

  function report() {
    var content = panel.content
    console.log("RESULT " + JSON.stringify({
      opened: panel.opened,
      cursor: panel.cursor,
      editing: panel.editing,
      box: content ? content.addField.text : "",
      typing: !!content && content.addField.activeFocus,
      listening: !!content && !content.addField.activeFocus && panel.editing === "" && content.listKeys.activeFocus,
      rows: drawnRows(host).sort(function(a, b) { return a.y - b.y }).map(function(item) {
        return item.row.kind === "done" ? "Done " + item.row.count : item.row.text
      }),
      scrolled: scrolled(host),
      words: content ? words(content, {}) : {},
      inView: inView(host, null)
    }))
  }

  FloatingWindow {
    implicitWidth: 480
    implicitHeight: 640
    color: "#000"
    Item { id: host; anchors.fill: parent; TestEvent { id: input } }
  }

  Timer {
    interval: 60
    running: true
    repeat: true
    onTriggered: {
      if (!root.panel) {
        var component = Qt.createComponent(Quickshell.env("LATER_PANEL"))
        if (component.status !== Component.Ready) {
          console.log("RESULT " + JSON.stringify({ failed: component.errorString() }))
          Qt.quit()
          return
        }
        root.panel = component.createObject(host, { width: 27, height: 26, x: 440 })
      } else if (root.steps.length > 0) root.play(root.steps.shift())
      else { root.report(); Qt.quit() }
    }
  }
}
