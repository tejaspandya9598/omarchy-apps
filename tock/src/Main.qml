import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts

ApplicationWindow {
    id: win
    width: 960
    height: 680
    // The window rule in Hyprland's config finds the drop-down by this title.
    title: session.dropDown ? "Tock drop-down" : "Tock"
    // Always dark, whatever the theme: only the accent follows it.
    color: "#0b0b0c"

    Material.theme: Material.Dark
    Material.accent: theme.accent
    Material.background: "#0b0b0c"
    Material.foreground: "#ececec"

    Component.onCompleted: applyView()
    onClosing: Qt.quit()

    Connections {
        target: session
        function onViewChanged() { win.applyView() }
    }
    Binding { target: session; property: "typing"; value: win.typing }

    // Dropped down, Hyprland places the window. Full screen, it goes on the
    // laptop's built-in display when there is one, so it sits beside an
    // external monitor; otherwise wherever it opens. Hiding it in between makes
    // it a new window to Hyprland, which applies its rules only to those.
    function applyView() {
        win.visibility = Window.Hidden
        if (!session.shown)
            return
        if (session.dropDown) {
            win.visibility = Window.Windowed
            win.requestActivate()
            return
        }
        const screens = Qt.application.screens
        for (let i = 0; i < screens.length; ++i) {
            if (screens[i].name.startsWith("eDP")) {
                win.screen = screens[i]
                break
            }
        }
        win.visibility = Window.FullScreen
    }

    // Who the keys belong to: the text of a task being typed, the task list,
    // or the timer.
    readonly property bool typing: taskGrid.editing
    readonly property bool inList: taskGrid.current >= 0
    readonly property bool timerKeys: !typing && !inList
    readonly property bool listKeys: inList && !typing

    Shortcut { sequence: "0"; enabled: win.timerKeys; onActivated: backend.typeDigit(0) }
    Shortcut { sequence: "1"; enabled: win.timerKeys; onActivated: backend.typeDigit(1) }
    Shortcut { sequence: "2"; enabled: win.timerKeys; onActivated: backend.typeDigit(2) }
    Shortcut { sequence: "3"; enabled: win.timerKeys; onActivated: backend.typeDigit(3) }
    Shortcut { sequence: "4"; enabled: win.timerKeys; onActivated: backend.typeDigit(4) }
    Shortcut { sequence: "5"; enabled: win.timerKeys; onActivated: backend.typeDigit(5) }
    Shortcut { sequence: "6"; enabled: win.timerKeys; onActivated: backend.typeDigit(6) }
    Shortcut { sequence: "7"; enabled: win.timerKeys; onActivated: backend.typeDigit(7) }
    Shortcut { sequence: "8"; enabled: win.timerKeys; onActivated: backend.typeDigit(8) }
    Shortcut { sequence: "9"; enabled: win.timerKeys; onActivated: backend.typeDigit(9) }
    Shortcut { sequence: "Backspace"; enabled: win.timerKeys; onActivated: backend.backspace() }
    Shortcut { sequence: "Up"; enabled: win.timerKeys; onActivated: backend.adjustMinutes(5) }
    Shortcut { sequence: "Down"; enabled: win.timerKeys; onActivated: backend.adjustMinutes(-5) }
    Shortcut { sequence: "Space"; enabled: win.timerKeys; onActivated: backend.toggle() }
    Shortcut { sequence: "R"; enabled: win.timerKeys; onActivated: backend.reset() }
    Shortcut { sequence: "?"; enabled: !help.opened && !win.typing; onActivated: help.open() }
    Shortcut { sequence: "Q"; enabled: !win.typing; onActivated: Qt.quit() }
    // Escape closes the shortcuts first, and hides Tock only when they're closed.
    Shortcut { sequence: "Escape"; enabled: win.timerKeys && !help.visible; onActivated: session.hide() }

    // The task list. While a task is being typed, none of these or the
    // timer's keys are on, so every key goes into the text; the text box
    // itself takes Enter and Escape.
    Shortcut { sequence: "T"; enabled: !win.typing; onActivated: taskGrid.startAdding() }
    Shortcut { sequence: "Tab"; enabled: !win.typing; onActivated: win.inList ? taskGrid.leave() : taskGrid.enter() }
    Shortcut { sequence: "Escape"; enabled: win.listKeys; onActivated: taskGrid.leave() }
    Shortcut { sequence: "Left"; enabled: win.listKeys; onActivated: taskGrid.move(-1) }
    Shortcut { sequence: "Right"; enabled: win.listKeys; onActivated: taskGrid.move(1) }
    Shortcut { sequence: "Up"; enabled: win.listKeys; onActivated: taskGrid.move(-taskGrid.columns) }
    Shortcut { sequence: "Down"; enabled: win.listKeys; onActivated: taskGrid.move(taskGrid.columns) }
    Shortcut { sequence: "Space"; enabled: win.listKeys; onActivated: taskGrid.toggleCurrent() }
    Shortcut { sequences: ["Return", "Enter"]; enabled: win.listKeys; onActivated: taskGrid.toggleCurrent() }
    Shortcut { sequence: "E"; enabled: win.listKeys; onActivated: taskGrid.startRenaming() }
    Shortcut { sequence: "Delete"; enabled: win.listKeys; onActivated: taskGrid.removeCurrent() }

    TaskGrid {
        id: taskGrid
        anchors.top: parent.top
        anchors.topMargin: implicitHeight > 0 ? Math.round(win.height * 0.04) : 0
        anchors.horizontalCenter: parent.horizontalCenter
        width: Math.round(win.width * 0.85)
        height: implicitHeight
        maxHeight: win.height / 3
        fontSize: Math.max(14, Math.round(win.height / 45))
    }

    Item {
        id: face
        anchors.top: taskGrid.bottom
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.bottom: parent.bottom

        // Six cards, three colon gaps' worth of spacing, sized to fill most
        // of the width without running off a short screen.
        readonly property real cardWidth: Math.min(width * 0.85 / 7.18, height * 0.7 / 1.45)
        readonly property real cardHeight: cardWidth * 1.45
        readonly property real pairGap: cardWidth * 0.06
        readonly property real colonWidth: cardWidth * 0.5

        Row {
            anchors.centerIn: parent
            opacity: backend.paused ? 0.35 : 1
            Behavior on opacity { NumberAnimation { duration: 200 } }

            Repeater {
                model: 3
                delegate: Row {
                    id: pair
                    required property int index

                    Item {
                        visible: pair.index > 0
                        width: visible ? face.colonWidth : 0
                        height: face.cardHeight

                        Column {
                            anchors.centerIn: parent
                            spacing: face.cardHeight * 0.22

                            Repeater {
                                model: 2
                                delegate: Rectangle {
                                    width: face.cardWidth * 0.12
                                    height: width
                                    radius: width / 2
                                    color: theme.accent
                                }
                            }
                        }
                    }

                    Row {
                        spacing: face.pairGap

                        Repeater {
                            model: 2
                            delegate: FlipDigit {
                                required property int index
                                width: face.cardWidth
                                height: face.cardHeight
                                radius: theme.radius
                                digit: backend.digits.charAt(pair.index * 2 + index)
                            }
                        }
                    }
                }
            }
        }
    }

    Popup {
        id: help
        objectName: "help"
        anchors.centerIn: Overlay.overlay
        modal: true
        focus: true
        padding: 24
        // Material's dimmer is light grey on a dark style; keep the room dark.
        Overlay.modal: Rectangle { color: "#b3000000" }
        background: Rectangle {
            color: "#16161a"
            border.color: "#2a2a2e"
            radius: theme.radius
        }

        ColumnLayout {
            spacing: 8

            // The open popup is modal, which blocks the window's shortcuts,
            // so ? needs its own here to close it again.
            Shortcut { sequence: "?"; enabled: help.opened; onActivated: help.close() }

            Repeater {
                model: [
                    { keys: "0–9", action: qsTr("Type the time, filling from the right") },
                    { keys: "↑ ↓", action: qsTr("Add or remove 5 minutes") },
                    { keys: "Backspace", action: qsTr("Remove the last digit") },
                    { keys: "Space", action: qsTr("Start or pause; from zero, count up") },
                    { keys: "R", action: qsTr("Reset to zero") },
                    { keys: "T", action: qsTr("Add a task") },
                    { keys: "Tab", action: qsTr("Move into or out of the task list") },
                    { keys: "← → ↑ ↓", action: qsTr("In the list: move between tasks") },
                    { keys: "Space, Enter", action: qsTr("In the list: tick or untick") },
                    { keys: "E", action: qsTr("In the list: rename the task") },
                    { keys: "Delete", action: qsTr("In the list: remove the task") },
                    { keys: "?", action: qsTr("Show or hide the shortcuts") },
                    { keys: "Esc", action: qsTr("Hide; a running timer carries on") },
                    { keys: "Q", action: qsTr("Quit") }
                ]
                delegate: RowLayout {
                    required property var modelData
                    spacing: 24

                    Label {
                        Layout.preferredWidth: 110
                        text: modelData.keys
                        color: theme.accent
                        font.bold: true
                    }
                    Label { text: modelData.action }
                }
            }
        }
    }
}
