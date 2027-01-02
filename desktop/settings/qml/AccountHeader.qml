// Who is logged in, at the top of the list: their picture, as on the lock
// screen, their name, and a line under it. On a card of its own over the
// list, and without one in the sidebar (compact). It opens the page about
// them and the other people.
import QtQuick
import QtQuick.Templates as T
import MFruit

T.AbstractButton {
    id: header

    property bool compact: false
    // Its page is the one that is open beside the list.
    property bool current: false
    property string realName: Person.realName
    property string initials: Person.initials
    property url picture: Person.picture
    readonly property int pictureSize: compact ? 36 : 52
    readonly property int sidePadding: compact ? Theme.space.xs : Theme.space.md

    implicitHeight: Math.max(pictureSize, words.height) + 2 * (compact ? Theme.space.xxs : Theme.space.sm)
    focusPolicy: Qt.TabFocus

    Accessible.role: Accessible.Button
    Accessible.name: realName
    Accessible.description: detail.text

    background: Rectangle {
        radius: header.compact ? Theme.radius.control : Theme.radius.card
        color: header.down ? Theme.color.highlight
               : header.compact ? (header.current ? Theme.color.tertiaryFill : "transparent")
                                : Theme.color.secondaryGroupedBackground

        Rectangle {
            anchors.fill: parent
            visible: header.visualFocus
            radius: parent.radius
            color: "transparent"
            border.width: 2
            border.color: Theme.color.focusRing
        }
    }

    contentItem: Item {
        Avatar {
            id: avatar

            anchors.verticalCenter: parent.verticalCenter
            x: header.sidePadding
            width: header.pictureSize
            initials: header.initials
            picture: header.picture
        }

        Column {
            id: words

            anchors.verticalCenter: parent.verticalCenter
            x: avatar.x + avatar.width + Theme.space.sm
            width: parent.width - x - header.sidePadding - (chevron.visible ? chevron.width + Theme.space.xs : 0)

            Label {
                objectName: "accountName"

                width: parent.width
                textStyle: header.compact ? Theme.type.headline : Theme.type.title3
                elide: Text.ElideRight
                text: header.realName
            }
            Label {
                id: detail

                width: parent.width
                textStyle: header.compact ? Theme.type.footnote : Theme.type.subheadline
                color: Theme.color.secondaryLabel
                elide: Text.ElideRight
                text: "Your account"
            }
        }

        Glyph {
            id: chevron

            anchors.verticalCenter: parent.verticalCenter
            x: parent.width - width - header.sidePadding
            visible: !header.compact
            name: "chevronRight"
            size: 16
            color: Theme.color.tertiaryLabel
        }
    }
}
