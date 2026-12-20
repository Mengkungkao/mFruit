// Runs Qt's SpringAnimation with every spring preset of the MFruit module,
// through the module's Spring, and prints what it did as one line of JSON:
//
//     PROBE {"springs":{"smooth":{"peak":100,"settle":0.47},...},"reduced":{...}}
//
// peak is the highest value on the way from 0 to 100, settle the seconds
// until it stays within 1 of 100. Then the same with Reduce Motion on, where
// every spring has to jump to 100 at once. tests/test_theme.py reads it.
import QtQuick
import MFruit

Window {
    id: probe

    property int index: -1
    property bool reduced: false
    property bool animate: false
    property real peak: 0
    property double started: 0
    property double settled: 0
    property var springs: ({})
    property var jumps: ({})
    readonly property SpringPreset preset: index >= 0 && index < Theme.motion.springs.length
                                           ? Theme.motion.springs[index] : Theme.motion.smooth

    function next() {
        if (index >= 0) {
            const name = preset.name;
            if (reduced)
                jumps[name] = { x: dot.x, seconds: (Date.now() - started) / 1000 };
            else
                springs[name] = { peak: peak, settle: settled / 1000, spring: preset.spring, damping: preset.damping };
        }
        index++;
        if (index >= Theme.motion.springs.length) {
            if (reduced) {
                console.info("PROBE " + JSON.stringify({ springs: springs, reduced: jumps }));
                Qt.callLater(Qt.exit, 0);
                return;
            }
            reduced = true;
            Theme.reduceMotion = true;
            index = 0;
        }
        animate = false;
        dot.x = 0;
        peak = 0;
        settled = 0;
        Qt.callLater(go);
    }

    function go() {
        animate = true;
        started = Date.now();
        dot.x = 100;
        step.interval = reduced ? 100 : 2000;
        step.start();
    }

    width: 200
    height: 40
    visible: true

    Component.onCompleted: Qt.callLater(next)

    Rectangle {
        id: dot

        width: 4
        height: 4
        color: "black"

        Behavior on x {
            enabled: probe.animate

            Spring {
                preset: probe.preset
                epsilon: 0.01
            }
        }

        onXChanged: {
            if (!probe.animate)
                return;
            probe.peak = Math.max(probe.peak, x);
            if (Math.abs(x - 100) > 1)
                probe.settled = Date.now() - probe.started;
        }
    }

    Timer {
        id: step

        onTriggered: probe.next()
    }
}
