// What tests/device/whisplay-speed.sh measures: one window on the whole of
// the HAT's screen, and the movements that a compact shell makes, one after
// another. It prints a line when each starts and ends; measure.py reads the
// processor's and the graphics chip's work at those moments.
//
// qml6 Speed.qml -- <output> <seconds> <scene>...
pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Window
import QtQuick.Effects

Window {
    id: window

    readonly property var args: {
        const all = Qt.application.arguments;
        return all.slice(all.indexOf("--") + 1);
    }
    readonly property string output: args[0]
    readonly property int seconds: Number(args[1])
    readonly property var scenes: args.slice(2)
    property int index: -1
    readonly property string scene: index >= 0 && index < scenes.length ? scenes[index] : ""
    property int swapped: 0
    property double last: 0
    property var times: []
    property double began: 0
    // 0 to 1 and back, for what moves.
    property real move: 0

    function next() {
        index++;
        if (index >= scenes.length) {
            console.log("done");
            Qt.quit();
            return;
        }
        // A moment for the scene to be drawn for the first time.
        settle.restart();
    }

    color: "#16202c"
    title: "Whisplay speed"
    // Counted here and not in the animation: not every step of that is shown.
    onFrameSwapped: {
        const now = Date.now();
        if (measure.running && last > 0)
            times.push(now - last);
        last = now;
        swapped++;
    }

    Component.onCompleted: {
        const found = Qt.application.screens.filter(screen => screen.name === window.output);
        if (found.length === 0) {
            console.log("no screen " + window.output);
            Qt.exit(3);
            return;
        }
        window.screen = found[0];
        window.showFullScreen();
        window.next();
    }

    Timer {
        id: settle
        interval: 700
        onTriggered: {
            window.swapped = 0;
            window.last = 0;
            window.times = [];
            window.began = Date.now();
            console.log("start " + window.scene + " " + window.width + "x" + window.height + " " + window.screen.name);
            measure.restart();
        }
    }

    Timer {
        id: measure
        interval: window.seconds * 1000
        onTriggered: {
            const real = (Date.now() - window.began) / 1000;
            const sorted = window.times.slice().sort((a, b) => a - b);
            const at = share => sorted.length ? sorted[Math.min(sorted.length - 1, Math.floor(sorted.length * share))] : 0;
            console.log("end " + window.scene + " frames=" + window.swapped + " seconds=" + real.toFixed(3)
                        + " median=" + at(0.5) + " slow=" + at(0.99));
            window.next();
        }
    }

    FrameAnimation {
        running: window.scene !== "" && window.scene !== "still"
        onTriggered: window.move = (1 - Math.cos(elapsedTime * Math.PI)) / 2
    }

    // A page of a home screen: a dozen icons with their names.
    component Page: Item {
        id: page

        Grid {
            anchors.centerIn: parent
            columns: page.width > page.height ? 4 : 3
            spacing: Math.round(Math.min(page.width, page.height) / 16)

            Repeater {
                model: 12

                Column {
                    id: cell

                    required property int index

                    spacing: 6

                    Rectangle {
                        width: Math.round(Math.min(page.width, page.height) / 5.5)
                        height: width
                        radius: width / 4
                        gradient: Gradient {
                            GradientStop { position: 0; color: Qt.hsla(cell.index / 12, 0.7, 0.65, 1) }
                            GradientStop { position: 1; color: Qt.hsla(cell.index / 12, 0.7, 0.45, 1) }
                        }
                    }

                    Text {
                        anchors.horizontalCenter: parent.horizontalCenter
                        text: "App " + (cell.index + 1)
                        color: "white"
                        font.pixelSize: 16
                    }
                }
            }
        }
    }

    Item {
        id: desk

        anchors.fill: parent

        Rectangle {
            anchors.fill: parent
            gradient: Gradient {
                GradientStop { position: 0; color: "#3c6ea5" }
                GradientStop { position: 1; color: "#1b2a41" }
            }
        }

        // Two pages side by side; "pages" swipes from one to the other.
        Row {
            x: window.scene === "pages" ? -window.width * window.move : 0

            Page { width: window.width; height: window.height }
            Page { width: window.width; height: window.height }
        }
    }

    // "small": one thing the size of an icon moves, the rest is still.
    Rectangle {
        visible: window.scene === "small"
        width: 88
        height: 88
        radius: 22
        color: "#ff9f0a"
        x: (window.width - width) * window.move
        y: window.height / 2
    }

    // "sheet": a see-through sheet such as Control Centre comes down.
    Rectangle {
        visible: window.scene === "sheet"
        width: window.width
        height: window.height
        y: -height * (1 - window.move)
        color: "#d01c1c1e"

        Page { anchors.fill: parent; opacity: 0.9 }
    }

    // "blur": everything behind is blurred, more and less.
    MultiEffect {
        visible: window.scene === "blur"
        anchors.fill: parent
        source: desk
        blurEnabled: visible
        blurMax: 32
        blur: window.move
    }
}
