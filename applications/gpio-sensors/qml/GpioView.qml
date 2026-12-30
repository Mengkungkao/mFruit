// Everything in the window: Pins and Sensors, and what it says while neither
// can be shown.
import QtQuick
import MFruit

FocusScope {
    id: view

    required property Bench bench
    // pins or sensors
    property string page: "pins"
    property bool windowShown: true
    // It worked before: a helper that is started again does not take the page
    // away.
    property bool wasReady: false
    readonly property bool ready: bench.state === Bench.Ready || (bench.state === Bench.Starting && wasReady)

    function noteState() {
        if (bench.state === Bench.Ready)
            wasReady = true;
    }

    Component.onCompleted: noteState()

    Connections {
        target: view.bench

        function onStateChanged() {
            view.noteState();
        }
    }

    // Nobody looks at the pins for a window that nobody sees.
    Binding {
        target: view.bench
        property: "watching"
        value: view.visible && view.windowShown && (view.page === "pins" || view.bench.i2c.address >= 0)
    }

    // The desktop's light or dark and its accent.
    Binding {
        target: Theme
        property: "colorScheme"
        value: view.bench.dark ? Qt.ColorScheme.Dark : Qt.ColorScheme.Light
        when: view.bench.accent !== ""
    }
    Binding {
        target: Theme
        property: "accent"
        value: view.bench.accent
        when: view.bench.accent !== ""
    }

    SegmentedControl {
        id: tabs
        objectName: "tabs"

        anchors.top: parent.top
        anchors.topMargin: Theme.space.sm
        anchors.horizontalCenter: parent.horizontalCenter
        width: Math.min(280, parent.width - 2 * Theme.space.margin)
        visible: view.ready
        model: ["Pins", "Sensors"]
        onActivated: index => view.page = index === 0 ? "pins" : "sensors"

        Binding on currentIndex {
            value: view.page === "pins" ? 0 : 1
        }
    }

    FocusScope {
        id: pages

        anchors.top: tabs.bottom
        anchors.topMargin: Theme.space.sm
        anchors.bottom: notice.top
        width: parent.width
        visible: view.ready
        enabled: view.bench.state === Bench.Ready
        focus: true

        PinsPage {
            objectName: "pinsPage"
            anchors.fill: parent
            visible: view.page === "pins"
            focus: visible
            bench: view.bench
        }
        SensorsPage {
            objectName: "sensorsPage"
            anchors.fill: parent
            visible: view.page === "sensors"
            focus: visible
            bench: view.bench
        }
    }

    // What just went wrong.
    Rectangle {
        id: notice
        objectName: "notice"

        anchors.bottom: parent.bottom
        width: parent.width
        height: visible ? noticeText.implicitHeight + 2 * Theme.space.sm : 0
        visible: view.ready && view.bench.notice !== ""
        color: Theme.color.secondaryGroupedBackground

        Rectangle {
            width: parent.width
            height: 1
            color: Theme.color.separator
        }
        Label {
            id: noticeText
            objectName: "noticeText"

            anchors.centerIn: parent
            width: Math.min(560, parent.width - 2 * Theme.space.margin)
            horizontalAlignment: Text.AlignHCenter
            wrapMode: Text.WordWrap
            text: view.bench.notice
            Accessible.role: Accessible.AlertMessage
            Accessible.name: text
        }
    }

    ActivityIndicator {
        objectName: "starting"

        anchors.centerIn: parent
        visible: view.bench.state === Bench.Starting && !view.wasReady
        running: visible
    }

    Message {
        objectName: "message"

        anchors.centerIn: parent
        width: Math.min(440, parent.width - 2 * Theme.space.margin)
        visible: view.bench.state === Bench.NoBoard || view.bench.state === Bench.Failed
        text: view.bench.state === Bench.NoBoard
              ? "mFruit OS does not know the pins of this computer."
              : "The pins cannot be used now."
        detail: view.bench.state === Bench.NoBoard
                ? "GPIO & Sensors needs a Raspberry Pi with a 40-pin header."
                : "Close this window and open it again. If that does not help, this is what went wrong: "
                  + view.bench.problem
    }
}
