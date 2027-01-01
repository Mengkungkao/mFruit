// A notification as a card: the app's icon, its name small above a bold
// title, when it came, up to two lines of text, and its actions as buttons,
// on the thick material with a soft shadow.
//
//     NotificationBanner {
//         appName: "Mail"; glyph: "bell"; iconColor: Theme.color.blue
//         title: "Ada Lovelace"; body: "The notes on the engine are ready."
//         actions: [{ key: "reply", label: "Reply" }]
//         timeout: 5000
//         onClicked: mail.open()
//         onActionChosen: key => mail.act(key)
//     }
//
// It belongs at the right edge of the screen: show() slides it in from
// beyond its right side, without a bounce; dismiss(), a swipe to the right,
// the close button (closable: on its top left corner, under the pointer) or
// timeout milliseconds after show() (0 keeps it) slide it out the same way
// and emit dismissed. While the pointer is over it, the timeout waits. To
// send it off without a word, set shown to false. away says when it has
// gone. A tap emits clicked. Over the cached blurred wallpaper, give it the
// backdrop and its position in it, as for MaterialRect; otherwise it uses
// the material's almost opaque fallback.
pragma ComponentBehavior: Bound
import QtQuick

Item {
    id: banner

    property string appName: ""
    property string time: "now"
    property string title: ""
    property string body: ""
    // A small grey line under the text.
    property string note: ""
    property string glyph: "bell"
    property color iconColor: Theme.color.gray
    property url iconSource: ""
    // {key, label} for each button, at most three.
    property var actions: []
    property bool closable: false
    // A shadow under it: not for a card on a panel.
    property bool raised: true
    property string closeText: "Close"
    property bool shown: true
    property int timeout: 0
    property Item backdrop: null
    property point backdropOffset: Qt.point(0, 0)
    // How far it slides to be out of sight: its width and its shadow, unless
    // there is more between it and the edge of the screen.
    property real slideDistance: width + Theme.space.xl
    readonly property alias card: cardItem
    readonly property alias hovered: hover.hovered
    // It has gone, and nothing of it moves any more.
    readonly property alias away: cardItem.gone

    signal clicked
    signal dismissed
    signal actionChosen(string key)

    function show() {
        cardItem.dragOffset = 0;
        shown = true;
        // With no timeout it stays: restarting the timer would dismiss it
        // a millisecond later.
        if (timeout > 0 && !hovered)
            timer.restart();
    }

    function dismiss() {
        if (!shown)
            return;
        shown = false;
        dismissed();
    }

    onShownChanged: {
        if (shown)
            cardItem.gone = false;
    }

    implicitWidth: 360
    implicitHeight: Math.max(icon.height, texts.implicitHeight) + 2 * Theme.space.sm

    Accessible.role: Accessible.AlertMessage
    Accessible.name: appName + ": " + title
    Accessible.description: body

    Item {
        id: cardItem

        // How far a swipe has moved it to the right, and whether one is
        // under way: then it follows the finger.
        property real dragOffset: 0
        property bool dragging: false
        // Kept once it is out: Reduce Motion changing would otherwise have it
        // pass by once more.
        readonly property bool out: !banner.shown && (Theme.reduceMotion ? opacity === 0
                                                                        : x >= banner.slideDistance - 1)
        property bool gone: false

        onOutChanged: {
            if (out)
                gone = true;
        }

        // With Reduce Motion it only fades, in place.
        x: banner.shown || Theme.reduceMotion ? dragOffset : banner.slideDistance
        width: banner.width
        height: banner.height
        opacity: banner.shown || !Theme.reduceMotion ? 1 : 0
        visible: !gone

        Behavior on x {
            enabled: !cardItem.dragging
            Spring {
                preset: Theme.motion.smooth
            }
        }
        Behavior on opacity {
            NumberAnimation {
                duration: Theme.motion.fade
            }
        }

        // The pointer on the card, or on the close button on its corner.
        HoverHandler {
            id: hover

            margin: Theme.space.xs
        }

        // A soft shadow without a blur: rings that add up towards the card.
        Repeater {
            model: banner.raised ? 6 : 0

            delegate: Rectangle {
                required property int index
                readonly property int spread: 1 + 2 * index

                x: -spread
                y: 3 - spread
                width: cardItem.width + 2 * spread
                height: cardItem.height + 2 * spread
                radius: Theme.radius.panel + spread
                color: Theme.color.shadow
                opacity: 0.16
            }
        }

        MaterialRect {
            anchors.fill: parent
            radius: Theme.radius.panel
            material: Theme.material.thick
            backdrop: banner.backdrop
            backdropOffset: Qt.point(banner.backdropOffset.x + cardItem.x, banner.backdropOffset.y + cardItem.y)
        }

        // A MouseArea, not a TapHandler: a handler would see the taps on the
        // buttons too.
        MouseArea {
            anchors.fill: parent
            onClicked: banner.clicked()
        }

        AppIcon {
            id: icon

            x: Theme.space.sm
            y: Theme.space.sm
            size: 40
            glyph: banner.glyph
            color: banner.iconColor
            source: banner.iconSource
            enabled: false
        }

        Column {
            id: texts

            x: icon.x + icon.width + Theme.space.sm
            y: Theme.space.sm
            width: parent.width - x - Theme.space.sm

            Item {
                width: parent.width
                height: Math.max(nameLabel.implicitHeight, timeLabel.implicitHeight)

                Label {
                    id: nameLabel

                    width: parent.width - timeLabel.implicitWidth - Theme.space.xs
                    textStyle: Theme.type.caption1
                    color: Theme.color.secondaryLabel
                    elide: Text.ElideRight
                    text: banner.appName
                }
                Label {
                    id: timeLabel

                    anchors.right: parent.right
                    textStyle: Theme.type.caption1
                    color: Theme.color.secondaryLabel
                    text: banner.time
                }
            }
            Label {
                width: parent.width
                visible: banner.title !== ""
                textStyle: Theme.type.subheadline
                emphasized: true
                elide: Text.ElideRight
                text: banner.title
            }
            Label {
                width: parent.width
                visible: banner.body !== ""
                textStyle: Theme.type.subheadline
                wrapMode: Text.Wrap
                maximumLineCount: 2
                elide: Text.ElideRight
                text: banner.body
            }
            Label {
                width: parent.width
                visible: banner.note !== ""
                textStyle: Theme.type.caption1
                color: Theme.color.secondaryLabel
                elide: Text.ElideRight
                text: banner.note
            }

            // The actions, in equal parts of the card's width.
            Item {
                width: parent.width
                height: Theme.space.xs + buttons.height
                visible: buttonList.count > 0

                Row {
                    id: buttons

                    y: Theme.space.xs
                    spacing: Theme.space.xs

                    Repeater {
                        id: buttonList

                        model: banner.actions.slice(0, 3)

                        delegate: Rectangle {
                            id: button

                            required property var modelData
                            required property int index

                            objectName: "action" + index
                            width: (texts.width - (buttonList.count - 1) * buttons.spacing) / buttonList.count
                            height: Math.max(28, label.implicitHeight + Theme.space.xs)
                            radius: Theme.radius.control
                            color: area.pressed ? Theme.color.fill : Theme.color.tertiaryFill

                            Accessible.role: Accessible.Button
                            Accessible.name: modelData.label
                            Accessible.onPressAction: banner.actionChosen(modelData.key)

                            Label {
                                id: label

                                anchors.centerIn: parent
                                width: Math.min(implicitWidth, parent.width - 2 * Theme.space.xs)
                                textStyle: Theme.type.footnote
                                emphasized: true
                                elide: Text.ElideRight
                                text: button.modelData.label
                            }
                            MouseArea {
                                id: area

                                anchors.fill: parent
                                onClicked: banner.actionChosen(button.modelData.key)
                            }
                        }
                    }
                }
            }
        }

        DragHandler {
            target: null
            yAxis.enabled: false
            onActiveTranslationChanged: {
                if (active)
                    cardItem.dragOffset = Math.max(0, activeTranslation.x);
            }
            onActiveChanged: {
                if (active) {
                    cardItem.dragging = true;
                    return;
                }
                cardItem.dragging = false;
                // Far enough, and it goes on from where the finger left it.
                if (cardItem.dragOffset > Theme.space.xxl)
                    banner.dismiss();
                else
                    cardItem.dragOffset = 0;
            }
        }

        Rectangle {
            objectName: "closeButton"

            x: -Theme.space.xs
            y: -Theme.space.xs
            width: 22
            height: 22
            radius: Theme.radius.pill
            color: closeArea.pressed ? Theme.color.secondaryBackground : Theme.color.tertiaryBackground
            border.width: 1
            border.color: Theme.color.separator
            visible: banner.closable && banner.shown && banner.hovered

            Accessible.role: Accessible.Button
            Accessible.name: banner.closeText
            Accessible.onPressAction: banner.dismiss()

            Glyph {
                anchors.centerIn: parent
                name: "xmark"
                size: 10
                color: Theme.color.label
            }
            MouseArea {
                id: closeArea

                anchors.fill: parent
                onClicked: banner.dismiss()
            }
        }
    }

    Timer {
        id: timer

        interval: Math.max(1, banner.timeout)
        running: banner.shown && banner.timeout > 0 && !cardItem.dragging && !banner.hovered
        onTriggered: banner.dismiss()
    }
}
