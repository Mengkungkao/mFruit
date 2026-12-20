// The spring presets and durations, moving. With Reduce Motion on, the dots
// jump and only the fade still animates.
pragma ComponentBehavior: Bound
import QtQuick
import MFruit

Column {
    id: section

    // Moves only while it is on screen.
    property bool active: true
    property bool flipped: false

    spacing: Theme.space.xl

    Timer {
        interval: 1400
        running: section.active
        repeat: true
        onTriggered: section.flipped = !section.flipped
    }

    SectionHeader {
        width: parent.width
        title: "Motion"
        subtitle: Theme.reduceMotion
                  ? "Reduce Motion is on: springs and movements land at once; fades keep their time."
                  : "Springs are set by response (seconds per swing) and damping ratio (1: no overshoot)."
    }

    Rectangle {
        width: parent.width
        height: rows.height + 2 * Theme.space.xs
        radius: Theme.radius.card
        color: Theme.color.secondaryGroupedBackground

        Column {
            id: rows

            y: Theme.space.xs
            width: parent.width

            Repeater {
                model: Theme.motion.springs

                Item {
                    id: springRow

                    required property int index
                    required property SpringPreset modelData

                    width: rows.width
                    height: 64

                    Column {
                        x: Theme.space.md
                        width: 260
                        anchors.verticalCenter: parent.verticalCenter

                        Label {
                            textStyle: Theme.type.headline
                            text: springRow.modelData.name
                        }
                        Label {
                            textStyle: Theme.type.caption1
                            color: Theme.color.secondaryLabel
                            text: "response " + springRow.modelData.response + " s · damping "
                                  + springRow.modelData.dampingRatio + " · overshoot "
                                  + (springRow.modelData.overshoot * 100).toFixed(1) + " %"
                        }
                    }

                    Rectangle {
                        id: track

                        x: 300
                        width: parent.width - x - Theme.space.xl
                        height: 8
                        anchors.verticalCenter: parent.verticalCenter
                        radius: Theme.radius.pill
                        color: Theme.color.tertiaryFill

                        Rectangle {
                            width: 28
                            height: 28
                            radius: Theme.radius.pill
                            anchors.verticalCenter: parent.verticalCenter
                            x: section.flipped ? track.width - width : 0
                            color: Theme.color.accent

                            Behavior on x {
                                Spring {
                                    preset: springRow.modelData
                                }
                            }
                        }
                    }

                    Rectangle {
                        visible: springRow.index > 0
                        x: Theme.space.md
                        width: parent.width - Theme.space.md
                        height: 1
                        color: Theme.color.separator
                    }
                }
            }
        }
    }

    Rectangle {
        width: parent.width
        height: durations.height + 2 * Theme.space.xs
        radius: Theme.radius.card
        color: Theme.color.secondaryGroupedBackground

        Column {
            id: durations

            y: Theme.space.xs
            width: parent.width

            Repeater {
                model: [
                    { name: "fast", value: Theme.motion.fast, fade: false },
                    { name: "medium", value: Theme.motion.medium, fade: false },
                    { name: "slow", value: Theme.motion.slow, fade: false },
                    { name: "fade", value: Theme.motion.fade, fade: true }
                ]

                Item {
                    id: durationRow

                    required property int index
                    required property var modelData

                    width: durations.width
                    height: 56

                    Column {
                        x: Theme.space.md
                        width: 260
                        anchors.verticalCenter: parent.verticalCenter

                        Label {
                            textStyle: Theme.type.headline
                            text: durationRow.modelData.name
                        }
                        Label {
                            textStyle: Theme.type.caption1
                            color: Theme.color.secondaryLabel
                            text: durationRow.modelData.value + " ms"
                                  + (durationRow.modelData.fade ? " · kept with Reduce Motion" : " · ease out")
                        }
                    }

                    Rectangle {
                        id: lane

                        x: 300
                        width: parent.width - x - Theme.space.xl
                        height: 8
                        anchors.verticalCenter: parent.verticalCenter
                        radius: Theme.radius.pill
                        color: durationRow.modelData.fade ? "transparent" : Theme.color.tertiaryFill

                        Rectangle {
                            width: 28
                            height: 28
                            radius: durationRow.modelData.fade ? Theme.radius.xs : Theme.radius.pill
                            anchors.verticalCenter: parent.verticalCenter
                            x: durationRow.modelData.fade ? (lane.width - width) / 2
                                                          : (section.flipped ? lane.width - width : 0)
                            opacity: durationRow.modelData.fade && section.flipped ? 0.15 : 1
                            color: Theme.color.accent

                            Behavior on x {
                                NumberAnimation {
                                    duration: durationRow.modelData.value
                                    easing.type: Theme.motion.easeOut
                                }
                            }
                            Behavior on opacity {
                                NumberAnimation {
                                    duration: Theme.motion.fade
                                    easing.type: Theme.motion.easeInOut
                                }
                            }
                        }
                    }

                    Rectangle {
                        visible: durationRow.index > 0
                        x: Theme.space.md
                        width: parent.width - Theme.space.md
                        height: 1
                        color: Theme.color.separator
                    }
                }
            }
        }
    }
}
