// The bar at the top of a page: a back button with the title of the page it
// goes back to, and the page's title in the middle. A line under it shows
// once the page's content has scrolled under it.
//
//     NavigationBar { title: "Wi-Fi"; backTitle: "Settings"; onBack: navigator.back() }
import QtQuick
import QtQuick.Templates as T
import MFruit

Item {
    id: bar

    property string title: ""
    property bool titleShown: true
    // The back button's text; with none, there is no back button.
    property string backTitle: ""
    property bool lineShown: false

    signal back()

    implicitHeight: 52

    Rectangle {
        anchors.fill: parent
        color: Theme.color.groupedBackground
    }

    T.AbstractButton {
        id: backButton
        objectName: "backButton"

        x: Theme.space.xs
        height: parent.height
        width: Math.min(implicitContentWidth + leftPadding + rightPadding, bar.width / 3)
        visible: bar.backTitle !== ""
        leftPadding: Theme.space.xxs
        rightPadding: Theme.space.xs
        focusPolicy: Qt.TabFocus
        text: bar.backTitle

        Accessible.role: Accessible.Button
        Accessible.name: "Back to " + bar.backTitle

        onClicked: bar.back()

        contentItem: Row {
            spacing: Theme.space.xxs
            opacity: backButton.down ? 0.4 : 1

            Glyph {
                anchors.verticalCenter: parent.verticalCenter
                name: "chevronLeft"
                size: 22
                weight: 2.6
                color: Theme.color.accent
            }
            Label {
                anchors.verticalCenter: parent.verticalCenter
                width: Math.min(implicitWidth, bar.width / 3 - 40)
                textStyle: Theme.type.body
                color: Theme.color.accent
                elide: Text.ElideRight
                text: backButton.text
            }
        }

        background: Rectangle {
            color: "transparent"
            radius: Theme.radius.control
            border.width: 2
            border.color: Theme.color.focusRing
            visible: backButton.visualFocus
        }
    }

    Label {
        objectName: "barTitle"

        anchors.centerIn: parent
        width: Math.min(implicitWidth, bar.width - 2 * (backButton.visible ? backButton.width : 0) - Theme.space.xl)
        horizontalAlignment: Text.AlignHCenter
        textStyle: Theme.type.headline
        elide: Text.ElideRight
        text: bar.title
        opacity: bar.titleShown ? 1 : 0

        Behavior on opacity {
            NumberAnimation {
                duration: Theme.motion.fade
            }
        }
    }

    Rectangle {
        anchors.bottom: parent.bottom
        width: parent.width
        height: 1
        color: Theme.color.separator
        opacity: bar.lineShown ? 1 : 0

        Behavior on opacity {
            NumberAnimation {
                duration: Theme.motion.fade
            }
        }
    }
}
