// A slider, horizontal or vertical, with an optional glyph at each end:
//
//     Slider { from: 0; to: 100; value: 40; startGlyph: "speaker"; onMoved: volume = value }
//
// It is a Qt Quick Templates Slider: arrow keys move it by stepSize (or a
// tenth of the range), screen readers know it, and value is clamped to
// from..to. The groove fills with the accent from the start to the knob;
// vertical sliders start at the bottom.
import QtQuick
import QtQuick.Templates as T

T.Slider {
    id: control

    property string startGlyph: ""
    property string endGlyph: ""
    readonly property int glyphSize: 20
    readonly property int glyphSpace: glyphSize + Theme.space.xs

    implicitWidth: horizontal ? 240 : Theme.space.touchTarget
    implicitHeight: horizontal ? Theme.space.touchTarget : 200
    leftPadding: horizontal && startGlyph !== "" ? glyphSpace : 0
    rightPadding: horizontal && endGlyph !== "" ? glyphSpace : 0
    topPadding: vertical && endGlyph !== "" ? glyphSpace : 0
    bottomPadding: vertical && startGlyph !== "" ? glyphSpace : 0

    background: Item {
        implicitWidth: control.implicitWidth
        implicitHeight: control.implicitHeight
        opacity: control.enabled ? 1 : 0.4

        Glyph {
            x: control.horizontal ? 0 : (parent.width - width) / 2
            y: control.horizontal ? (parent.height - height) / 2 : parent.height - height
            visible: control.startGlyph !== ""
            name: control.startGlyph
            size: control.glyphSize
            color: Theme.color.secondaryLabel
        }
        Glyph {
            x: control.horizontal ? parent.width - width : (parent.width - width) / 2
            y: control.horizontal ? (parent.height - height) / 2 : 0
            visible: control.endGlyph !== ""
            name: control.endGlyph
            size: control.glyphSize
            color: Theme.color.secondaryLabel
        }

        Rectangle {
            id: groove
            objectName: "groove"

            x: control.leftPadding + (control.horizontal ? 0 : (control.availableWidth - width) / 2)
            y: control.topPadding + (control.horizontal ? (control.availableHeight - height) / 2 : 0)
            width: control.horizontal ? control.availableWidth : 4
            height: control.horizontal ? 4 : control.availableHeight
            radius: Theme.radius.pill
            color: Theme.color.fill

            Rectangle {
                objectName: "fill"
                y: control.horizontal ? 0 : control.visualPosition * parent.height
                width: control.horizontal ? control.visualPosition * parent.width : parent.width
                height: control.horizontal ? parent.height : (1 - control.visualPosition) * parent.height
                radius: Theme.radius.pill
                color: Theme.color.accent
            }
        }
    }

    handle: Item {
        x: control.leftPadding + (control.horizontal
            ? control.visualPosition * (control.availableWidth - width)
            : (control.availableWidth - width) / 2)
        y: control.topPadding + (control.horizontal
            ? (control.availableHeight - height) / 2
            : control.visualPosition * (control.availableHeight - height))
        implicitWidth: 28
        implicitHeight: 28
        opacity: control.enabled ? 1 : 0.4

        Rectangle {
            anchors.fill: parent
            anchors.margins: -3
            radius: Theme.radius.pill
            color: "transparent"
            border.width: 2
            border.color: Theme.color.focusRing
            visible: control.visualFocus
        }
        Rectangle {
            y: 1
            width: parent.width
            height: parent.height
            radius: Theme.radius.pill
            color: Theme.color.shadow
        }
        // White in light and in dark, as the Toggle's knob.
        Rectangle {
            anchors.fill: parent
            radius: Theme.radius.pill
            color: "#ffffff"
            border.width: 1
            border.color: Theme.color.separator
            scale: control.pressed ? 1.1 : 1

            Behavior on scale {
                Spring {
                    preset: Theme.motion.snappy
                    epsilon: 0.001
                }
            }
        }
    }
}
