// NotificationBanner over the wallpaper: two in place, one with actions and
// a close button under the pointer, and one that slides in at the right.
import QtQuick
import MFruit

Column {
    spacing: Theme.space.xl

    SectionHeader {
        width: parent.width
        title: "Banners"
        subtitle: "NotificationBanner: the thick material over the blurred wallpaper. It slides in from the right "
                  + "edge without a bounce; a swipe to the right, its close button or its timeout sends it back. "
                  + "While the pointer is over it, it stays. Click “Show a banner” to see one arrive."
    }

    Stage {
        id: stage

        width: Math.min(parent.width, 800)
        height: 340
        wallpaper: true

        Column {
            id: banners

            x: Theme.space.lg
            y: Theme.space.lg
            width: 360
            spacing: Theme.space.sm

            NotificationBanner {
                width: parent.width
                appName: "Mail"
                time: "now"
                glyph: "bell"
                iconColor: Theme.color.blue
                title: "Ada Lovelace"
                body: "The notes on the engine are ready. I added the table of Bernoulli numbers at the end."
                backdrop: stage.backdrop
                backdropOffset: Qt.point(banners.x, banners.y + y)
            }
            NotificationBanner {
                width: parent.width
                closable: true
                appName: "Calendar"
                time: "2 min ago"
                glyph: "sun"
                iconColor: Theme.color.orange
                title: "Lunch in the park"
                body: "Today at 12:30"
                actions: [{ key: "accept", label: "Accept" }, { key: "decline", label: "Decline" }]
                backdrop: stage.backdrop
                backdropOffset: Qt.point(banners.x, banners.y + y)
                onDismissed: show()
            }
        }

        NotificationBanner {
            id: live

            x: stage.width - width - Theme.space.sm
            y: Theme.space.lg
            width: 360
            shown: false
            closable: true
            timeout: 4000
            appName: "Gallery"
            glyph: "checkmark"
            iconColor: Theme.color.green
            title: "Here it is"
            body: "It goes away by itself after four seconds, or swipe it to the right."
            backdrop: stage.backdrop
            backdropOffset: Qt.point(x, y)
        }
    }

    GroupedList {
        width: Math.min(parent.width, 480)

        ListRow {
            text: "Show a banner"
            glyph: "bell"
            glyphColor: Theme.color.red
            onClicked: live.show()
        }
    }
}
