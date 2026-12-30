// One pin that goes with the sensor: on while a value is above, or below, a
// number.
import QtQuick
import MFruit

GroupedList {
    id: card

    required property Bench bench
    readonly property I2c i2c: bench.i2c
    readonly property var rule: i2c.rule
    readonly property bool active: rule.gpio !== undefined

    // What is chosen.
    property int value: 0
    property bool above: true
    property real limit: 0
    property int gpio: -1

    readonly property var measured: i2c.values[value] ?? null
    // The unit and the digits stay while the sensor is away.
    property string unit: ""
    property int decimals: 0
    property var names: []
    readonly property var pins: bench.freePins
    readonly property int place: pins.findIndex(pin => pin.gpio === gpio)

    readonly property var problems: ({
        busy: "Another program uses this pin. Choose another one.",
        pin: "The pin was used on the Pins page, and no longer goes with the sensor.",
        error: "Something went wrong, and the pin was switched off. Try it again."
    })

    // Steps that make sense for the number: 0.5 for 21.3 °C, 50 for 1000 lx.
    function stepAt(number: real): real {
        const least = 5 / Math.pow(10, decimals);
        const size = Math.abs(number) / 40;
        if (size <= least)
            return least;
        const ten = Math.pow(10, Math.floor(Math.log10(size)));
        return size >= 5 * ten ? 5 * ten : size >= 2 * ten ? 2 * ten : ten;
    }

    // Where the value is now is where to start from.
    function begin() {
        const now = i2c.values[value];
        if (now === undefined)
            return;
        unit = now.unit;
        const point = now.value.indexOf(".");
        decimals = point < 0 ? 0 : now.value.length - point - 1;
        const step = stepAt(Number(now.value));
        limit = Math.round(Number(now.value) / step) * step;
    }

    function choosePin() {
        if (!active && place < 0 && pins.length > 0)
            gpio = pins[0].gpio;
    }

    header: "Control a pin"
    footer: active
            ? "It goes " + (rule.above ? "on above " : "on below ") + rule.limit.toFixed(decimals) + " " + unit
              + ", and off again at " + rule.back.toFixed(decimals) + " " + unit
              + ". It goes off when the sensor stops, and when you close the app."
            : problems[i2c.ruleProblem]
              ?? "An LED needs a resistor of about 330 Ω. A motor or a heater needs a relay board: never connect it to a pin."
    onPinsChanged: choosePin()
    Component.onCompleted: choosePin()

    Connections {
        target: card.i2c

        // Other graphs: another sensor.
        function onGraphsChanged() {
            card.names = card.i2c.values.map(value => value.name);
            card.value = 0;
            card.begin();
        }
    }

    ChoiceRow {
        objectName: "controlValue"

        visible: card.names.length > 1
        enabled: !card.active
        text: "When"
        value: card.names[card.value] ?? ""
        less: card.value > 0
        more: card.value < card.names.length - 1
        onStepped: by => {
            card.value += by;
            card.begin();
        }
    }
    Item {
        implicitHeight: 52

        SegmentedControl {
            objectName: "controlSide"

            anchors.centerIn: parent
            width: parent.width - 2 * Theme.space.md
            enabled: !card.active
            model: ["Is Above", "Is Below"]
            onActivated: index => card.above = index === 0
        }
    }
    ChoiceRow {
        objectName: "controlLimit"

        enabled: !card.active
        text: "This number"
        value: card.limit.toFixed(card.decimals) + " " + card.unit
        onStepped: by => {
            const step = card.stepAt(card.limit);
            card.limit = Number(((Math.round(card.limit / step) + by) * step).toFixed(card.decimals));
        }
    }
    ChoiceRow {
        objectName: "controlPin"

        enabled: !card.active
        text: "Turn on"
        value: card.active || card.place < 0 ? (card.gpio < 0 ? "No free pin" : "GPIO" + card.gpio)
               : card.pins[card.place].name + " · pin " + card.pins[card.place].number
        less: card.place > 0
        more: card.place < card.pins.length - 1
        onStepped: by => card.gpio = card.pins[card.place + by].gpio
    }
    ListRow {
        id: control
        objectName: "controlSwitch"

        text: card.active ? "GPIO" + card.rule.gpio + (card.rule.on ? " is on" : " is off") : "Use this rule"
        accessory: ListRow.Toggle
        enabled: card.active || (card.i2c.reading && card.measured !== null && card.place >= 0)
        onToggled: {
            if (checked)
                card.i2c.control(card.value, card.above, card.limit, card.gpio);
            else
                card.i2c.endControl();
        }

        Binding on checked {
            value: card.active
        }
        Connections {
            target: card.i2c

            // The switch went ahead: back to how it is.
            function onRuleChanged() {
                control.checked = card.active;
            }
        }
    }
}
