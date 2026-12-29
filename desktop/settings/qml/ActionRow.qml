// A row that tells something and has a button at its end for what can be
// done about it. Tapping the rest of the row does nothing, so nothing is
// cleared or emptied by a finger that slipped.
//
//     ActionRow { text: "Bin"; value: "1.2 GB"; actionText: "Empty\u2026"; onActed: ask.open() }
//
// The button may be off (canAct) or not there (actionText ""). When it is
// pressed the row takes the keyboard, as the button may go off meanwhile.
pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Templates as T
import MFruit

InfoRow {
    id: row

    property string actionText: ""
    property bool canAct: true
    readonly property alias button: button

    signal acted()

    rightPadding: button.visible ? button.width + Theme.space.xs : Theme.space.md

    T.AbstractButton {
        id: button
        objectName: "actionButton"

        // As tall as the row for a finger; what shows is smaller.
        anchors.right: parent.right
        width: Math.max(Theme.space.touchTarget, label.implicitWidth + 2 * Theme.space.sm) + Theme.space.md
        height: row.height
        visible: row.actionText !== ""
        enabled: row.canAct
        text: row.actionText
        focusPolicy: Qt.TabFocus
        Accessible.role: Accessible.Button
        Accessible.name: row.actionText + " " + row.text
        onClicked: {
            row.forceActiveFocus();
            row.acted();
        }
        Keys.onReturnPressed: click()
        Keys.onEnterPressed: click()

        Rectangle {
            anchors.verticalCenter: parent.verticalCenter
            width: parent.width - Theme.space.md
            height: 28
            radius: height / 2
            color: button.down ? Theme.color.fill : Theme.color.tertiaryFill
            border.width: button.visualFocus ? 2 : 0
            border.color: Theme.color.focusRing

            Label {
                id: label

                anchors.centerIn: parent
                textStyle: Theme.type.subheadline
                emphasized: true
                color: button.enabled ? Theme.color.accent : Theme.color.tertiaryLabel
                text: button.text
            }
        }
    }
}
