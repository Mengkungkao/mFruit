// One item of the status bar that can be clicked: what it shows (a glyph, a
// text, or both, in a row), on a rounded highlight under the pointer, while
// pressed, and while what it opens is open.
import QtQuick
import MFruit

Item {
    id: button

    // What it opens is open.
    property bool highlighted: false
    // How far the highlight stays inside the place that can be pressed.
    property int inset: 0
    readonly property bool hovered: area.containsMouse
    readonly property bool pressed: area.pressed
    // What it shows.
    default property alias content: row.data

    signal clicked

    implicitWidth: row.implicitWidth + 2 * 6
    visible: true

    Accessible.role: Accessible.Button
    Accessible.onPressAction: button.clicked()

    Rectangle {
        anchors.fill: parent
        anchors.margins: button.inset
        radius: height / 4
        color: button.pressed || button.highlighted ? Theme.color.fill
             : button.hovered ? Theme.color.tertiaryFill : "transparent"

        Behavior on color {
            ColorAnimation {
                duration: Theme.motion.fast
            }
        }
    }

    Row {
        id: row

        anchors.centerIn: parent
        spacing: 4
    }

    MouseArea {
        id: area

        anchors.fill: parent
        hoverEnabled: true
        onClicked: button.clicked()
    }
}
