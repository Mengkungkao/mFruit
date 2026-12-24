// A sheet: a card that slides up from the bottom over a dimmed background,
// for a task that belongs to the screen under it. A grabber and a title bar
// with Cancel and Done at the top; your content below.
//
//     Sheet {
//         id: editor
//         title: "New Note"
//         cancelText: "Cancel"
//         doneText: "Done"
//         onAccepted: notes.add(field.text)
//         SearchField { id: field; x: Theme.space.md; width: parent.width - 2 * Theme.space.md }
//     }
//     ... editor.open()
//
// It fills its parent: put it last in the window or page. It covers detent
// of the parent's height, at most 640 pixels wide. Done calls accept();
// while doneEnabled is false it is greyed out and does nothing. Cancel,
// Escape, a tap on the dimmed background or a drag down on the title bar
// call reject(). With Reduce Motion it fades instead of sliding.
import QtQuick

FocusScope {
    id: sheet

    property string title: ""
    property string cancelText: ""
    property string doneText: ""
    // Done can be pressed: false greys it out, until what the sheet asks
    // for is filled in.
    property bool doneEnabled: true
    // The part of the parent's height it covers, from 0 to 1.
    property real detent: 0.6
    property bool opened: false
    // The content, under the title bar.
    default property alias content: body.data
    readonly property alias panel: panelItem

    signal accepted
    signal rejected

    function open() {
        opened = true;
        forceActiveFocus();
    }

    function close() {
        // With Reduce Motion it fades out where it is, then leaves.
        if (opened && Theme.reduceMotion) {
            panelItem.holding = true;
            hold.restart();
        }
        opened = false;
    }

    function accept() {
        if (!doneEnabled)
            return;
        close();
        accepted();
    }

    function reject() {
        close();
        rejected();
    }

    anchors.fill: parent
    visible: opened || scrim.opacity > 0.001 || (panelItem.opacity > 0.001 && panelItem.y < height - 0.5)
    Keys.onEscapePressed: reject()

    Rectangle {
        id: scrim

        anchors.fill: parent
        color: Theme.color.scrim
        opacity: sheet.opened ? 1 : 0

        Behavior on opacity {
            NumberAnimation {
                duration: Theme.motion.fade
            }
        }

        MouseArea {
            anchors.fill: parent
            enabled: sheet.opened
            hoverEnabled: true
            acceptedButtons: Qt.AllButtons
            onWheel: wheel => wheel.accepted = true
            onClicked: sheet.reject()
        }
    }

    Item {
        id: panelItem

        readonly property real restY: sheet.height - height
        // How far the title bar has been dragged down.
        property real dragOffset: 0
        // Fading out in place, with Reduce Motion.
        property bool holding: false

        x: Math.round((sheet.width - width) / 2)
        y: sheet.opened || holding ? restY + dragOffset : sheet.height
        width: Math.min(sheet.width, 640)
        height: Math.round(sheet.height * Math.max(0, Math.min(1, sheet.detent)))
        opacity: sheet.opened || !Theme.reduceMotion ? 1 : 0

        Behavior on y {
            enabled: !drag.active
            Spring {
                preset: Theme.motion.gentle
            }
        }
        Behavior on opacity {
            NumberAnimation {
                duration: Theme.motion.fade
            }
        }

        Timer {
            id: hold

            interval: Theme.motion.fade
            onTriggered: panelItem.holding = false
        }

        // Takes the taps that would go through to the dimmed background.
        MouseArea {
            anchors.fill: parent
            hoverEnabled: true
            acceptedButtons: Qt.AllButtons
            onWheel: wheel => wheel.accepted = true
        }

        Rectangle {
            anchors.fill: parent
            topLeftRadius: Theme.radius.sheet
            topRightRadius: Theme.radius.sheet
            color: Theme.material.thick.fallback
            border.width: 1
            border.color: Theme.material.thick.border
        }

        Item {
            id: titleBar

            width: parent.width
            height: Theme.space.md + Theme.space.touchTarget

            Rectangle {
                anchors.horizontalCenter: parent.horizontalCenter
                y: Theme.space.xs
                width: 36
                height: 5
                radius: Theme.radius.pill
                color: Theme.color.tertiaryLabel
            }

            Label {
                id: cancelLabel

                x: Theme.space.md
                y: Theme.space.md
                height: Theme.space.touchTarget
                visible: sheet.cancelText !== ""
                textStyle: Theme.type.body
                color: Theme.color.accent
                text: sheet.cancelText

                Accessible.role: Accessible.Button
                Accessible.name: text

                TapHandler {
                    onTapped: sheet.reject()
                }
            }
            Label {
                id: titleLabel

                // Room for the wider of the two buttons, on both sides, so the title stays centred.
                readonly property real sideWidth: Math.max(cancelLabel.visible ? cancelLabel.implicitWidth : 0,
                                                           doneLabel.visible ? doneLabel.implicitWidth : 0) + Theme.space.xs

                x: Theme.space.md + titleLabel.sideWidth
                y: Theme.space.md
                width: parent.width - 2 * x
                height: Theme.space.touchTarget
                textStyle: Theme.type.headline
                horizontalAlignment: Text.AlignHCenter
                elide: Text.ElideRight
                text: sheet.title
            }
            Label {
                id: doneLabel

                x: parent.width - width - Theme.space.md
                y: Theme.space.md
                height: Theme.space.touchTarget
                visible: sheet.doneText !== ""
                textStyle: Theme.type.body
                emphasized: true
                color: sheet.doneEnabled ? Theme.color.accent : Theme.color.tertiaryLabel
                text: sheet.doneText

                Accessible.role: Accessible.Button
                Accessible.name: text

                TapHandler {
                    enabled: sheet.doneEnabled
                    onTapped: sheet.accept()
                }
            }

            DragHandler {
                id: drag

                target: null
                xAxis.enabled: false
                onActiveTranslationChanged: panelItem.dragOffset = Math.max(0, activeTranslation.y)
                onActiveChanged: {
                    if (active)
                        return;
                    if (panelItem.dragOffset > panelItem.height / 4)
                        sheet.reject();
                    panelItem.dragOffset = 0;
                }
            }
        }

        Item {
            id: body

            anchors.top: titleBar.bottom
            anchors.bottom: parent.bottom
            width: parent.width
            clip: true
        }
    }
}
