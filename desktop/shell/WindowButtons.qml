// The buttons of a window in full screen, in the status bar before its name:
// close, minimise, and make it a window again. They look as they do on a
// window's own title bar (desktop/themes/system/generate.py draws those):
// the same circles, with their symbols while the pointer is on any of them,
// and always with more contrast.
pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Shapes
import MFruit

Row {
    id: root

    // How much larger than on a title bar.
    property real factor: 1
    // For a finger: wider places to press, the circles as they are; as wide
    // as there is room for, and never narrower than for a mouse.
    property bool touchTargets: false
    property real room: 3 * 44
    readonly property bool hovered: close.hovered || minimize.hovered || restore.hovered

    signal closeRequested
    signal minimizeRequested
    signal restoreRequested

    component WindowButton: Item {
        id: button

        required property color fill
        required property string symbol
        readonly property alias hovered: area.containsMouse

        signal clicked

        width: root.touchTargets ? Math.max(28, Math.min(44, Math.floor(root.room / 3))) : 28
        height: root.height

        Accessible.role: Accessible.Button
        Accessible.onPressAction: button.clicked()

        Shape {
            anchors.centerIn: parent
            width: 24
            height: 24
            scale: root.factor
            preferredRendererType: Shape.CurveRenderer

            ShapePath {
                fillColor: area.pressed ? Qt.darker(button.fill, 1.25) : button.fill
                strokeColor: Qt.darker(button.fill, Theme.highContrast ? 2.2 : 1.16)
                strokeWidth: 1

                PathSvg {
                    path: "M18.5 12 A6.5 6.5 0 1 1 5.5 12 A6.5 6.5 0 1 1 18.5 12 Z"
                }
            }
            ShapePath {
                fillColor: "transparent"
                strokeColor: root.hovered || area.pressed || Theme.highContrast ? Qt.darker(button.fill, 3.5) : "transparent"
                strokeWidth: 1.5
                capStyle: ShapePath.RoundCap
                joinStyle: ShapePath.RoundJoin

                PathSvg {
                    path: button.symbol
                }
            }
        }

        MouseArea {
            id: area

            anchors.fill: parent
            hoverEnabled: true
            onClicked: button.clicked()
        }
    }

    WindowButton {
        id: close

        objectName: "windowCloseButton"
        fill: Theme.darkColors.danger
        symbol: "M9.6 9.6 L14.4 14.4 M14.4 9.6 L9.6 14.4"
        onClicked: root.closeRequested()

        Accessible.name: qsTr("Close the window")
    }
    WindowButton {
        id: minimize

        objectName: "windowMinimizeButton"
        fill: Theme.darkColors.warning
        symbol: "M9 12 L15 12"
        onClicked: root.minimizeRequested()

        Accessible.name: qsTr("Minimise the window")
    }
    WindowButton {
        id: restore

        objectName: "windowRestoreButton"
        fill: Theme.darkColors.success
        symbol: "M11.2 9 L11.2 11.2 L9 11.2 M15 12.8 L12.8 12.8 L12.8 15"
        onClicked: root.restoreRequested()

        Accessible.name: qsTr("Leave full screen")
    }
}
