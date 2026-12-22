// NotificationBanner over the wallpaper: two in place, and one that slides in.
import QtQuick
import MFruit

Column {
    spacing: Theme.space.xl

    SectionHeader {
        width: parent.width
        title: "Banners"
        subtitle: "NotificationBanner: the regular material over the blurred wallpaper. It springs in with a small "
                  + "bounce; a swipe up, or its timeout, sends it away. Tap “Show a banner” to see one arrive."
    }

    Stage {
        id: stage

        width: Math.min(parent.width, 720)
        height: 300
        wallpaper: true

        Column {
            id: banners

            x: (stage.width - width) / 2
            y: Theme.space.lg
            width: 400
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
                appName: "Power"
                time: "2 min ago"
                glyph: "sun"
                iconColor: Theme.color.orange
                title: "Battery low"
                body: "5 % left."
                backdrop: stage.backdrop
                backdropOffset: Qt.point(banners.x, banners.y + y)
            }
        }

        NotificationBanner {
            id: live

            x: (stage.width - width) / 2
            y: Theme.space.lg
            width: 400
            shown: false
            timeout: 4000
            appName: "Gallery"
            glyph: "checkmark"
            iconColor: Theme.color.green
            title: "Here it is"
            body: "It goes away by itself after four seconds, or swipe it up."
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
