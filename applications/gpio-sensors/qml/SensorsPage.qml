// What is on the I2C bus, and the sensor that is chosen, read once a second.
pragma ComponentBehavior: Bound
import QtQuick
import MFruit

FocusScope {
    id: page

    required property Bench bench
    readonly property I2c i2c: bench.i2c
    // The device that is read, as the scan has it.
    readonly property var device: i2c.devices.find(device => device.address === i2c.address) ?? null

    readonly property var scanProblems: ({
        stuck: "The I2C bus does not answer. Its wires may be the wrong way round, or touch each other.",
        denied: "This account may not use I2C.",
        "no-bus": "I2C is not there. Look in Settings > Raspberry Pi.",
        error: "I2C could not be scanned. Try it again."
    })

    Flickable {
        anchors.fill: parent
        contentWidth: width
        contentHeight: column.y + column.height + Theme.space.lg
        boundsBehavior: Flickable.StopAtBounds
        clip: true

        Column {
            id: column

            anchors.horizontalCenter: parent.horizontalCenter
            y: Theme.space.xs
            width: Math.min(560, page.width - 2 * Theme.space.margin)
            spacing: Theme.space.lg

            Column {
                objectName: "i2cOff"

                width: parent.width
                topPadding: Theme.space.xxxl
                visible: page.i2c.bus < 0
                spacing: Theme.space.lg

                Message {
                    width: parent.width
                    text: "I2C is off"
                    detail: "Sensors are connected with I2C. Turn it on in Settings > Raspberry Pi."
                }
                PillButton {
                    objectName: "settingsButton"

                    anchors.horizontalCenter: parent.horizontalCenter
                    text: "Open Settings"
                    onClicked: page.bench.openSettings()
                }
            }

            Item {
                width: parent.width
                height: scanButton.height
                visible: page.i2c.bus >= 0

                Label {
                    anchors.verticalCenter: parent.verticalCenter
                    width: parent.width - scanButton.width - Theme.space.xxxl
                    textStyle: Theme.type.title2
                    elide: Text.ElideRight
                    text: "I2C devices"
                }
                ActivityIndicator {
                    objectName: "scanning"

                    anchors.verticalCenter: parent.verticalCenter
                    anchors.right: scanButton.left
                    anchors.rightMargin: Theme.space.sm
                    visible: page.i2c.scanning
                    running: visible
                }
                PillButton {
                    id: scanButton
                    objectName: "scanButton"

                    anchors.right: parent.right
                    focus: true
                    enabled: !page.i2c.scanning
                    text: "Scan"
                    onClicked: page.i2c.scan()
                }
            }

            Label {
                objectName: "scanMessage"

                width: parent.width
                visible: page.i2c.bus >= 0 && page.i2c.devices.length === 0 && !page.i2c.scanning
                wrapMode: Text.WordWrap
                color: Theme.color.secondaryLabel
                text: page.i2c.scanProblem !== ""
                      ? page.scanProblems[page.i2c.scanProblem] ?? page.scanProblems.error
                      : page.i2c.scanned
                      ? "Nothing answers. Check the sensor's wires: " + page.i2c.wires
                        + ", and its power to 3V3 and GND."
                      : "Connect a sensor (" + page.i2c.wires + ", and its power to 3V3 and GND), then scan."
            }

            GroupedList {
                objectName: "devices"

                width: parent.width
                visible: page.i2c.bus >= 0 && page.i2c.devices.length > 0
                footer: page.i2c.devices.some(device => !device.used && device.sensors !== "")
                        ? "Tap a sensor to read it."
                        : "No sensor that the app can read answers. Check the sensor's wires: " + page.i2c.wires
                          + ", and its power to 3V3 and GND. Then scan again."

                Repeater {
                    model: page.i2c.devices

                    ListRow {
                        required property var modelData

                        objectName: "device" + modelData.name
                        text: modelData.used ? "Used by the system"
                              : modelData.sensors !== "" ? modelData.sensors : "Unknown device"
                        value: modelData.name
                        enabled: !modelData.used && modelData.sensors !== ""
                        accessory: ListRow.Checkmark
                        checked: modelData.address === page.i2c.address
                        onClicked: page.i2c.read(modelData.address)
                    }
                }
            }

            Column {
                objectName: "reading"

                width: parent.width
                visible: page.i2c.address >= 0
                spacing: Theme.space.sm

                Label {
                    objectName: "sensorTitle"

                    width: parent.width
                    textStyle: Theme.type.title2
                    elide: Text.ElideRight
                    text: page.i2c.sensor !== "" ? page.i2c.sensor : page.device !== null ? page.device.sensors : ""
                }
                Label {
                    objectName: "sensorMessage"

                    width: parent.width
                    visible: text !== ""
                    wrapMode: Text.WordWrap
                    color: Theme.color.secondaryLabel
                    text: page.i2c.sensorProblem === "gone"
                          ? "The sensor does not answer. Check its wires; it goes on when the sensor is back."
                          : page.i2c.sensorProblem === "unknown"
                          ? "This is not a " + (page.device !== null ? page.device.sensors : "sensor it knows")
                            + ", but something else with the same address."
                          : page.i2c.sensorProblem === "stopped"
                          ? "Its program is open in Thonny. Choose the sensor to read it here again."
                          : ""
                }
                Flow {
                    width: parent.width
                    visible: page.i2c.values.length > 0
                    spacing: Theme.space.sm

                    Repeater {
                        model: page.i2c.values

                        Rectangle {
                            id: tile

                            required property var modelData
                            required property int index

                            width: 160
                            height: 84
                            radius: Theme.radius.card
                            color: Theme.color.secondaryGroupedBackground

                            Column {
                                anchors.verticalCenter: parent.verticalCenter
                                x: Theme.space.md
                                width: parent.width - 2 * x
                                spacing: Theme.space.xxs

                                Label {
                                    width: parent.width
                                    textStyle: Theme.type.footnote
                                    color: Theme.color.secondaryLabel
                                    text: tile.modelData.name
                                }
                                Label {
                                    objectName: "value" + tile.index

                                    width: parent.width
                                    textStyle: Theme.type.title2
                                    text: tile.modelData.value + " " + tile.modelData.unit
                                }
                            }
                        }
                    }
                }
            }

            ProgramCard {
                width: parent.width
                visible: page.i2c.bus >= 0 && program !== ""
                bench: page.bench
                file: page.i2c.file
                program: page.i2c.program
                onOpened: page.bench.openI2cProgram()
            }
        }
    }
}
