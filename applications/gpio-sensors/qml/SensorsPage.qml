// What is on the I2C bus, and the sensor that is chosen: how it is held,
// if it can tell, and graphs of what it measures.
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

    readonly property var calibrations: ({
        done: "Calibrated. It stays so while the app is open, and the program below has it too.",
        moved: "The sensor moved. Keep it still, and calibrate again.",
        tilted: "The sensor does not lie flat. Lay it down with its chip up, and calibrate again."
    })

    Flickable {
        objectName: "sensorsFlick"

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
                          : page.i2c.sensorProblem === "thonny"
                          ? "Its program is open in Thonny. Choose Start to read it here again."
                          : page.i2c.sensorProblem === "stopped"
                          ? "Stopped."
                          : ""
                }
                Flow {
                    width: parent.width
                    visible: page.i2c.sensorProblem !== "unknown"
                    spacing: Theme.space.sm

                    PillButton {
                        objectName: "stopButton"

                        text: page.i2c.reading ? "Stop" : "Start"
                        onClicked: page.i2c.reading ? page.i2c.pause() : page.i2c.goOn()
                    }
                    PillButton {
                        objectName: "restartButton"

                        plain: true
                        text: "Restart"
                        Accessible.description: "Starts the sensor and its graphs again"
                        onClicked: page.i2c.restart()
                    }
                    PillButton {
                        objectName: "calibrateButton"

                        plain: true
                        visible: page.i2c.calibrates
                        // It would switch the pin on and off.
                        enabled: page.i2c.reading && !page.i2c.calibrating && page.i2c.rule.gpio === undefined
                        text: "Calibrate"
                        Accessible.description: "Lay the sensor flat and still first"
                        onClicked: page.i2c.calibrate()
                    }
                }
                Label {
                    objectName: "calibrationMessage"

                    width: parent.width
                    visible: text !== ""
                    wrapMode: Text.WordWrap
                    color: Theme.color.secondaryLabel
                    text: page.i2c.calibrating ? "Calibrating… Keep the sensor flat and still, with its chip up."
                          : page.calibrations[page.i2c.calibration] ?? ""
                }

                Rectangle {
                    width: parent.width
                    height: 300
                    radius: Theme.radius.card
                    visible: page.i2c.turns
                    color: Theme.color.secondaryGroupedBackground

                    BoardView {
                        id: board
                        objectName: "board"

                        anchors.fill: parent
                        anchors.bottomMargin: angleText.height + Theme.space.sm
                        attitude: page.i2c.attitude
                        opacity: page.i2c.reading && page.i2c.sensorProblem === "" ? 1 : 0.5
                    }
                    Label {
                        id: angleText
                        objectName: "angles"

                        readonly property var degrees: board.angles

                        anchors.horizontalCenter: parent.horizontalCenter
                        anchors.bottom: parent.bottom
                        anchors.bottomMargin: Theme.space.sm
                        textStyle: Theme.type.footnote
                        color: Theme.color.secondaryLabel
                        text: "Roll " + degrees[0] + "°   Pitch " + degrees[1] + "°   Heading " + degrees[2] + "°"
                    }
                }

                Repeater {
                    model: page.i2c.graphs

                    GraphCard {
                        required property var modelData
                        required property int index

                        objectName: "graph" + index
                        width: parent.width
                        history: page.i2c.history
                        graph: modelData
                        values: page.i2c.values
                    }
                }
            }

            ControlCard {
                objectName: "controlCard"

                width: parent.width
                visible: page.i2c.address >= 0 && page.i2c.graphs.length > 0
                bench: page.bench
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
