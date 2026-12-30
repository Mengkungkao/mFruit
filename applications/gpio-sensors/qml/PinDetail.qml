// The pin that is chosen: what it is, what to do with it, and the program that
// does the same.
import QtQuick
import MFruit

Column {
    id: detail

    required property Bench bench
    readonly property var pin: bench.pin
    readonly property int gpio: pin.gpio ?? -1
    readonly property string pinState: pin.state ?? ""
    readonly property string usedAs: pin["as"] ?? ""
    readonly property bool usable: pinState === "free" || pinState === "mine"
    readonly property bool blinking: usedAs === "blink"
    readonly property bool on: usedAs === "output" && pin.on === true

    // The choices of the controls, in their order.
    readonly property var uses: ["", "output", "pwm", "input"]
    readonly property var speeds: [1, 0.5, 0.25]
    readonly property var pulls: ["up", "down", "none"]
    readonly property int use: Math.max(0, uses.indexOf(blinking ? "output" : usedAs))

    readonly property var locks: ({
        i2c: "The I2C bus uses this pin. To see what is on it, choose Sensors above.",
        spi: "The SPI bus uses this pin. You can turn SPI off in Settings > Raspberry Pi.",
        serial: "The serial port uses this pin. You can turn it off in Settings > Raspberry Pi.",
        hat: "This pin is only for add-on boards (HATs), to say what they are. Leave it free.",
        "function": "Other hardware of the Raspberry Pi uses this pin.",
        program: "Another program uses this pin. Once that program ends, you can use the pin here."
    })

    function choose(index) {
        const to = uses[index];
        if (to === "")
            bench.release(gpio);
        else if (to === "output")
            bench.output(gpio, false);
        else if (to === "pwm")
            bench.pwm(gpio, 0);
        else
            bench.input(gpio, "up");
    }

    function blink(index) {
        bench.blink(gpio, speeds[index], speeds[index]);
    }

    spacing: Theme.space.md

    Connections {
        target: detail.bench

        // The controls went ahead: back to how the pin is.
        function onRefused(gpio) {
            if (gpio === detail.gpio)
                useAs.currentIndex = detail.use;
        }
    }

    Column {
        width: parent.width

        Label {
            objectName: "pinTitle"

            width: parent.width
            textStyle: Theme.type.title2
            text: detail.pin.name ?? ""
        }
        Label {
            width: parent.width
            color: Theme.color.secondaryLabel
            elide: Text.ElideRight
            text: "Pin " + (detail.pin.number ?? "") + (detail.pin.functions ? " · " + detail.pin.functions : "")
        }
    }

    Label {
        objectName: "explanation"

        width: parent.width
        visible: !detail.usable && text !== ""
        wrapMode: Text.WordWrap
        text: detail.pinState === "ground"
              ? "Ground, the minus side of every circuit. All ground pins are the same."
              : detail.pinState === "power"
              ? (detail.pin.name === "5V"
                 ? "5 volts, always on. Never connect it to a GPIO pin: they take 3.3 volts at most."
                 : "3.3 volts, always on. Sensors are often powered from here.")
              : detail.locks[detail.pin.lock] ?? ""
    }

    SegmentedControl {
        id: useAs
        objectName: "useAs"

        width: Math.min(parent.width, 440)
        visible: detail.usable
        model: ["Not Used", "Output", "PWM", "Input"]
        onActivated: index => detail.choose(index)

        Binding on currentIndex {
            value: detail.use
        }
    }

    GroupedList {
        width: parent.width
        visible: detail.usable && detail.use === 1
        footer: "For an LED: from this pin through a resistor of about 330 Ω to the LED's long leg, "
                + "and from its short leg to a GND pin."

        ListRow {
            id: onRow
            objectName: "onRow"

            text: "On"
            enabled: !detail.blinking
            accessory: ListRow.Toggle
            onToggled: detail.bench.output(detail.gpio, checked)

            Binding on checked {
                value: detail.on
            }
        }
        ListRow {
            objectName: "blinkRow"

            text: "Blink"
            accessory: ListRow.Toggle
            onToggled: {
                if (checked)
                    detail.blink(1);
                else
                    detail.bench.output(detail.gpio, false);
            }

            Binding on checked {
                value: detail.blinking
            }
        }
        Item {
            implicitHeight: 56
            visible: detail.blinking

            SegmentedControl {
                objectName: "speed"

                anchors.centerIn: parent
                width: parent.width - 2 * Theme.space.md
                model: ["Slow", "Normal", "Fast"]
                onActivated: index => detail.blink(index)

                Binding on currentIndex {
                    value: Math.max(0, detail.speeds.indexOf(detail.pin.on_time ?? 0.5))
                }
            }
        }
    }

    GroupedList {
        width: parent.width
        visible: detail.usable && detail.use === 2
        footer: "PWM switches the pin on and off very fast. The longer it is on each time, the brighter an LED is."

        Item {
            implicitHeight: 60

            Slider {
                id: brightness
                objectName: "brightness"

                anchors.verticalCenter: parent.verticalCenter
                x: Theme.space.md
                width: parent.width - x - brightnessValue.width - 2 * Theme.space.md
                stepSize: 0.01
                snapMode: Slider.SnapAlways
                onMoved: detail.bench.pwm(detail.gpio, Math.round(value * 100) / 100)
                Accessible.name: "Brightness"

                // Not while it is held: the pin follows it, not the other way.
                Binding on value {
                    when: !brightness.pressed
                    value: detail.usedAs === "pwm" ? detail.pin.value : 0
                }
            }
            Label {
                id: brightnessValue
                objectName: "brightnessValue"

                anchors.verticalCenter: parent.verticalCenter
                anchors.right: parent.right
                anchors.rightMargin: Theme.space.md
                width: 44
                horizontalAlignment: Text.AlignRight
                color: Theme.color.secondaryLabel
                text: Math.round(brightness.value * 100) + "%"
            }
        }
    }

    GroupedList {
        width: parent.width
        visible: detail.usable && detail.use === 3
        footer: detail.pin.pull === "down"
                ? "Pull-down: it reads low until something connects it to 3V3."
                : detail.pin.pull === "none"
                ? "No pull: it reads what is connected. With nothing connected, it changes by itself."
                : "Pull-up: it reads high until something connects it to GND, such as a button between this pin and GND."

        ListRow {
            objectName: "reads"

            text: "Reads"
            down: false
            value: detail.pin.level === 1 ? "High (1)" : detail.pin.level === 0 ? "Low (0)" : ""
            Accessible.role: Accessible.StaticText
            Accessible.name: "Reads " + value
        }
        Item {
            implicitHeight: 56

            SegmentedControl {
                objectName: "pull"

                anchors.centerIn: parent
                width: parent.width - 2 * Theme.space.md
                model: ["Pull-Up", "Pull-Down", "None"]
                onActivated: index => detail.bench.input(detail.gpio, detail.pulls[index])

                Binding on currentIndex {
                    value: Math.max(0, detail.pulls.indexOf(detail.pin.pull ?? "up"))
                }
            }
        }
    }

    ProgramCard {
        width: parent.width
        visible: detail.usable && program !== ""
        bench: detail.bench
        file: detail.pin.file ?? ""
        program: detail.pin.program ?? ""
        onOpened: detail.bench.openPinProgram(detail.gpio)
    }
}
