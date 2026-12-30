// A large card on the Discover page: an app, with a few words on why. The
// colour and the words are discover.json's.
import QtQuick
import QtQuick.Templates as T
import MFruit

T.AbstractButton {
    id: card

    property string heading: ""
    property string detail: ""
    property url iconSource: ""
    property color hue: Theme.color.indigo
    // The keyboard is on it.
    property bool current: false
    // The hue, darker where white words on it could not be read: 4.5 to 1, as
    // WCAG AA has it for small text.
    readonly property color deep: {
        const linear = c => c <= 0.03928 ? c / 12.92 : Math.pow((c + 0.055) / 1.055, 2.4);
        const contrast = c => 1.05 / (0.2126 * linear(c.r) + 0.7152 * linear(c.g) + 0.0722 * linear(c.b) + 0.05);
        let color = hue;
        while (contrast(color) < 4.5)
            color = Qt.darker(color, 1.05);
        return color;
    }

    implicitWidth: 320
    implicitHeight: 160
    // The page has the keyboard.
    focusPolicy: Qt.NoFocus

    Accessible.role: Accessible.Button
    Accessible.name: heading + ": " + text
    Accessible.description: detail

    background: Rectangle {
        radius: Theme.radius.panel
        gradient: Gradient {
            GradientStop {
                position: 0
                color: card.deep
            }
            GradientStop {
                position: 1
                color: Qt.darker(card.deep, 1.4)
            }
        }

        Rectangle {
            anchors.fill: parent
            radius: parent.radius
            visible: card.down
            color: Theme.color.highlight
        }
        Rectangle {
            anchors.fill: parent
            anchors.margins: -4
            radius: parent.radius + 4
            visible: card.current
            color: "transparent"
            border.width: 2
            border.color: Theme.color.focusRing
        }
    }

    contentItem: Item {
        Column {
            anchors.left: parent.left
            anchors.leftMargin: Theme.space.md
            anchors.right: icon.left
            anchors.rightMargin: Theme.space.sm
            anchors.verticalCenter: parent.verticalCenter
            spacing: Theme.space.xxs

            Label {
                width: parent.width
                textStyle: Theme.type.footnote
                emphasized: true
                color: "#ffffff"
                elide: Text.ElideRight
                text: card.heading
            }
            Label {
                objectName: "cardName"

                width: parent.width
                textStyle: Theme.type.title2
                emphasized: true
                color: "#ffffff"
                elide: Text.ElideRight
                text: card.text
            }
            Label {
                objectName: "cardText"

                width: parent.width
                textStyle: Theme.type.subheadline
                color: "#ffffff"
                wrapMode: Text.Wrap
                maximumLineCount: 3
                elide: Text.ElideRight
                text: card.detail
            }
        }
        AppIcon {
            id: icon

            anchors.right: parent.right
            anchors.rightMargin: Theme.space.md
            anchors.verticalCenter: parent.verticalCenter
            size: 72
            source: card.iconSource
            shaped: true
            name: card.text
            // The card takes the taps.
            enabled: false
        }
    }
}
