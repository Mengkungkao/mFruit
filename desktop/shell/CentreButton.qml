// A button of Control Centre: an icon on a circle, its title, and a line
// about it, beside each other or, with stacked, under each other. A tap,
// Space or Enter says clicked.
//
//     CentreButton { drawing: "power"; title: "Power"; onClicked: panel.page = "power" }
//
// With checkable it is a switch for a value kept elsewhere (NetworkManager,
// BlueZ, GSettings, the notification server): it shows that value (on), and a
// tap asks for the other one. Until the source says it has changed, it shows
// what was asked for; if the source has not changed in three seconds (it
// refused), it goes back to what the source says.
//
//     CentreButton { checkable: true; glyph: "wifi"; on: Network.wifiEnabled; onRequested: wanted => Network.setWifiEnabled(wanted) }
import QtQuick
import MFruit

Item {
    id: button

    property string glyph: ""
    // An icon that only Control Centre has (CentreIcon).
    property string drawing: ""
    property string title: ""
    property string subtitle: ""
    property bool stacked: false
    // On a surface of its own; false for one that shares its block.
    property bool raised: true
    property int circleSize: 36
    // For what ends things: Shut Down.
    property bool red: false

    property bool checkable: false
    // The value as its source says.
    property bool on: false
    // Waiting for the source to follow a tap, and what the tap asked for.
    property bool waiting: false
    property bool wanted: false
    readonly property bool checked: checkable && (waiting ? wanted : on)

    signal clicked
    signal requested(bool wanted)

    function activate() {
        if (!enabled)
            return;
        clicked();
        if (!checkable)
            return;
        wanted = !checked;
        waiting = true;
        settle.restart();
        requested(wanted);
    }

    onOnChanged: {
        if (waiting && on === wanted) {
            waiting = false;
            settle.stop();
        }
    }

    activeFocusOnTab: true
    opacity: enabled ? 1 : 0.45

    Accessible.role: checkable ? Accessible.CheckBox : Accessible.Button
    Accessible.name: title
    Accessible.description: subtitle
    Accessible.checkable: checkable
    Accessible.checked: checked
    Accessible.onPressAction: activate()
    Accessible.onToggleAction: activate()
    Keys.onSpacePressed: activate()
    Keys.onReturnPressed: activate()
    Keys.onEnterPressed: activate()

    Timer {
        id: settle

        interval: 3000
        onTriggered: button.waiting = false
    }

    CentreSurface {
        anchors.fill: parent
        visible: button.raised
    }
    Rectangle {
        anchors.fill: parent
        radius: Theme.radius.panel
        color: area.pressed ? Theme.color.highlight : "transparent"
        border.width: button.activeFocus ? 2 : 0
        border.color: Theme.color.focusRing
    }

    Rectangle {
        id: circle

        x: button.stacked ? (button.width - width) / 2 : Theme.space.sm
        y: button.stacked ? (button.height - height - words.height - Theme.space.xxs) / 2 : (button.height - height) / 2
        width: button.circleSize
        height: width
        radius: Theme.radius.pill
        color: button.red ? Theme.color.red : button.checked ? Theme.color.accent : Theme.color.fill

        Behavior on color {
            ColorAnimation {
                duration: Theme.motion.fade
            }
        }

        CentreIcon {
            anchors.centerIn: parent
            glyph: button.glyph
            drawing: button.drawing
            size: Math.round(button.circleSize * 0.52)
            color: button.red ? "#ffffff" : button.checked ? Theme.color.accentLabel : Theme.color.label
        }
    }

    Column {
        id: words

        x: button.stacked ? Theme.space.xxs : circle.x + circle.width + Theme.space.sm
        y: button.stacked ? circle.y + circle.height + Theme.space.xxs : (button.height - height) / 2
        width: button.width - x - (button.stacked ? Theme.space.xxs : Theme.space.xs)

        Label {
            objectName: "title"
            width: parent.width
            horizontalAlignment: button.stacked ? Text.AlignHCenter : Text.AlignLeft
            textStyle: button.stacked ? Theme.type.footnote : button.circleSize > 40 ? Theme.type.body : Theme.type.subheadline
            emphasized: true
            // One with a line under it has one line of its own.
            wrapMode: button.subtitle === "" ? Text.WordWrap : Text.NoWrap
            maximumLineCount: button.subtitle === "" ? 2 : 1
            elide: Text.ElideRight
            text: button.title
        }
        Label {
            width: parent.width
            visible: button.subtitle !== ""
            horizontalAlignment: button.stacked ? Text.AlignHCenter : Text.AlignLeft
            textStyle: Theme.type.footnote
            color: Theme.color.secondaryLabel
            elide: Text.ElideRight
            text: button.subtitle
        }
    }

    MouseArea {
        id: area

        anchors.fill: parent
        onClicked: button.activate()
    }
}
