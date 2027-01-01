import QtQuick
import QtQuick.Controls as Controls
import Quickshell
import qs.Commons
import qs.Commons as Commons
import qs.Ui
import "Tasks.js" as Tasks

// The bar icon and the list that opens from it. The left hand can do
// everything but type: see the keys in README.md.
Panel {
  id: root
  moduleName: "linuxtej.later"
  // `omarchy-shell shell toggle linuxtej.later` finds the panel through the
  // bar, which opens it on the focused monitor.
  manageIpc: false

  implicitWidth: button.implicitWidth
  implicitHeight: button.implicitHeight

  // Null until the panel first opens, which is when its content is built.
  readonly property Item content: panel.loadedContent

  property bool doneOpen: false
  readonly property var rows: Tasks.rows(store.tasks, doneOpen)
  // The highlighted row, or -1 while the add box has the keyboard.
  property int cursor: -1
  readonly property var current: cursor >= 0 && cursor < rows.length ? rows[cursor] : null
  // What's being edited: a task's "text" or "note", or "" for nothing. The task
  // is known by its id, because the list can change underneath an edit.
  property string editing: ""
  property int editingId: -1
  property string editText: ""

  onOpenedChanged: {
    if (opened) {
      store.refresh()
      doneOpen = false
      cursor = -1
      if (content) content.scrollToTop()
    } else {
      // Only Escape throws an edit away; a stray click elsewhere keeps it.
      saveEdit()
    }
  }

  onRowsChanged: {
    if (editing === "") return
    var at = rows.findIndex(function(row) { return row.id === editingId })
    if (at >= 0) { cursor = at; return }
    saveEdit()
    focusBox()
  }

  function focusBox() {
    cursor = -1
    if (!content) return
    if (store.ready) content.addField.forceActiveFocus()
    else content.listKeys.forceActiveFocus()
  }

  // Highlights the row nearest to `index`, or the add box if there are none.
  function focusRow(index) {
    if (index < 0 || rows.length === 0) { focusBox(); return }
    cursor = Math.min(index, rows.length - 1)
    if (!content) return
    content.listKeys.forceActiveFocus()
    content.pointerGate.reset()
    Qt.callLater(reveal)
  }

  function reveal() {
    if (content && cursor >= 0) content.reveal(cursor)
  }

  function addTask(text) {
    if (!store.apply(Tasks.add(store.tasks, text))) return
    content.addField.clear()
    Qt.callLater(function() { content.reveal(Tasks.activeCount(store.tasks) - 1) })
  }

  function activate() {
    if (!current) return
    var at = cursor
    if (current.kind === "done") doneOpen = !doneOpen
    else store.apply(Tasks.toggle(store.tasks, current.id))
    focusRow(at)
  }

  // All in one call, because a change to the list replaces the row that asked.
  function press(index, tick) {
    saveEdit()
    focusRow(index)
    if (tick) activate()
  }

  function removeCurrent() {
    if (!current || current.kind !== "task") return
    var at = cursor
    store.apply(Tasks.remove(store.tasks, current.id))
    focusRow(at)
  }

  function moveCurrent(delta) {
    if (!current || current.kind !== "task") return
    var id = current.id
    store.apply(Tasks.move(store.tasks, id, delta))
    focusRow(rows.findIndex(function(row) { return row.id === id }))
  }

  function startEdit(what) {
    if (!current || current.kind !== "task") return
    editText = what === "note" ? current.note : current.text
    editingId = current.id
    editing = what
    Qt.callLater(reveal)
  }

  // Words that can't be saved, because their task is gone or the file can't be
  // written, go to the add box rather than nowhere.
  function saveEdit() {
    if (editing === "") return
    var note = editing === "note"
    var task = store.tasks.find(function(task) { return task.id === editingId })
    editing = ""
    if (task && editText === (note ? task.note : task.text)) return
    if (task && store.apply(note ? Tasks.setNote(store.tasks, task.id, editText) : Tasks.rename(store.tasks, task.id, editText))) return
    var box = content.addField
    box.text = box.text === "" ? editText : box.text + " " + editText
  }

  function endEdit(save) {
    if (save) saveEdit()
    editing = ""
    focusRow(cursor)
  }

  Commons.Translations { id: strings; directory: Qt.resolvedUrl("i18n") }

  Store {
    id: store
    onReadyChanged: if (root.opened) root.focusBox()
  }

  BarIconButton {
    id: button
    anchors.fill: parent
    bar: root.bar
    text: "󰝖"
    tooltipText: strings.t("title")
    onPressed: root.toggle()
  }

  KeyboardPanel {
    id: panel
    anchorItem: button
    owner: root
    bar: root.bar
    open: root.opened
    focusTarget: root.content && store.ready ? root.content.addField : root.content
    contentWidth: panel.fittedContentWidth(Style.space(420))
    contentHeight: panel.fittedContentHeight(panel.loadedContentHeight, Style.space(560))

    content: PanelKeyCatcher {
      id: keys
      property alias addField: addField
      property alias pointerGate: pointerGate
      property alias listKeys: listKeys
      anchors.fill: parent
      implicitHeight: header.implicitHeight + (root.rows.length > 0 ? list.anchors.topMargin + listColumn.implicitHeight : 0)
      blocked: addField.activeFocus || root.editing !== ""

      // Scrolls just far enough to show all of a row.
      function reveal(index) {
        var item = repeater.itemAt(index)
        if (!item) return
        listColumn.forceLayout()
        var lowest = Math.max(0, listColumn.implicitHeight - list.height)
        var y = Math.max(item.y + item.height - list.height, Math.min(list.contentY, item.y))
        list.contentY = Math.max(0, Math.min(y, lowest))
      }

      function scrollToTop() { list.contentY = 0 }

      onMoveRequested: function(dx, dy) {
        if (dy === 0) return
        if (shiftHeld) root.moveCurrent(dy)
        else root.focusRow(root.cursor + dy)
      }
      onActivateRequested: root.activate()
      onDeleteRequested: root.removeCurrent()
      onTabRequested: root.focusBox()
      onCloseRequested: root.close()
      onTextKey: function(text) {
        if (text === "s") root.focusRow(root.cursor + 1)
        else if (text === "w") root.focusRow(root.cursor - 1)
        else if (text === "S") root.moveCurrent(1)
        else if (text === "W") root.moveCurrent(-1)
        else if (text === "e" || text === "E") root.startEdit("text")
        else if (text === "r" || text === "R") root.startEdit("note")
      }

      // Has the keyboard while the list does, and passes keys on to the catcher
      // around it, except that holding one down ticks or deletes only once.
      Item {
        id: listKeys
        property int held: 0
        onActiveFocusChanged: if (!activeFocus) held = 0
        Keys.onPressed: function(event) {
          var once = [Qt.Key_X, Qt.Key_Delete, Qt.Key_Space, Qt.Key_Return, Qt.Key_Enter].indexOf(event.key) >= 0
          event.accepted = once && (event.isAutoRepeat || event.key === held)
          if (once) held = event.key
        }
        Keys.onReleased: function(event) {
          event.accepted = false
          if (!event.isAutoRepeat && event.key === held) held = 0
        }
      }

      PointerMoveGate { id: pointerGate; referenceItem: keys }

      Column {
        id: header
        width: parent.width
        spacing: Style.space(10)

        Item {
          width: parent.width
          implicitHeight: title.implicitHeight

          Text {
            id: title
            textFormat: Text.PlainText
            text: strings.t("title")
            color: Commons.Color.popups.text
            font.family: Style.font.family
            font.pixelSize: Style.font.title
            font.bold: true
          }

          Text {
            anchors.right: parent.right
            anchors.baseline: title.baseline
            visible: store.ready
            textFormat: Text.PlainText
            text: Commons.I18n.formatNumber(Tasks.activeCount(store.tasks))
            color: Commons.Color.popups.text
            opacity: 0.6
            font.family: Style.font.family
            font.pixelSize: Style.font.body
          }
        }

        Text {
          width: parent.width
          visible: store.problem !== ""
          textFormat: Text.PlainText
          text: store.problem === "" ? "" : strings.t(store.problem).arg(store.path)
          wrapMode: Text.Wrap
          color: Commons.Color.urgent
          font.family: Style.font.family
          font.pixelSize: Style.font.body
        }

        TextField {
          id: addField
          width: parent.width
          enabled: store.ready
          foreground: Commons.Color.popups.text
          placeholderText: strings.t("add")
          onAccepted: root.addTask(text)
          onActiveFocusChanged: if (activeFocus) { root.saveEdit(); root.cursor = -1 }
          Keys.onEscapePressed: root.close()
          Keys.onTabPressed: root.focusRow(0)
          Keys.onDownPressed: root.focusRow(0)
        }
      }

      Flickable {
        id: list
        anchors { top: header.bottom; topMargin: Style.space(8); left: parent.left; right: parent.right; bottom: parent.bottom }
        contentWidth: width
        contentHeight: listColumn.implicitHeight
        clip: true
        boundsBehavior: Flickable.StopAtBounds
        flickableDirection: Flickable.VerticalFlick
        interactive: contentHeight > height
        Controls.ScrollBar.vertical: Controls.ScrollBar { policy: Controls.ScrollBar.AsNeeded }

        Column {
          id: listColumn
          width: list.width

          Repeater {
            id: repeater
            // Updates the rows that changed and leaves the others, so the list
            // doesn't lose its place when a task is ticked or moved.
            model: ScriptModel { values: root.rows; objectProp: "id" }

            TaskRow {
              required property int index
              required property var modelData
              width: listColumn.width
              row: modelData
              hasCursor: root.cursor === index
              editing: modelData.id === root.editingId ? root.editing : ""
              editText: root.editText
              doneLabel: strings.t("done")
              notePlaceholder: strings.t("note")

              // Never while typing: the next letters would be list commands.
              onPointed: function(item, mouse) {
                if (listKeys.activeFocus && pointerGate.moved(item, mouse) && root.cursor !== index) {
                  root.cursor = index
                }
              }
              onPressed: function(tick) { root.press(index, tick) }
              onEdited: function(text) { root.editText = text }
              onEditEnded: function(save) { root.endEdit(save) }
            }
          }
        }
      }
    }
  }
}
