// The box of an Alert: a title, a message and its buttons. Alert shows it
// in the middle of a dimmed window; on its own it is the same box, for
// pictures and previews.
//
//     AlertPanel {
//         title: "Turn off Wi-Fi?"
//         message: "Apps that use the internet will stop updating."
//         buttons: [{ text: "Cancel", role: "cancel" }, { text: "Turn Off", role: "default" }]
//         onClicked: index => console.log(index)
//     }
//
// buttons are strings or objects { text, role }. The role "default" is set
// in bold, "destructive" in red, "cancel" and none as they are. Two buttons
// sit side by side; one, or three and more, stack.
pragma ComponentBehavior: Bound
import QtQuick

Item {
    id: panel

    property string title: ""
    property string message: ""
    property var buttons: ["OK"]
    // The buttons as objects { text, role }.
    readonly property var actions: (buttons || []).map(b => typeof b === "string"
        ? { text: b, role: "" }
        : { text: String(b.text), role: b.role || "" })
    readonly property bool sideBySide: actions.length === 2
    // The button with a ring round it: where the keyboard is, or -1.
    property int current: -1
    readonly property int buttonHeight: Theme.space.touchTarget

    signal clicked(int index)

    implicitWidth: 280
    implicitHeight: texts.height + buttonArea.height

    Rectangle {
        anchors.fill: parent
        radius: Theme.radius.sheet
        color: Theme.material.thick.fallback
        border.width: 1
        border.color: Theme.material.thick.border
    }

    Column {
        id: texts

        x: Theme.space.lg
        width: panel.width - 2 * Theme.space.lg
        topPadding: Theme.space.lg
        bottomPadding: Theme.space.lg
        spacing: Theme.space.xxs

        Label {
            width: parent.width
            visible: panel.title !== ""
            textStyle: Theme.type.headline
            horizontalAlignment: Text.AlignHCenter
            wrapMode: Text.WordWrap
            text: panel.title
        }
        Label {
            width: parent.width
            visible: panel.message !== ""
            textStyle: Theme.type.subheadline
            horizontalAlignment: Text.AlignHCenter
            wrapMode: Text.WordWrap
            text: panel.message
        }
    }

    Item {
        id: buttonArea

        y: texts.height
        width: panel.width
        height: panel.actions.length === 0 ? 0 : (panel.sideBySide ? 1 : panel.actions.length) * panel.buttonHeight

        Repeater {
            model: panel.actions

            Item {
                id: button

                required property int index
                required property var modelData
                readonly property bool lastRow: panel.sideBySide || index === panel.actions.length - 1

                x: panel.sideBySide ? index * panel.width / 2 : 0
                y: panel.sideBySide ? 0 : index * panel.buttonHeight
                width: panel.sideBySide ? panel.width / 2 : panel.width
                height: panel.buttonHeight

                Accessible.role: Accessible.Button
                Accessible.name: modelData.text

                Rectangle {
                    anchors.fill: parent
                    visible: tap.pressed
                    color: Theme.color.highlight
                    bottomLeftRadius: button.lastRow && (button.index === 0 || !panel.sideBySide) ? Theme.radius.sheet : 0
                    bottomRightRadius: button.lastRow && (button.index === 1 || !panel.sideBySide) ? Theme.radius.sheet : 0
                }
                Rectangle {
                    anchors.fill: parent
                    anchors.margins: Theme.space.xxs
                    visible: button.index === panel.current
                    color: "transparent"
                    radius: height / 2
                    border.width: 2
                    border.color: Theme.color.focusRing
                }
                // The line above each button, and between two side by side.
                Rectangle {
                    width: parent.width
                    height: 1
                    color: Theme.color.separator
                }
                Rectangle {
                    visible: panel.sideBySide && button.index === 1
                    width: 1
                    height: parent.height
                    color: Theme.color.separator
                }
                Label {
                    anchors.centerIn: parent
                    width: Math.min(implicitWidth, parent.width - 2 * Theme.space.sm)
                    textStyle: Theme.type.body
                    emphasized: button.modelData.role === "default"
                    color: button.modelData.role === "destructive" ? Theme.color.danger : Theme.color.accent
                    horizontalAlignment: Text.AlignHCenter
                    elide: Text.ElideRight
                    text: button.modelData.text
                }
                TapHandler {
                    id: tap

                    onTapped: panel.clicked(button.index)
                }
            }
        }
    }
}
