// One app in the dock (DockShelf): its icon, grown by `grown`, and a dot
// under it while it runs; before the first app that is not pinned, a thin
// divider. The icon is drawn at its grown size and scaled down, so growing
// moves it on the GPU and never redraws its shape. While the app starts it
// bounces, or under Reduce Motion its dot pulses.
pragma ComponentBehavior: Bound
import QtQuick
import MFruit
import MFruit.Shell

Item {
    id: slot

    // The model's roles.
    required property int index
    required property string key
    required property string name
    required property string iconName
    required property bool running
    required property bool active
    required property bool launching
    required property bool firstUnpinned

    // From the shelf.
    property int iconSize: 44
    property real magnification: 1.5
    property int spacing: 4
    property int padding: 7
    property int dividerWidth: 1
    property real grown: 1
    // While an app is dragged: how far this one makes room, the divider
    // before it apart, and whether it is the one that is off the shelf.
    property real shift: 0
    property real dividerShift: 0
    property bool lifted: false
    property bool glides: true

    readonly property bool dividerHere: firstUnpinned && index > 0
    // Where the icon starts in the slot: after the divider, if there is one.
    readonly property int iconLeft: dividerHere ? dividerWidth + spacing : 0
    // Whether the icon has its picture, if it has one; until then it shows a
    // letter.
    readonly property bool loaded: icon.source.toString() === "" || icon.showsPicture
    // How high it is off the shelf, while it bounces.
    property real lift

    signal activated
    // A right click, or held: with a finger or the mouse.
    signal menuRequested(bool touch)

    objectName: "dockSlot" + index
    width: iconLeft + iconSize * grown
    height: iconSize

    transform: Translate {
        x: slot.shift

        Behavior on x {
            enabled: slot.glides

            NumberAnimation {
                duration: Theme.motion.fast
                easing.type: Theme.motion.easeOut
            }
        }
    }

    Rectangle {
        x: slot.dividerShift
        visible: slot.dividerHere
        width: slot.dividerWidth
        height: Math.round(slot.iconSize * 0.8)
        anchors.verticalCenter: parent.verticalCenter
        color: Theme.color.separator
    }

    AppIcon {
        id: icon

        size: Math.round(slot.iconSize * slot.magnification)
        x: slot.iconLeft + (slot.iconSize * slot.grown - width) / 2
        y: slot.iconSize - height - slot.lift
        scale: slot.grown / slot.magnification
        transformOrigin: Item.Bottom
        opacity: slot.lifted ? 0 : 1
        source: Icons.url(slot.iconName)
        name: slot.name

        Accessible.name: slot.name
        Accessible.description: slot.running ? qsTr("Running") : ""

        // Held, it is not a tap any more: the app does not start, however
        // soon after that the finger goes.
        onClicked: {
            if (!holding.held)
                slot.activated();
        }

        TapHandler {
            acceptedButtons: Qt.RightButton
            // A finger has no buttons, and would count as any.
            acceptedDevices: PointerDevice.Mouse | PointerDevice.TouchPad
            onTapped: slot.menuRequested(false)
        }
        TapHandler {
            id: holding

            property bool held: false

            acceptedButtons: Qt.LeftButton
            longPressThreshold: 0.45
            onPressedChanged: {
                if (pressed)
                    held = false;
            }
            onLongPressed: {
                held = true;
                slot.menuRequested(holding.point.device.type === PointerDevice.TouchScreen);
            }
        }
    }

    // The dot of an app that runs, under its icon: the app with the focus
    // has it in the accent colour.
    Rectangle {
        objectName: "runningDot"
        width: 4
        height: 4
        radius: 2
        x: Math.round(slot.iconLeft + slot.iconSize * slot.grown / 2 - width / 2)
        y: slot.iconSize + Math.round((slot.padding - height) / 2)
        color: slot.active ? Theme.color.accent : Theme.color.secondaryLabel
        visible: (slot.running || slot.launching) && !slot.lifted

        SequentialAnimation on opacity {
            running: slot.launching && Theme.reduceMotion && slot.visible
            loops: Animation.Infinite
            alwaysRunToEnd: true

            NumberAnimation { to: 0.2; duration: 500; easing.type: Easing.InOutSine }
            NumberAnimation { to: 1; duration: 500; easing.type: Easing.InOutSine }
        }
    }

    // Starting: up half an icon and down again, until the window shows. Not
    // while it cannot be seen: the dock in front, while it is back.
    SequentialAnimation on lift {
        running: slot.launching && !Theme.reduceMotion && slot.visible
        loops: Animation.Infinite
        alwaysRunToEnd: true

        NumberAnimation { to: slot.iconSize * 0.5; duration: 300; easing.type: Easing.OutQuad }
        NumberAnimation { to: 0; duration: 300; easing.type: Easing.InQuad }
        PauseAnimation { duration: 120 }
    }
}
