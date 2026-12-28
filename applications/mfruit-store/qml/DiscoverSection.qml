// Some apps on the Discover page under a title: two lines of them, or three
// apps where there is one column; and See All, for their category.
pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Templates as T
import MFruit

Item {
    id: section

    property string title: ""
    // For See All; "" for none.
    property string category: ""
    property AppPicks apps: null
    property int columns: 1
    // The app that the keyboard is on, or -1.
    property int current: -1
    readonly property int shown: apps === null ? 0 : Math.min(apps.count, columns === 1 ? 3 : 2 * columns)
    readonly property real cellWidth: Math.floor(width / columns)
    readonly property real cellHeight: 80

    // An app was tapped, or its page is wanted.
    signal opened(int index)
    signal got(string appId)
    signal cancelled(string appId)
    signal launched(string appId)
    signal allWanted()

    // The button of an app.
    function act(index) {
        const cell = cells.itemAt(index) as AppCell;
        if (cell !== null)
            cell.act();
    }

    implicitHeight: head.height + Math.ceil(shown / columns) * cellHeight + Theme.space.md

    Item {
        id: head

        x: Theme.space.xs
        width: parent.width - 2 * x
        height: Theme.space.touchTarget

        Label {
            anchors.left: parent.left
            anchors.right: seeAll.visible ? seeAll.left : parent.right
            anchors.rightMargin: Theme.space.sm
            anchors.verticalCenter: parent.verticalCenter
            textStyle: Theme.type.title3
            emphasized: true
            elide: Text.ElideRight
            text: section.title
            Accessible.role: Accessible.Heading
        }
        T.AbstractButton {
            id: seeAll
            objectName: "seeAll"

            // Its words end where the apps do.
            anchors.right: parent.right
            anchors.rightMargin: -rightPadding
            width: implicitContentWidth + leftPadding + rightPadding
            height: parent.height
            leftPadding: Theme.space.xs
            rightPadding: Theme.space.xs
            visible: section.category !== ""
            focusPolicy: Qt.TabFocus
            text: "See All"
            onClicked: section.allWanted()
            Keys.onReturnPressed: click()
            Keys.onEnterPressed: click()

            Accessible.role: Accessible.Button
            Accessible.name: text + ", " + section.title

            background: Rectangle {
                radius: Theme.radius.control
                color: "transparent"
                border.width: seeAll.visualFocus ? 2 : 0
                border.color: Theme.color.focusRing
            }
            contentItem: Label {
                verticalAlignment: Text.AlignVCenter
                opacity: seeAll.down ? 0.4 : 1
                textStyle: Theme.type.body
                color: Theme.color.accent
                text: seeAll.text
            }
        }
    }

    Repeater {
        id: cells

        model: section.apps

        delegate: AppCell {
            x: index % section.columns * section.cellWidth
            y: head.height + Math.floor(index / section.columns) * section.cellHeight
            width: section.cellWidth
            height: section.cellHeight
            visible: index < section.shown
            current: index === section.current
            onClicked: section.opened(index)
            onOpened: section.opened(index)
            onGot: section.got(appId)
            onCancelled: section.cancelled(appId)
            onLaunched: section.launched(appId)
        }
    }
}
