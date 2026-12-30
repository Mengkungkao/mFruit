// Accessibility: larger text, zoom, more contrast, less motion, a larger
// pointer, and the on-screen keyboard for every text field.
//
// They are kept in GNOME's settings (AccessChoices): Settings and the other
// apps follow those about what they draw, and the shell has the compositor
// follow the rest, at once. labwc has the zoom itself and its shortcuts
// (mfruitos-session); it does not say whether it is on, so there is no switch.
pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Shapes
import MFruit

DetailPage {
    id: page

    required property AccessChoices access
    readonly property alias keyboard: screenKeyboard

    ScreenKeyboard {
        id: screenKeyboard
    }

    GroupedList {
        width: parent.width
        header: "Text Size"
        footer: page.access.available ? "For Settings, mFruit Store and most other apps. To make everything larger, the "
                                        + "status bar and the dock too, choose another scale in Display."
                : "The desktop\u2019s settings are not installed, so this page cannot change anything."

        FocusScope {
            id: textRow
            objectName: "item-text-size"

            readonly property bool last: Positioner.isLastItem

            width: parent.width
            implicitHeight: textColumn.height + 2 * Theme.space.sm
            enabled: page.access.available
            // The keyboard starts here.
            focus: true

            Column {
                id: textColumn

                x: Theme.space.md
                y: Theme.space.sm
                width: parent.width - 2 * x

                Item {
                    width: parent.width
                    // As high as the largest, so that the slider stays.
                    height: 36

                    // As text will be while the slider is still held.
                    Label {
                        objectName: "textSample"

                        anchors.verticalCenter: parent.verticalCenter
                        width: parent.width - percent.width - Theme.space.sm
                        elide: Text.ElideRight
                        font.pixelSize: Math.round(17 * textSlider.value)
                        text: "Text looks like this"
                    }
                    Label {
                        id: percent
                        objectName: "textPercent"

                        anchors.right: parent.right
                        anchors.verticalCenter: parent.verticalCenter
                        color: Theme.color.secondaryLabel
                        text: Math.round(100 * textSlider.value) + "%"
                    }
                }
                Slider {
                    id: textSlider
                    objectName: "textSlider"

                    // Once let go: a page that grows moves the slider away.
                    function keep() {
                        if (!pressed && value !== page.access.textScale)
                            page.access.textScale = value;
                    }

                    width: parent.width
                    focus: true
                    focusPolicy: Qt.StrongFocus
                    from: 1
                    to: 1.5
                    stepSize: 0.125
                    snapMode: Slider.SnapAlways
                    Accessible.name: "Text Size"
                    onMoved: keep()
                    onPressedChanged: keep()
                    Keys.onPressed: event => {
                        // Alt+Left goes back, as everywhere.
                        if (event.key === Qt.Key_Left && (event.modifiers & Qt.AltModifier)) {
                            event.accepted = true;
                            page.back();
                        }
                    }

                    Binding on value {
                        value: page.access.textScale
                        when: !textSlider.pressed
                        restoreMode: Binding.RestoreNone
                    }
                }
            }
        }
    }

    GroupedList {
        objectName: "item-zoom"

        width: parent.width
        header: "Zoom"
        footer: "Hold Super, the key with the Windows or Raspberry logo, and press the other, or turn the mouse wheel. "
                + "The screen follows the pointer."

        InfoRow {
            text: "Zoom In"
            value: "Super and +"
        }
        InfoRow {
            text: "Zoom Out"
            value: "Super and \u2212"
        }
        InfoRow {
            text: "Turn Off or On Again"
            value: "Super and 0"
        }
        ListRow {
            objectName: "item-zoom-lens"

            text: "Only Around the Pointer"
            accessory: ListRow.Toggle
            enabled: page.access.available
            onToggled: page.access.zoomLens = checked

            // The setting's word, after a tap as well.
            Binding on checked {
                value: page.access.zoomLens
            }
        }
    }

    GroupedList {
        width: parent.width
        header: "Vision"
        footer: "Increase Contrast makes text and edges stronger, and nothing see-through. With Reduce Motion things "
                + "fade in place of sliding."

        ListRow {
            objectName: "item-contrast"

            text: "Increase Contrast"
            accessory: ListRow.Toggle
            enabled: page.access.available
            onToggled: page.access.highContrast = checked

            Binding on checked {
                value: page.access.highContrast
            }
        }
        ListRow {
            objectName: "item-motion"

            text: "Reduce Motion"
            accessory: ListRow.Toggle
            enabled: page.access.available
            onToggled: page.access.reduceMotion = checked

            Binding on checked {
                value: page.access.reduceMotion
            }
        }
    }

    GroupedList {
        objectName: "item-pointer"

        width: parent.width
        header: "Pointer Size"
        footer: "An app that is open may keep the old size until it is opened again."

        ChoiceGrid {
            enabled: page.access.available
            tileWidth: 110
            leastColumns: 4
            spacing: Theme.space.sm
            model: [{ size: 24, text: "Normal" }, { size: 36, text: "Large" }, { size: 48, text: "Larger" },
                    { size: 72, text: "Largest" }]

            delegate: ChoiceTile {
                id: tile

                required property var modelData

                objectName: "pointer-" + modelData.size
                width: (parent?.parent as ChoiceGrid)?.cellWidth ?? 110
                text: modelData.text
                checked: page.access.pointerSize === modelData.size
                onClicked: page.access.pointerSize = modelData.size

                contentItem: Column {
                    spacing: Theme.space.xs

                    Item {
                        width: parent.width
                        height: 72

                        // An arrow, as high as the pointer's: Adwaita's fills
                        // about two thirds of its size.
                        Shape {
                            readonly property real scaling: tile.modelData.size * 0.72 / 20

                            anchors.centerIn: parent
                            width: 14 * scaling
                            height: 20 * scaling
                            preferredRendererType: Shape.CurveRenderer

                            ShapePath {
                                scale: Qt.size(tile.modelData.size * 0.72 / 20, tile.modelData.size * 0.72 / 20)
                                strokeWidth: 1.5
                                strokeColor: "#ffffff"
                                fillColor: "#000000"
                                joinStyle: ShapePath.RoundJoin

                                PathSvg {
                                    path: "M1 1 L1 16.5 L4.8 13 L7.4 19 L10 17.9 L7.5 12 L12.8 12 Z"
                                }
                            }
                        }
                    }
                    Label {
                        width: parent.width
                        horizontalAlignment: Text.AlignHCenter
                        textStyle: Theme.type.footnote
                        emphasized: tile.checked
                        color: tile.checked ? Theme.color.accent : Theme.color.secondaryLabel
                        elide: Text.ElideRight
                        text: tile.text
                    }
                }
            }
        }
    }

    GroupedList {
        width: parent.width
        header: "On-Screen Keyboard"
        footer: page.keyboard.offered ? "Otherwise it opens by itself only while no keyboard is connected."
                : "The on-screen keyboard is turned off for this computer. raspi-config turns it on, under Display."

        ListRow {
            objectName: "item-keyboard"

            text: "Open for Every Text Field"
            accessory: ListRow.Toggle
            enabled: page.access.available && page.keyboard.offered
            onToggled: page.access.keyboardAlways = checked

            Binding on checked {
                value: page.access.keyboardAlways
            }
        }
    }
}
