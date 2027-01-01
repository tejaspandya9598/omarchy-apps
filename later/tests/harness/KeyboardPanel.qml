import QtQuick
import qs.Commons
import qs.Commons as Commons

// Stands in for the shell's KeyboardPanel, which needs a compositor. The same
// properties, drawn as a card inside the test's window.
Rectangle {
  id: root

  property Item anchorItem
  property QtObject bar
  property var owner
  property bool open: false
  property Item focusTarget: null
  property int contentWidth: 0
  property int contentHeight: 0
  property Component content: null
  property bool contentRequested: false
  readonly property Item loadedContent: loader.item
  readonly property real loadedContentHeight: loader.item ? loader.item.implicitHeight : 0
  readonly property int inset: Style.spacing.popupPadding

  function fittedContentWidth(width) { return width }
  function fittedContentHeight(height, cap) { return Math.min(height + inset * 2, cap) }

  parent: owner.parent
  visible: open
  width: contentWidth
  height: contentHeight
  color: Commons.Color.popups.background

  onOpenChanged: {
    if (!open) return
    contentRequested = true
    Qt.callLater(function() { if (root.open && root.focusTarget) root.focusTarget.forceActiveFocus() })
  }

  Loader {
    id: loader
    focus: true
    anchors { fill: parent; margins: root.inset }
    active: root.contentRequested
    sourceComponent: root.content
  }
}
