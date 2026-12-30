// The sensor in space: its board turns as it does, and one looks at it from
// where one likes.
import QtQuick
import MFruit

Rectangle {
    id: space

    required property I2c i2c

    radius: Theme.radius.card
    color: Theme.color.secondaryGroupedBackground
    clip: true
    activeFocusOnTab: true
    border.width: activeFocus ? 2 : 0
    border.color: Theme.color.focusRing

    Accessible.role: Accessible.Graphic
    Accessible.name: "The sensor in 3D"
    Accessible.description: angleText.text
    Accessible.focusable: true

    Keys.onPressed: event => {
        const step = Math.PI / 24;
        switch (event.key) {
        case Qt.Key_Left: board.look(step, 0); break;
        case Qt.Key_Right: board.look(-step, 0); break;
        case Qt.Key_Up: board.look(0, step); break;
        case Qt.Key_Down: board.look(0, -step); break;
        case Qt.Key_Plus: case Qt.Key_Equal: board.magnify(1.15); break;
        case Qt.Key_Minus: board.magnify(1 / 1.15); break;
        case Qt.Key_Home: board.reset(); break;
        default: return;
        }
        event.accepted = true;
    }

    BoardView {
        id: board
        objectName: "board"

        anchors.fill: parent
        anchors.bottomMargin: angleText.height + hint.height + Theme.space.md
        attitude: space.i2c.attitude
        opacity: space.i2c.reading && space.i2c.sensorProblem === "" ? 1 : 0.5
    }

    // What is in front goes with the finger.
    DragHandler {
        target: null
        cursorShape: active ? Qt.ClosedHandCursor : Qt.OpenHandCursor
        onTranslationChanged: delta => board.look(-delta.x * 0.01, delta.y * 0.01)
    }
    PinchHandler {
        target: null
        onScaleChanged: delta => board.magnify(delta)
    }
    WheelHandler {
        acceptedDevices: PointerDevice.Mouse | PointerDevice.TouchPad
        target: null
        onWheel: event => board.magnify(Math.pow(1.0012, event.angleDelta.y))
    }
    TapHandler {
        onDoubleTapped: board.reset()
    }

    PillButton {
        objectName: "resetView"

        anchors.top: parent.top
        anchors.right: parent.right
        anchors.margins: Theme.space.sm
        plain: true
        text: "Reset View"
        onClicked: board.reset()
    }

    Label {
        id: angleText
        objectName: "angles"

        anchors.horizontalCenter: parent.horizontalCenter
        anchors.bottom: hint.top
        text: "Roll " + board.angles[0] + "°   Pitch " + board.angles[1] + "°   Heading " + board.angles[2] + "°"
    }
    Label {
        id: hint

        anchors.horizontalCenter: parent.horizontalCenter
        anchors.bottom: parent.bottom
        anchors.bottomMargin: Theme.space.sm
        textStyle: Theme.type.footnote
        color: Theme.color.secondaryLabel
        text: "Drag to look around. Scroll or pinch to zoom."
    }
}
