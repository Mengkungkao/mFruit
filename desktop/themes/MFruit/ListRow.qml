// One row of a list: an optional icon, a title (text) with an optional
// subtitle, and on the right a value and an accessory.
//
//     ListRow { text: "Wi-Fi"; glyph: "wifi"; glyphColor: Theme.color.blue; value: "Home"; accessory: ListRow.Chevron }
//     ListRow { text: "Dark Mode"; accessory: ListRow.Toggle; checked: Theme.dark }
//     ListRow { text: "Large"; accessory: ListRow.Checkmark; checked: size === "large" }
//
// Accessories: None, Chevron (it opens something), Checkmark (shown when
// checked: one choice of several) and Toggle (a switch: the row is
// checkable and a tap anywhere on it flips checked and emits toggled).
//
// A value that has no room beside the title, as with larger text, goes under
// it, on as many lines as it takes.
//
// It is a Qt Quick Templates AbstractButton: it emits clicked, Space and
// Enter press it, and it is highlighted while pressed. In a GroupedList the
// highlight takes the card's rounded corners at the top and bottom row.
pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Templates as T

T.AbstractButton {
    id: row

    enum Accessory {
        None,
        Chevron,
        Checkmark,
        Toggle
    }

    property string subtitle: ""
    property string value: ""
    // The icon: a glyph on a small squircle of glyphColor, or a picture.
    property string glyph: ""
    property color glyphColor: Theme.color.gray
    property url iconSource: ""
    property int accessory: ListRow.None
    readonly property bool hasIcon: glyph !== "" || iconSource.toString() !== ""
    // Where the row is in its column, for the highlight's corners and the line.
    readonly property bool first: Positioner.isFirstItem
    readonly property bool last: Positioner.isLastItem

    // What the title and the value have together, and whether it is enough.
    readonly property real textRoom: availableWidth - (hasIcon ? icon.width + Theme.space.sm : 0)
                                     - (accessory === ListRow.None ? 0 : accessories.width + Theme.space.xs)
    readonly property bool stacked: value !== "" && availableWidth > 0
                                    && title.implicitWidth + Theme.space.xs + valueLabel.implicitWidth > textRoom

    checkable: accessory === ListRow.Toggle
    focusPolicy: Qt.TabFocus
    implicitWidth: 320
    implicitHeight: Math.max(Theme.space.touchTarget, texts.implicitHeight + 2 * Theme.space.sm)
    leftPadding: Theme.space.md
    rightPadding: Theme.space.md
    opacity: enabled ? 1 : 0.4

    Accessible.role: checkable ? Accessible.CheckBox : Accessible.Button
    Accessible.name: text
    Accessible.description: subtitle

    background: Rectangle {
        color: row.down ? Theme.color.highlight : "transparent"
        topLeftRadius: row.first ? Theme.radius.card : 0
        topRightRadius: row.first ? Theme.radius.card : 0
        bottomLeftRadius: row.last ? Theme.radius.card : 0
        bottomRightRadius: row.last ? Theme.radius.card : 0

        Rectangle {
            anchors.fill: parent
            color: "transparent"
            radius: Theme.radius.card
            border.width: 2
            border.color: Theme.color.focusRing
            visible: row.visualFocus
        }
    }

    contentItem: Item {
        implicitHeight: texts.implicitHeight

        AppIcon {
            id: icon

            anchors.verticalCenter: parent.verticalCenter
            visible: row.hasIcon
            size: 30
            glyph: row.glyph
            color: row.glyphColor
            source: row.iconSource
            // The row takes the taps.
            enabled: false
        }

        Column {
            id: texts

            anchors.left: row.hasIcon ? icon.right : parent.left
            anchors.leftMargin: row.hasIcon ? Theme.space.sm : 0
            anchors.right: trailing.left
            anchors.rightMargin: Theme.space.xs
            anchors.verticalCenter: parent.verticalCenter

            Label {
                id: title

                width: parent.width
                textStyle: Theme.type.body
                elide: Text.ElideRight
                text: row.text
            }
            Label {
                objectName: "valueUnder"

                width: parent.width
                visible: row.stacked
                textStyle: Theme.type.body
                color: Theme.color.secondaryLabel
                wrapMode: Text.Wrap
                text: row.stacked ? row.value : ""
            }
            Label {
                width: parent.width
                visible: row.subtitle !== ""
                textStyle: Theme.type.footnote
                color: Theme.color.secondaryLabel
                elide: Text.ElideRight
                text: row.subtitle
            }
        }

        Row {
            id: trailing

            anchors.right: parent.right
            anchors.verticalCenter: parent.verticalCenter
            spacing: Theme.space.xs

            Label {
                id: valueLabel

                anchors.verticalCenter: parent.verticalCenter
                visible: row.value !== "" && !row.stacked
                textStyle: Theme.type.body
                color: Theme.color.secondaryLabel
                text: row.value
            }
            Row {
                id: accessories

                anchors.verticalCenter: parent.verticalCenter

                Glyph {
                    anchors.verticalCenter: parent.verticalCenter
                    visible: row.accessory === ListRow.Chevron
                    name: "chevronRight"
                    size: 16
                    weight: 2.4
                    color: Theme.color.tertiaryLabel
                }
                Glyph {
                    objectName: "checkmark"
                    anchors.verticalCenter: parent.verticalCenter
                    visible: row.accessory === ListRow.Checkmark && row.checked
                    name: "checkmark"
                    size: 20
                    weight: 2.4
                    color: Theme.color.accent
                }
                Toggle {
                    id: toggle
                    objectName: "toggle"

                    anchors.verticalCenter: parent.verticalCenter
                    visible: row.accessory === ListRow.Toggle
                    focusPolicy: Qt.NoFocus
                    // Dragging or tapping the switch itself toggles the row.
                    onToggled: {
                        row.checked = checked;
                        row.toggled();
                    }

                    Binding on checked {
                        value: row.checked
                    }
                }
            }
        }
    }

    // The line under the row, from the text to the right edge.
    Rectangle {
        objectName: "separator"
        x: row.leftPadding + texts.x
        y: row.height - height
        width: row.width - x
        height: 1
        visible: !row.last
        color: Theme.color.separator
    }
}
