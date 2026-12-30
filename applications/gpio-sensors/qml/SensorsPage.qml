// What is on the I2C bus. A device is chosen first, then a way to see it, and
// only then is it read.
pragma ComponentBehavior: Bound
import QtQuick
import MFruit

FocusScope {
    id: page

    required property Bench bench
    readonly property I2c i2c: bench.i2c
    // The device that is chosen, by its address, or -1; and how it is seen, or
    // "" while that is asked.
    property int chosen: -1
    property string way: ""
    readonly property var device: i2c.devices.find(device => device.address === chosen) ?? null
    readonly property bool listing: chosen < 0 || i2c.bus < 0

    readonly property var ways: [
        { id: "numbers", name: "Numbers", about: "What it measures now, large", fits: true,
          drawing: "M5 8.5 L8 6.5 V18 M13 9.5 A3 3 0 1 1 18.3 11.4 L13 18 H19" },
        { id: "graph", name: "Graph", about: "How it changes, for a minute", fits: true,
          drawing: "M4 4 V20 H20 M7.5 15 L11 10 L14 13 L19 6" },
        { id: "space", name: "3D", about: "How it is held; look at it from all sides", fits: device?.turns === true,
          drawing: "M12 3 L20 7.5 V16.5 L12 21 L4 16.5 V7.5 Z M4 7.5 L12 12 L20 7.5 M12 12 V21" },
        { id: "xy", name: "XY", about: "Draws one value against another", fits: (device?.values ?? 0) > 1,
          drawing: "M4 4 V20 H20 M8 15 C8 7 13 7 13 11.5 C13 16 18 16 18 8" },
        { id: "control", name: "Control", about: "It turns a pin on and off", fits: true,
          drawing: "M8 7 H16 A5 5 0 0 1 16 17 H8 A5 5 0 0 1 8 7 Z M18.5 12 A2.5 2.5 0 1 1 13.5 12 A2.5 2.5 0 1 1 18.5 12 Z" },
        { id: "code", name: "Code", about: "The Python program for Thonny", fits: true,
          drawing: "M9 7 L4 12 L9 17 M15 7 L20 12 L15 17" }
    ].filter(way => way.fits)

    function see(id: string) {
        way = id;
        if (i2c.address !== chosen)
            i2c.read(chosen);
    }

    function back() {
        i2c.stop();
        way = "";
        chosen = -1;
    }

    // What comes up does so softly.
    onWayChanged: arrive()
    onChosenChanged: {
        flick.contentY = 0;
        arrive();
    }

    function arrive() {
        if (!Theme.reduceMotion)
            arriving.restart();
    }

    OpacityAnimator {
        id: arriving

        target: column
        from: 0
        to: 1
        duration: 160
    }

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
        id: flick
        objectName: "sensorsFlick"

        anchors.fill: parent
        contentWidth: width
        contentHeight: column.y + column.height + Theme.space.lg
        boundsBehavior: Flickable.StopAtBounds
        // A drag in 3D is for looking around.
        interactive: page.listing || page.way !== "space"
        clip: true

        Column {
            id: column

            anchors.horizontalCenter: parent.horizontalCenter
            y: Theme.space.xs
            width: Math.min(page.way === "space" ? 900 : 560, page.width - 2 * Theme.space.margin)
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
                visible: page.i2c.bus >= 0 && page.listing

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
                visible: page.i2c.bus >= 0 && page.listing && page.i2c.devices.length === 0 && !page.i2c.scanning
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
                visible: page.i2c.bus >= 0 && page.listing && page.i2c.devices.length > 0
                footer: page.i2c.devices.some(device => !device.used && device.sensors !== "")
                        ? "Tap a sensor to choose how to see it."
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
                        accessory: enabled ? ListRow.Chevron : ListRow.None
                        onClicked: page.chosen = modelData.address
                    }
                }
            }

            Item {
                width: parent.width
                height: backButton.height
                visible: !page.listing

                PillButton {
                    id: backButton
                    objectName: "backButton"

                    plain: true
                    text: "‹ Devices"
                    Accessible.name: "Back to the devices"
                    onClicked: page.back()
                }
                Label {
                    objectName: "deviceTitle"

                    anchors.centerIn: parent
                    width: parent.width - 2 * (backButton.width + Theme.space.sm)
                    horizontalAlignment: Text.AlignHCenter
                    textStyle: Theme.type.title2
                    elide: Text.ElideRight
                    text: page.i2c.sensor !== "" ? page.i2c.sensor : page.device?.sensors ?? ""
                }
                Label {
                    anchors.verticalCenter: parent.verticalCenter
                    anchors.right: parent.right
                    anchors.rightMargin: Theme.space.sm
                    color: Theme.color.secondaryLabel
                    text: page.device?.name ?? ""
                }
            }

            Column {
                objectName: "ways"

                width: parent.width
                visible: !page.listing && page.way === ""
                spacing: Theme.space.md

                Label {
                    width: parent.width
                    horizontalAlignment: Text.AlignHCenter
                    color: Theme.color.secondaryLabel
                    text: "How do you want to see it?"
                }
                Grid {
                    id: grid

                    width: parent.width
                    columns: width >= 480 ? 3 : 2
                    spacing: Theme.space.sm

                    Repeater {
                        model: page.ways

                        WayCard {
                            required property var modelData

                            objectName: "way-" + modelData.id
                            width: Math.floor((grid.width - (grid.columns - 1) * grid.spacing) / grid.columns)
                            text: modelData.name
                            about: modelData.about
                            drawing: modelData.drawing
                            onClicked: page.see(modelData.id)
                        }
                    }
                }
            }

            Column {
                objectName: "reading"

                width: parent.width
                visible: !page.listing && page.way !== ""
                spacing: Theme.space.md

                SegmentedControl {
                    objectName: "views"

                    anchors.horizontalCenter: parent.horizontalCenter
                    width: Math.min(parent.width, 560)
                    visible: page.i2c.sensorProblem !== "unknown"
                    model: page.ways.map(way => way.name)
                    onActivated: index => page.see(page.ways[index].id)

                    Binding on currentIndex {
                        value: Math.max(0, page.ways.findIndex(way => way.id === page.way))
                    }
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

                Loader {
                    id: seen

                    width: parent.width
                    active: page.way !== "" && page.i2c.sensorProblem !== "unknown"
                    visible: page.way !== "control" && active
                    // Only what is seen is worked out.
                    sourceComponent: ({ numbers: numbersView, graph: graphsView, space: spaceView, xy: xyView,
                                        code: codeView })[page.way] ?? null
                }
                // It keeps what was chosen in it.
                ControlCard {
                    objectName: "controlCard"

                    width: parent.width
                    visible: page.way === "control" && page.i2c.sensorProblem !== "unknown"
                    bench: page.bench
                }
            }

            ProgramCard {
                width: parent.width
                visible: page.i2c.bus >= 0 && page.listing && program !== ""
                bench: page.bench
                file: page.i2c.file
                program: page.i2c.program
                onOpened: page.bench.openI2cProgram()
            }
        }
    }

    Component {
        id: numbersView

        NumbersView {
            i2c: page.i2c
            expected: page.device?.values ?? 1
        }
    }
    Component {
        id: graphsView

        Column {
            objectName: "graphs"

            spacing: Theme.space.sm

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
    }
    Component {
        id: spaceView

        SpaceView {
            objectName: "space"

            // What is left of the window.
            height: Math.max(340, flick.height - column.y - seen.y - seen.parent.y - Theme.space.lg)
            i2c: page.i2c
        }
    }
    Component {
        id: xyView

        XyView {
            objectName: "xy"

            i2c: page.i2c
        }
    }
    Component {
        id: codeView

        ProgramCard {
            visible: program !== ""
            bench: page.bench
            file: page.i2c.file
            program: page.i2c.program
            onOpened: page.bench.openI2cProgram()
        }
    }
}
