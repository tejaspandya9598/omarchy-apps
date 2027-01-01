import QtQuick
import QtQuick.Controls

// The to-do list above the timer: three columns of tasks that grow a row at a
// time and scroll once they reach maxHeight. Main.qml owns the keys and calls
// the functions here; this file owns what the list looks like.
Item {
    id: root
    objectName: "taskGrid"

    // The highlighted task while the keys belong to the list, or -1 while
    // they belong to the timer.
    property int current: -1
    // A task's text is being typed: a new one (editRow -1) or a rename.
    property bool editing: false
    property int editRow: -1

    property real maxHeight: 200
    property int fontSize: 18

    readonly property int columns: 3
    readonly property real rowHeight: Math.round(fontSize * 2.2)
    readonly property int cells: tasks.count + (editing && editRow < 0 ? 1 : 0)
    readonly property bool hasError: tasks.readError || tasks.saveError

    implicitHeight: (cells > 0 ? flick.height : 0) + (hasError ? error.implicitHeight + 8 : 0)

    // Tab from the timer.
    function enter() {
        if (tasks.count > 0)
            current = 0
    }
    function leave() { current = -1 }
    // Arrows in the list: stays put rather than wrapping past either end.
    function move(delta) {
        const next = current + delta
        if (next >= 0 && next < tasks.count)
            current = next
    }
    function startAdding() {
        editRow = -1
        editing = true
    }
    function startRenaming() {
        if (current < 0)
            return
        editRow = current
        editing = true
    }
    function finish(text) {
        if (editRow < 0)
            tasks.add(text)
        else
            tasks.rename(editRow, text)
        editing = false
    }
    function cancel() { editing = false }
    function toggleCurrent() { tasks.toggle(current) }
    function removeCurrent() {
        tasks.remove(current)
        current = Math.min(current, tasks.count - 1)
    }

    // Keeps the highlighted task, or the one being typed, in view.
    function reveal(index) {
        const top = Math.floor(index / columns) * rowHeight
        if (top < flick.contentY)
            flick.contentY = top
        else if (top + rowHeight > flick.contentY + flick.height)
            flick.contentY = top + rowHeight - flick.height
    }
    onCurrentChanged: if (current >= 0) reveal(current)
    onCellsChanged: if (editing && editRow < 0) Qt.callLater(reveal, cells - 1)

    component Editor: TextInput {
        id: input
        // The text it starts with: a rename starts from the task's text.
        property string initial
        color: "#ececec"
        font.pixelSize: root.fontSize
        verticalAlignment: TextInput.AlignVCenter
        clip: true
        selectByMouse: true
        selectionColor: theme.accent
        selectedTextColor: theme.accentForeground
        activeFocusOnTab: false
        Component.onCompleted: {
            text = initial
            cursorPosition = text.length
            forceActiveFocus()
        }
        onAccepted: root.finish(text)
        Keys.onEscapePressed: root.cancel()

        Text {
            anchors.verticalCenter: parent.verticalCenter
            visible: !input.text
            text: qsTr("New task")
            color: "#55555c"
            font.pixelSize: root.fontSize
        }
    }

    // A box in the accent colour, filled and ticked when the task is done.
    component Box: Rectangle {
        property bool checked: false
        width: Math.round(root.fontSize * 0.95)
        height: width
        radius: Math.min(3, theme.radius)
        color: checked ? theme.accent : "transparent"
        border.color: theme.accent
        border.width: 2

        Text {
            anchors.centerIn: parent
            visible: parent.checked
            text: "✓"
            color: theme.accentForeground
            font.pixelSize: parent.width * 0.8
            font.bold: true
        }
    }

    Flickable {
        id: flick
        width: parent.width
        height: Math.min(grid.height, root.maxHeight)
        visible: root.cells > 0
        contentHeight: grid.height
        clip: true
        interactive: contentHeight > height
        boundsBehavior: Flickable.StopAtBounds

        Grid {
            id: grid
            width: flick.width
            columns: root.columns

            Repeater {
                model: tasks
                delegate: Item {
                    id: cell
                    required property int index
                    required property string text
                    required property bool done
                    readonly property bool renaming: root.editing && root.editRow === index

                    objectName: "task" + index
                    width: grid.width / root.columns
                    height: root.rowHeight

                    Rectangle {
                        anchors.fill: parent
                        anchors.margins: 3
                        visible: root.current === cell.index || cell.renaming
                        radius: Math.min(4, theme.radius)
                        color: "#1c1c21"
                        border.color: "#34343a"
                    }

                    Box {
                        id: box
                        x: 12
                        anchors.verticalCenter: parent.verticalCenter
                        checked: cell.done
                    }

                    Label {
                        anchors.left: box.right
                        anchors.leftMargin: 12
                        anchors.right: parent.right
                        anchors.rightMargin: 12
                        anchors.verticalCenter: parent.verticalCenter
                        visible: !cell.renaming
                        text: cell.text
                        elide: Text.ElideRight
                        color: cell.done ? "#55555c" : "#a9a9b0"
                        font.pixelSize: root.fontSize
                        font.strikeout: cell.done
                    }

                    Loader {
                        anchors.left: box.right
                        anchors.leftMargin: 12
                        anchors.right: parent.right
                        anchors.rightMargin: 12
                        anchors.verticalCenter: parent.verticalCenter
                        active: cell.renaming
                        sourceComponent: Editor { initial: cell.text }
                    }

                    TapHandler {
                        enabled: !cell.renaming
                        onTapped: tasks.toggle(cell.index)
                    }
                }
            }

            // The task being added, in the next cell after the others.
            Item {
                visible: root.editing && root.editRow < 0
                width: grid.width / root.columns
                height: root.rowHeight

                Box {
                    id: newBox
                    x: 12
                    anchors.verticalCenter: parent.verticalCenter
                    opacity: 0.4
                }

                Loader {
                    anchors.left: newBox.right
                    anchors.leftMargin: 12
                    anchors.right: parent.right
                    anchors.rightMargin: 12
                    anchors.verticalCenter: parent.verticalCenter
                    active: parent.visible
                    sourceComponent: Editor {}
                }
            }
        }
    }

    Label {
        id: error
        anchors.top: flick.visible ? flick.bottom : parent.top
        anchors.topMargin: flick.visible ? 8 : 0
        width: parent.width
        visible: root.hasError
        wrapMode: Text.Wrap
        color: "#e06c75"
        font.pixelSize: Math.round(root.fontSize * 0.8)
        text: tasks.readError ? qsTr("Can't read %1, so changes to the list aren't saved").arg(tasks.path)
                              : qsTr("Can't save the list to %1").arg(tasks.path)
    }
}
