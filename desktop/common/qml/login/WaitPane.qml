// After too many wrong passcodes or passwords: that the next one has to wait,
// and how long still (TryWait), in the place of what would be typed.
//
//     WaitPane { remaining: waits.passcode; takes: waits.passcodeTakes
//                other: qsTr("Use Password"); onUseOther: screen.usePassword(true) }
//
// other is the line to what can be typed meanwhile, or empty. Where there is
// room, a ring empties around a lock. It fades in and out by itself, as long
// as some of it remains, and keeps its last words while it goes.
import QtQuick
import QtQuick.Shapes
import MFruit

FocusScope {
    id: pane

    property int remaining: 0
    property int takes: 0
    property string other: ""
    property real room: 1000

    readonly property bool held: remaining > 0
    readonly property int ringSize: 92
    readonly property bool ringShown: room >= ringSize + 2 * Theme.space.md + 60 + Theme.space.touchTarget
    property real share: 0

    signal useOther

    // "1 hour 20 minutes": never less than it is.
    function spoken(seconds: int): string {
        if (seconds < 60)
            return seconds === 1 ? qsTr("1 second") : qsTr("%1 seconds").arg(seconds);
        const all = Math.ceil(seconds / 60);
        const hours = Math.floor(all / 60);
        const minutes = all % 60;
        const big = hours === 0 ? "" : hours === 1 ? qsTr("1 hour") : qsTr("%1 hours").arg(hours);
        const small = minutes === 0 ? "" : minutes === 1 ? qsTr("1 minute") : qsTr("%1 minutes").arg(minutes);
        return big !== "" && small !== "" ? qsTr("%1 %2").arg(big).arg(small) : big + small;
    }

    onRemainingChanged: {
        if (remaining <= 0)
            return;
        share = takes > 0 ? remaining / takes : 1;
        detail.text = qsTr("Try again in %1").arg(spoken(remaining));
    }

    implicitWidth: 300
    implicitHeight: column.height
    enabled: held
    opacity: held ? 1 : 0
    visible: opacity > 0

    Accessible.role: Accessible.StaticText
    Accessible.name: title.text + ". " + detail.text

    Behavior on opacity {
        NumberAnimation { duration: Theme.motion.fade }
    }

    Column {
        id: column

        width: parent.width
        spacing: Theme.space.md

        Item {
            objectName: "waitRing"
            anchors.horizontalCenter: parent.horizontalCenter
            width: pane.ringSize
            height: width
            visible: pane.ringShown

            Shape {
                anchors.fill: parent
                preferredRendererType: Shape.CurveRenderer

                ShapePath {
                    strokeWidth: 5
                    strokeColor: Theme.color.fill
                    fillColor: "transparent"
                    PathAngleArc {
                        centerX: pane.ringSize / 2; centerY: pane.ringSize / 2
                        radiusX: pane.ringSize / 2 - 3; radiusY: radiusX
                        startAngle: 0; sweepAngle: 360
                    }
                }
                ShapePath {
                    strokeWidth: 5
                    strokeColor: Theme.color.accent
                    fillColor: "transparent"
                    capStyle: ShapePath.RoundCap
                    PathAngleArc {
                        centerX: pane.ringSize / 2; centerY: pane.ringSize / 2
                        radiusX: pane.ringSize / 2 - 3; radiusY: radiusX
                        startAngle: -90; sweepAngle: 360 * pane.share
                    }
                }
            }

            Glyph {
                anchors.centerIn: parent
                name: "lock"
                color: Theme.color.label
                size: 32
            }
        }

        Column {
            id: words

            width: parent.width
            spacing: Theme.space.xs / 2

            Label {
                id: title

                objectName: "waitTitle"
                width: parent.width
                horizontalAlignment: Text.AlignHCenter
                textStyle: pane.ringShown ? Theme.type.title2 : Theme.type.headline
                text: qsTr("Locked")
            }
            Label {
                id: detail

                objectName: "waitText"
                width: parent.width
                horizontalAlignment: Text.AlignHCenter
                wrapMode: Text.Wrap
                textStyle: Theme.type.callout
                color: Theme.color.secondaryLabel
            }
        }

        LinkButton {
            objectName: "waitOther"
            anchors.horizontalCenter: parent.horizontalCenter
            focus: true
            visible: pane.other !== ""
            text: pane.other
            onClicked: pane.useOther()
        }
    }
}
