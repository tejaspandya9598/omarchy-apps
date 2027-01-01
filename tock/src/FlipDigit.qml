import QtQuick

// One split-flap card. When the digit changes, the top half of the old digit
// folds down over the new one, then the bottom half of the new digit lands.
Item {
    id: card

    required property string digit
    property color cardColor: "#1c1c1f"
    property color textColor: "#ececec"
    property color splitColor: "#0b0b0c"
    property int radius: 0

    // What the static halves show: `shown` is the new digit, `previous` the
    // old one until the flap has landed.
    property string shown: digit
    property string previous: digit

    onDigitChanged: {
        flip.complete()
        previous = shown
        shown = digit
        flip.restart()
    }

    // Half of a full card: the top or bottom half of a digit, clipped.
    component Half: Item {
        id: half
        property string text
        property bool upper: true

        width: card.width
        height: card.height / 2
        clip: true

        Rectangle {
            width: card.width
            height: card.height
            y: half.upper ? 0 : -card.height / 2
            radius: card.radius
            color: card.cardColor

            Text {
                anchors.centerIn: parent
                text: half.text
                color: card.textColor
                font.family: "monospace"
                font.bold: true
                font.pixelSize: Math.round(card.height * 0.78)
            }
        }
    }

    Half { text: card.shown; upper: true }
    Half { y: card.height / 2; text: card.previous; upper: false }

    Half {
        id: topFlap
        text: card.previous
        upper: true
        visible: false
        transform: Rotation {
            id: topTurn
            origin.x: card.width / 2
            origin.y: card.height / 2
            axis { x: 1; y: 0; z: 0 }
        }
    }

    Half {
        id: bottomFlap
        y: card.height / 2
        text: card.shown
        upper: false
        visible: false
        transform: Rotation {
            id: bottomTurn
            origin.x: card.width / 2
            origin.y: 0
            axis { x: 1; y: 0; z: 0 }
        }
    }

    // The split across the middle.
    Rectangle {
        y: card.height / 2 - height / 2
        width: card.width
        height: Math.max(2, Math.round(card.height * 0.012))
        color: card.splitColor
    }

    SequentialAnimation {
        id: flip
        ScriptAction { script: { topFlap.visible = true; bottomFlap.visible = false; topTurn.angle = 0; bottomTurn.angle = 90 } }
        NumberAnimation { target: topTurn; property: "angle"; from: 0; to: -90; duration: 150; easing.type: Easing.InQuad }
        ScriptAction { script: { topFlap.visible = false; bottomFlap.visible = true } }
        NumberAnimation { target: bottomTurn; property: "angle"; from: 90; to: 0; duration: 150; easing.type: Easing.OutQuad }
        ScriptAction { script: { bottomFlap.visible = false; card.previous = card.shown } }
    }
}
