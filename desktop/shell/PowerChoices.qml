// What holding the computer's button for three seconds brings up: the screen
// dims, with three round buttons in its middle and nothing else, Log Out,
// Restart and Shut Down. Each asks first (PowerScreen.qml). A tap beside them,
// Escape, or the computer's button again says cancelled.
//
// It is dark whatever the theme is, as what is behind it is dimmed, and its
// buttons share the width there is on a small screen.
pragma ComponentBehavior: Bound
import QtQuick
import MFruit

FocusScope {
    id: root

    // It shows, or comes and goes.
    property bool shown: false
    property bool canLogOut: true
    property bool canReboot: true
    property bool canPowerOff: true

    readonly property bool settled: opacity === (shown ? 1 : 0)
    readonly property int gap: Math.min(56, Math.round(width / 16))
    readonly property int circle: Math.max(64, Math.min(104, Math.floor((width - 4 * gap) / 3)))

    signal logOutRequested
    signal restartRequested
    signal shutDownRequested
    signal cancelled

    // The keyboard is on none of them yet, so that Enter does nothing.
    function focusFirst() {
        nothing.forceActiveFocus();
    }

    enabled: shown
    visible: opacity > 0
    opacity: shown ? 1 : 0

    Behavior on opacity {
        NumberAnimation {
            duration: Theme.motion.medium
            easing.type: Theme.motion.easeOut
        }
    }

    Keys.onEscapePressed: cancelled()

    Rectangle {
        anchors.fill: parent
        color: "#000000"
        opacity: 0.72
    }
    MouseArea {
        objectName: "beside"

        anchors.fill: parent
        acceptedButtons: Qt.AllButtons
        onClicked: root.cancelled()
        onWheel: wheel => wheel.accepted = true
    }

    Item {
        id: nothing

        focus: true
        activeFocusOnTab: false
    }

    Row {
        anchors.centerIn: parent
        spacing: root.gap

        PowerChoice {
            objectName: "holdLogOut"
            drawing: "logOut"
            title: qsTr("Log Out")
            enabled: root.canLogOut
            onClicked: root.logOutRequested()
        }
        PowerChoice {
            objectName: "holdRestart"
            drawing: "restart"
            title: qsTr("Restart")
            enabled: root.canReboot
            onClicked: root.restartRequested()
        }
        PowerChoice {
            objectName: "holdShutDown"
            drawing: "power"
            title: qsTr("Shut Down")
            red: true
            enabled: root.canPowerOff
            onClicked: root.shutDownRequested()
        }
    }

    component PowerChoice: Item {
        id: choice

        property string drawing: ""
        property string title: ""
        property bool red: false

        signal clicked

        width: root.circle
        height: root.circle + Theme.space.sm + words.height
        activeFocusOnTab: true
        opacity: enabled ? 1 : 0.4

        Accessible.role: Accessible.Button
        Accessible.name: title
        Accessible.onPressAction: clicked()
        Keys.onSpacePressed: clicked()
        Keys.onReturnPressed: clicked()
        Keys.onEnterPressed: clicked()

        Rectangle {
            id: disc

            width: root.circle
            height: width
            radius: width / 2
            color: choice.red ? "#d93025" : "#4dffffff"
            border.width: choice.activeFocus ? 3 : 0
            border.color: "#ffffff"

            CentreIcon {
                anchors.centerIn: parent
                drawing: choice.drawing
                size: Math.round(root.circle * 0.44)
                color: "#ffffff"
            }
            // Pressed.
            Rectangle {
                anchors.fill: parent
                radius: width / 2
                color: "#40000000"
                visible: area.pressed
            }
        }
        Label {
            id: words

            y: root.circle + Theme.space.sm
            x: (choice.width - width) / 2
            width: choice.width + root.gap
            horizontalAlignment: Text.AlignHCenter
            textStyle: Theme.type.body
            emphasized: true
            elide: Text.ElideRight
            color: "#ffffff"
            text: choice.title
        }
        MouseArea {
            id: area

            anchors.fill: parent
            onClicked: choice.clicked()
        }
    }
}
