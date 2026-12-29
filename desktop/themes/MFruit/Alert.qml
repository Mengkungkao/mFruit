// A question that needs an answer before anything else: an AlertPanel in
// the middle of its parent, over a dimmed background that takes every tap
// while it is open.
//
//     Alert {
//         id: confirm
//         title: "Delete this note?"
//         message: "It cannot be brought back."
//         buttons: [{ text: "Cancel", role: "cancel" }, { text: "Delete", role: "destructive" }]
//         onClicked: index => { if (index === 1) notes.remove(note) }
//     }
//     ... confirm.open()
//
// It fills its parent: put it last in the window or page, so it covers the
// rest. A button closes it and emits clicked with its index. Escape picks
// the "cancel" button and Enter the "default" one, when there is one. Tab and
// the arrow keys go along the buttons, and Enter or Space then picks the one
// they are on, a "destructive" one too.
// It springs in from a little larger; with Reduce Motion it only fades.
import QtQuick

FocusScope {
    id: alert

    property alias title: panelItem.title
    property alias message: panelItem.message
    property alias buttons: panelItem.buttons
    property bool opened: false
    // The button the keyboard is on, or -1 before it went to one.
    property alias current: panelItem.current
    readonly property alias panel: panelItem
    readonly property int cancelIndex: panelItem.actions.findIndex(a => a.role === "cancel")
    readonly property int defaultIndex: panelItem.actions.findIndex(a => a.role === "default")

    signal clicked(int index)

    function open() {
        if (!visible)
            panelItem.scale = Theme.reduceMotion ? 1 : 1.12;
        current = -1;
        opened = true;
        pop.restart();
        forceActiveFocus();
    }

    function close() {
        opened = false;
    }

    // To the next button, or with -1 the one before, and round again.
    function move(step) {
        const count = panelItem.actions.length;
        if (count > 0)
            current = current < 0 ? (step > 0 ? 0 : count - 1) : (current + step + count) % count;
    }

    // Closes it and emits clicked for this button, as a tap on it does.
    function choose(index) {
        if (index < 0 || index >= panelItem.actions.length)
            return;
        close();
        clicked(index);
    }

    anchors.fill: parent
    visible: opened || scrim.opacity > 0.001
    Keys.onEscapePressed: choose(cancelIndex)
    Keys.onReturnPressed: choose(current >= 0 ? current : defaultIndex)
    Keys.onEnterPressed: choose(current >= 0 ? current : defaultIndex)
    Keys.onSpacePressed: choose(current)
    Keys.onTabPressed: move(1)
    Keys.onBacktabPressed: move(-1)
    Keys.onRightPressed: move(1)
    Keys.onDownPressed: move(1)
    Keys.onLeftPressed: move(-1)
    Keys.onUpPressed: move(-1)

    Rectangle {
        id: scrim

        anchors.fill: parent
        color: Theme.color.scrim
        opacity: alert.opened ? 1 : 0

        Behavior on opacity {
            NumberAnimation {
                duration: Theme.motion.fade
            }
        }

        // Nothing under it takes a tap, a scroll or a hover while it is open.
        MouseArea {
            anchors.fill: parent
            enabled: alert.opened
            hoverEnabled: true
            acceptedButtons: Qt.AllButtons
            onWheel: wheel => wheel.accepted = true
        }
    }

    AlertPanel {
        id: panelItem

        anchors.centerIn: parent
        width: Math.min(implicitWidth, alert.width - 2 * Theme.space.xl)
        opacity: alert.opened ? 1 : 0
        onClicked: index => alert.choose(index)

        Behavior on opacity {
            NumberAnimation {
                duration: Theme.motion.fade
            }
        }
    }

    Spring {
        id: pop

        target: panelItem
        property: "scale"
        to: 1
        preset: Theme.motion.snappy
        epsilon: 0.001
    }
}
