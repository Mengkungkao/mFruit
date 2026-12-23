// A notification as a banner: the app's icon and name, when, a title and up
// to two lines of text, on the regular material.
//
//     NotificationBanner {
//         appName: "Mail"; glyph: "bell"; iconColor: Theme.color.blue
//         title: "Ada Lovelace"; body: "The notes on the engine are ready."
//         timeout: 5000
//         onClicked: mail.open()
//     }
//
// show() slides it down into place with a small bounce; dismiss(), a swipe
// up, or timeout milliseconds after show() (0 keeps it) slide it away and
// emit dismissed. A tap emits clicked. Over the cached blurred wallpaper,
// give it the backdrop and its position in it, as for MaterialRect;
// otherwise it uses the material's almost opaque fallback.
import QtQuick

Item {
    id: banner

    property string appName: ""
    property string time: "now"
    property string title: ""
    property string body: ""
    property string glyph: "bell"
    property color iconColor: Theme.color.gray
    property url iconSource: ""
    property bool shown: true
    property int timeout: 0
    property Item backdrop: null
    property point backdropOffset: Qt.point(0, 0)
    readonly property alias card: cardItem

    signal clicked
    signal dismissed

    function show() {
        shown = true;
        // With no timeout it stays: restarting the timer would dismiss it
        // a millisecond later.
        if (timeout > 0)
            timer.restart();
    }

    function dismiss() {
        if (!shown)
            return;
        shown = false;
        dismissed();
    }

    implicitWidth: 380
    implicitHeight: Math.max(icon.height, texts.implicitHeight) + 2 * Theme.space.sm

    Accessible.role: Accessible.AlertMessage
    Accessible.name: appName + ": " + title
    Accessible.description: body

    Item {
        id: cardItem

        // How far a swipe has moved it up.
        property real dragOffset: 0

        // With Reduce Motion it only fades, in place.
        y: banner.shown || Theme.reduceMotion ? Math.min(0, dragOffset) : -(banner.height + Theme.space.lg)
        width: banner.width
        height: banner.height
        opacity: banner.shown ? 1 : 0

        Behavior on y {
            enabled: !drag.active
            Spring {
                preset: Theme.motion.bouncy
            }
        }
        Behavior on opacity {
            NumberAnimation {
                duration: Theme.motion.fade
            }
        }

        Rectangle {
            y: 2
            width: parent.width
            height: parent.height
            radius: Theme.radius.card
            color: Theme.color.shadow
        }

        MaterialRect {
            anchors.fill: parent
            radius: Theme.radius.card
            material: Theme.material.regular
            backdrop: banner.backdrop
            backdropOffset: Qt.point(banner.backdropOffset.x + cardItem.x, banner.backdropOffset.y + cardItem.y)
        }

        AppIcon {
            id: icon

            x: Theme.space.sm
            y: Theme.space.sm
            size: 36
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
                height: Theme.type.footnote.lineHeight

                Label {
                    width: parent.width - timeLabel.implicitWidth - Theme.space.xs
                    textStyle: Theme.type.footnote
                    color: Theme.color.secondaryLabel
                    elide: Text.ElideRight
                    text: banner.appName
                }
                Label {
                    id: timeLabel

                    anchors.right: parent.right
                    textStyle: Theme.type.footnote
                    color: Theme.color.secondaryLabel
                    text: banner.time
                }
            }
            Label {
                width: parent.width
                visible: banner.title !== ""
                textStyle: Theme.type.headline
                elide: Text.ElideRight
                text: banner.title
            }
            Label {
                width: parent.width
                visible: banner.body !== ""
                textStyle: Theme.type.subheadline
                wrapMode: Text.WordWrap
                maximumLineCount: 2
                elide: Text.ElideRight
                text: banner.body
            }
        }

        TapHandler {
            onTapped: banner.clicked()
        }

        DragHandler {
            id: drag

            target: null
            xAxis.enabled: false
            onActiveTranslationChanged: cardItem.dragOffset = activeTranslation.y
            onActiveChanged: {
                if (active)
                    return;
                if (cardItem.dragOffset < -Theme.space.xl)
                    banner.dismiss();
                cardItem.dragOffset = 0;
            }
        }
    }

    Timer {
        id: timer

        interval: Math.max(1, banner.timeout)
        running: banner.shown && banner.timeout > 0 && !drag.active
        onTriggered: banner.dismiss()
    }
}
