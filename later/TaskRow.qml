import QtQuick
import qs.Commons
import qs.Commons as Commons
import qs.Ui

// One line of the list: a task, or the heading the done tasks fold under.
// The panel owns all the state; this draws it and says what was asked for.
CursorSurface {
  id: root

  // A row from Tasks.rows().
  property var row
  // "text" or "note" while that's being edited here.
  property string editing: ""
  property string editText: ""
  property string doneLabel: ""
  property string notePlaceholder: ""

  readonly property bool heading: row.kind === "done"
  readonly property bool hasNote: !heading && row.note !== ""
  readonly property color ink: Commons.Color.popups.text

  signal pointed(Item item, var mouse)
  // `tick` when the press was on the checkbox, or anywhere on the heading.
  signal pressed(bool tick)
  signal edited(string text)
  signal editEnded(bool save)

  foreground: ink
  implicitHeight: body.implicitHeight + Style.space(6) * 2

  component Words: Text {
    textFormat: Text.PlainText
    color: root.ink
    font.family: Style.font.family
    font.pixelSize: Style.font.body
  }

  component Editor: TextField {
    foreground: root.ink
    verticalPadding: Style.space(3)
    Component.onCompleted: {
      text = root.editText
      forceActiveFocus()
    }
    onTextEdited: root.edited(text)
    onAccepted: root.editEnded(true)
    Keys.onEscapePressed: root.editEnded(false)
  }

  MouseArea {
    id: mouse
    anchors.fill: parent
    hoverEnabled: true
    onPositionChanged: function(event) { root.pointed(mouse, event) }
    onClicked: function(event) { root.pressed(root.heading || event.x < body.x) }
  }

  Words {
    id: mark
    x: Style.space(8)
    // Beside the first line of a task that wraps.
    y: body.y + ((textEditor.active ? firstLine.height : words.height / words.lineCount) - height) / 2
    width: Style.font.icon
    horizontalAlignment: Text.AlignHCenter
    text: root.heading ? (root.row.open ? "󰅀" : "󰅂") : (root.row.done ? "󰄵" : "󰄱")
    opacity: root.heading || root.row.done ? 0.6 : 1
    font.pixelSize: Style.font.icon
  }

  Column {
    id: body
    anchors { left: mark.right; leftMargin: Style.space(8); right: noteMark.left; rightMargin: Style.space(8); verticalCenter: parent.verticalCenter }
    spacing: Style.space(3)

    Item {
      id: firstLine
      width: parent.width
      implicitHeight: textEditor.active ? textEditor.implicitHeight : words.implicitHeight

      Words {
        id: words
        width: parent.width
        visible: !textEditor.active
        text: root.heading ? root.doneLabel.arg(Commons.I18n.formatNumber(root.row.count)) : root.row.text
        opacity: root.heading || root.row.done ? 0.6 : 1
        wrapMode: root.hasCursor ? Text.Wrap : Text.NoWrap
        elide: root.hasCursor ? Text.ElideNone : Text.ElideRight
      }

      Loader {
        id: textEditor
        width: parent.width
        active: root.editing === "text"
        sourceComponent: Editor {}
      }
    }

    Words {
      width: parent.width
      visible: root.hasNote && root.hasCursor && !noteEditor.active
      text: root.hasNote ? root.row.note : ""
      opacity: 0.7
      wrapMode: Text.Wrap
      font.pixelSize: Style.font.bodySmall
    }

    Loader {
      id: noteEditor
      width: parent.width
      visible: active
      active: root.editing === "note"
      sourceComponent: Editor { placeholderText: root.notePlaceholder }
    }
  }

  Words {
    id: noteMark
    anchors { right: parent.right; rightMargin: Style.space(8) }
    y: mark.y
    width: implicitWidth
    text: root.hasNote ? "󰦨" : ""
    opacity: 0.6
  }
}
