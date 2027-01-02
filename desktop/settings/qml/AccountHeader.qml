// Who is logged in, at the top of the list: a round picture with their
// initials, as on the lock screen, their name, and a line under it. On a card
// of its own over the list, and without one in the sidebar (compact).
//
// It opens nothing yet: its place is kept for the page about the account.
import QtQuick
import MFruit

Item {
    id: header

    property bool compact: false
    property string realName: Person.realName
    property string initials: Person.initials
    readonly property int pictureSize: compact ? 36 : 52
    readonly property int padding: compact ? Theme.space.xs : Theme.space.md

    implicitHeight: Math.max(pictureSize, words.height) + 2 * (compact ? Theme.space.xxs : Theme.space.sm)

    Accessible.role: Accessible.StaticText
    Accessible.name: realName
    Accessible.description: detail.text

    Rectangle {
        anchors.fill: parent
        visible: !header.compact
        radius: Theme.radius.card
        color: Theme.color.secondaryGroupedBackground
    }

    Rectangle {
        id: picture

        anchors.verticalCenter: parent.verticalCenter
        x: header.padding
        width: header.pictureSize
        height: width
        radius: width / 2
        gradient: Gradient {
            GradientStop { position: 0; color: Theme.color.orange }
            GradientStop { position: 1; color: Theme.color.accent }
        }

        Text {
            anchors.centerIn: parent
            font.family: "Inter Display"
            font.pixelSize: Math.round(header.pictureSize * 0.4)
            font.weight: Font.DemiBold
            color: "white"
            text: header.initials
        }
    }

    Column {
        id: words

        anchors.verticalCenter: parent.verticalCenter
        x: picture.x + picture.width + Theme.space.sm
        width: parent.width - x - header.padding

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
}
