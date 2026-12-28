// The board's header as it is on the board: two columns, pin 1 at the top
// left. One pin is chosen, with the mouse or with the arrow keys.
pragma ComponentBehavior: Bound
import QtQuick
import MFruit

FocusScope {
    id: header

    required property Bench bench
    readonly property int count: repeater.count

    signal picked()

    function pick(number) {
        if (number < 1 || number > count)
            return;
        bench.selected = number;
        picked();
    }

    implicitWidth: 320
    implicitHeight: card.height + Theme.space.xs + legend.height
    activeFocusOnTab: true

    Accessible.role: Accessible.List
    Accessible.name: "The pins of the header"

    Keys.onPressed: event => {
        const at = header.bench.selected;
        const to = event.key === Qt.Key_Home ? 1
                 : event.key === Qt.Key_End ? header.count
                 : event.key === Qt.Key_Down ? (at === 0 ? 1 : at + 2)
                 : event.key === Qt.Key_Up ? at - 2
                 : event.key === Qt.Key_Right ? (at % 2 === 1 ? at + 1 : 0)
                 : event.key === Qt.Key_Left ? (at % 2 === 0 ? at - 1 : 0)
                 : -100;
        if (to !== -100) {
            header.pick(to);
            event.accepted = true;
        }
    }

    Rectangle {
        id: card

        width: parent.width
        height: pins.height + 2 * Theme.space.xs
        radius: Theme.radius.card
        color: Theme.color.secondaryGroupedBackground

        Grid {
            id: pins

            anchors.centerIn: parent
            width: parent.width - 2 * Theme.space.xs
            columns: 2

            Repeater {
                id: repeater

                model: header.bench.pins

                PinCell {
                    width: pins.width / 2
                    chosen: header.bench.selected === number
                    focused: header.activeFocus
                    onClicked: {
                        header.forceActiveFocus(Qt.MouseFocusReason);
                        header.pick(number);
                    }
                }
            }
        }
    }

    component Mark: Row {
        id: mark

        property string text: ""
        property bool full: false
        property bool square: false

        spacing: Theme.space.xxs + 2

        Rectangle {
            anchors.verticalCenter: parent.verticalCenter
            width: mark.square ? 8 : 12
            height: width
            radius: mark.square ? 0 : 6
            rotation: mark.square ? 45 : 0
            antialiasing: true
            color: mark.full || mark.square ? Theme.color.tertiaryLabel : "transparent"
            border.width: mark.square ? 0 : 2
            border.color: Theme.color.tertiaryLabel
        }
        Label {
            textStyle: Theme.type.footnote
            color: Theme.color.secondaryLabel
            text: mark.text
        }
    }

    Row {
        id: legend

        anchors.top: card.bottom
        anchors.topMargin: Theme.space.xs
        anchors.horizontalCenter: parent.horizontalCenter
        spacing: Theme.space.lg

        Mark {
            text: "On"
            full: true
        }
        Mark {
            text: "Off"
        }
        Mark {
            text: "In use"
            square: true
        }
    }
}
