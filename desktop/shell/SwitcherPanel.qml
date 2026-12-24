// The app switcher's cards: one for each window, most recently used first,
// with the app's icon and name and the window's title, in a row across the
// middle of the dimmed screen. The chosen one has a ring.
//
// It shows the windows it is given (a list of {id, appId, title}) and says
// what the person chose through its signals; Switcher.qml gives it
// Windows.recent() and does it. Tab, the arrow keys and step() move the
// choice; Enter or Space, letting go of Alt, or a tap on a card choose;
// Escape cancels; Q, W or Delete close the chosen window, and so do a swipe
// up on a card and its close button. A key held down moves the choice at a
// steady pace. Opened without Alt (Super+Tab), it does not choose when Alt
// is let go.
pragma ComponentBehavior: Bound
import QtQuick
import MFruit
import MFruit.Shell

FocusScope {
    id: panel

    property var windows: []
    property int current: 0
    readonly property int count: windows.length
    // The cards show a moment after it opens: a quick Alt+Tab switches
    // without anything flashing on the screen.
    property bool shown: false
    // Letting go of Alt chooses: not when it was opened without Alt.
    property bool choosesOnAltRelease: true
    readonly property int cardWidth: 168
    readonly property int cardHeight: 196

    signal chosen(int windowId)
    signal closeRequested(int windowId)
    signal cancelled

    function step(by: int) {
        if (count > 0)
            current = ((current + by) % count + count) % count;
    }
    // The same for a key that may be held down: it repeats 20 to 25 times a
    // second, too fast to follow, so while it does the choice moves on five
    // times a second. Presses of their own come slower than that, and each
    // counts. `at` is the time in milliseconds.
    function turn(by: int, at: double) {
        // (Not when the clock was set back in between, as when a Pi gets the
        // time from the network.)
        const held = by === _turnedBy && at >= _turnedAt && at - _turnedAt < 100;
        _turnedBy = by;
        _turnedAt = at;
        if (held && at - _movedAt < 200)
            return;
        _movedAt = at;
        step(by);
    }
    property int _turnedBy: 0
    property double _turnedAt: 0
    property double _movedAt: 0

    function choose() {
        if (count > 0)
            chosen(windows[current].id);
    }
    function closeCurrent() {
        if (count > 0)
            closeRequested(windows[current].id);
    }
    // The app of a window: its name and icon from its desktop file, if
    // the shell finds one.
    function entryFor(appId: string): var {
        const id = Apps.idForAppId(appId);
        return id !== "" ? Apps.entry(id) : {};
    }

    function pressed(by: int, repeated: bool) {
        if (repeated)
            turn(by, Date.now());
        else
            step(by);
    }

    focus: true

    Keys.onPressed: event => {
        switch (event.key) {
        case Qt.Key_Tab:
        case Qt.Key_Right:
        case Qt.Key_Down:
            panel.pressed(1, event.isAutoRepeat);
            break;
        case Qt.Key_Backtab:
        case Qt.Key_Left:
        case Qt.Key_Up:
            panel.pressed(-1, event.isAutoRepeat);
            break;
        case Qt.Key_Return:
        case Qt.Key_Enter:
        case Qt.Key_Space:
            panel.choose();
            break;
        case Qt.Key_Escape:
            panel.cancelled();
            break;
        case Qt.Key_Q:
        case Qt.Key_W:
        case Qt.Key_Delete:
            panel.closeCurrent();
            break;
        default:
            return;
        }
        event.accepted = true;
    }
    // Letting go of Alt chooses, as with any Alt+Tab.
    Keys.onReleased: event => {
        if (event.key === Qt.Key_Alt && panel.choosesOnAltRelease) {
            panel.choose();
            event.accepted = true;
        }
    }

    Item {
        anchors.fill: parent
        opacity: panel.shown ? 1 : 0

        Behavior on opacity {
            NumberAnimation {
                duration: Theme.motion.fade
            }
        }

        // Beside the cards: dimmed, and a tap cancels.
        Rectangle {
            anchors.fill: parent
            color: Theme.color.scrim
            opacity: 0.5

            MouseArea {
                anchors.fill: parent
                onClicked: panel.cancelled()
            }
        }

        ListView {
            id: cards
            objectName: "switcherCards"

            readonly property int fullWidth: panel.count * (panel.cardWidth + spacing) - spacing

            x: Math.round((panel.width - width) / 2)
            y: Math.round((panel.height - height) / 2)
            width: Math.min(fullWidth, panel.width - 2 * Theme.space.xl)
            height: panel.cardHeight + 2 * Theme.space.sm
            orientation: ListView.Horizontal
            spacing: Theme.space.md
            model: panel.windows
            currentIndex: panel.current
            highlightFollowsCurrentItem: false
            interactive: fullWidth > width
            onCurrentIndexChanged: positionViewAtIndex(currentIndex, ListView.Contain)

            delegate: Item {
                id: card

                required property var modelData
                required property int index
                readonly property var entry: panel.entryFor(modelData.appId)
                readonly property bool isCurrent: index === panel.current
                // How far a swipe has moved it up.
                property real lift: 0

                width: panel.cardWidth
                height: cards.height

                Accessible.role: Accessible.Button
                Accessible.name: (entry.name ?? modelData.appId) + ": " + modelData.title

                Item {
                    y: Theme.space.sm + Math.min(0, card.lift)
                    width: parent.width
                    height: panel.cardHeight
                    scale: card.isCurrent ? 1.04 : 1
                    opacity: card.lift < 0 ? Math.max(0.3, 1 + card.lift / 200) : 1

                    Behavior on scale {
                        Spring {
                            preset: Theme.motion.snappy
                        }
                    }

                    MaterialRect {
                        anchors.fill: parent
                        radius: Theme.radius.panel
                        material: Theme.material.thick
                    }
                    Rectangle {
                        anchors.fill: parent
                        anchors.margins: -3
                        radius: Theme.radius.panel + 3
                        color: "transparent"
                        border.width: 3
                        border.color: Theme.color.accent
                        visible: card.isCurrent
                    }

                    AppIcon {
                        id: icon

                        anchors.horizontalCenter: parent.horizontalCenter
                        y: Theme.space.xl
                        size: 72
                        // Its letter, as on the home screen, for an app with
                        // no picture.
                        source: card.entry.icon ? Icons.url(card.entry.icon) : ""
                        name: card.entry.name ?? (card.modelData.appId !== "" ? card.modelData.appId : qsTr("Window"))
                        enabled: false
                    }
                    Label {
                        id: name

                        x: Theme.space.sm
                        y: icon.y + icon.height + Theme.space.sm
                        width: parent.width - 2 * Theme.space.sm
                        horizontalAlignment: Text.AlignHCenter
                        textStyle: Theme.type.headline
                        elide: Text.ElideRight
                        text: card.entry.name ?? (card.modelData.appId !== "" ? card.modelData.appId : qsTr("Window"))
                    }
                    Label {
                        x: Theme.space.sm
                        y: name.y + name.height + Theme.space.xxs
                        width: parent.width - 2 * Theme.space.sm
                        horizontalAlignment: Text.AlignHCenter
                        textStyle: Theme.type.footnote
                        color: Theme.color.secondaryLabel
                        wrapMode: Text.WordWrap
                        maximumLineCount: 2
                        elide: Text.ElideRight
                        text: card.modelData.title
                    }

                    // A tap chooses; a swipe up closes the window.
                    MouseArea {
                        anchors.fill: parent
                        onClicked: {
                            panel.current = card.index;
                            panel.choose();
                        }
                    }
                    DragHandler {
                        id: swipe

                        target: null
                        xAxis.enabled: false
                        onActiveTranslationChanged: card.lift = activeTranslation.y
                        onActiveChanged: {
                            if (active)
                                return;
                            if (card.lift < -Theme.space.xxxl)
                                panel.closeRequested(card.modelData.id);
                            card.lift = 0;
                        }
                    }

                    // The close button, on the chosen card's corner.
                    Rectangle {
                        objectName: "closeButton"

                        x: -Theme.space.xs
                        y: -Theme.space.xs
                        width: 28
                        height: 28
                        radius: Theme.radius.pill
                        color: Theme.color.tertiaryBackground
                        border.width: 1
                        border.color: Theme.color.separator
                        visible: card.isCurrent

                        Accessible.role: Accessible.Button
                        Accessible.name: qsTr("Close %1").arg(card.modelData.title)

                        Glyph {
                            anchors.centerIn: parent
                            name: "xmark"
                            size: 14
                            color: Theme.color.label
                        }
                        MouseArea {
                            anchors.fill: parent
                            anchors.margins: -4
                            onClicked: panel.closeRequested(card.modelData.id)
                        }
                    }
                }
            }
        }
    }
}
