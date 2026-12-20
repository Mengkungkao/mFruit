// --bench SECONDS: scrolls the Gallery from top to bottom and back without
// stopping, first in light and then in dark, and prints one line for each:
//
//     BENCH {"scheme":"light","fps":59.9,"p95":17,"long":0,...}
//
// Each run starts with two seconds that are not counted, so every section
// has been drawn once. Then the Gallery quits.
import QtQuick
import QtQuick.Window
import MFruit

Item {
    id: bench

    required property Flickable flick
    required property FrameStats stats
    property real seconds: 0
    // Pixels per second: a brisk scroll, every frame different.
    property real speed: 900
    property int direction: 1
    property var schemes: ["light", "dark"]
    property int run: -1
    property bool measuring: false
    readonly property bool running: run >= 0 && run < schemes.length

    function startRun(index) {
        run = index;
        if (!running) {
            Qt.callLater(Qt.exit, 0);
            return;
        }
        Theme.colorScheme = schemes[run] === "dark" ? Qt.ColorScheme.Dark : Qt.ColorScheme.Light;
        measuring = false;
        warmup.start();
    }

    Component.onCompleted: {
        if (seconds > 0)
            Qt.callLater(startRun, 0);
    }

    FrameAnimation {
        running: bench.running
        onTriggered: {
            const end = Math.max(0, bench.flick.contentHeight - bench.flick.height);
            let y = bench.flick.contentY + bench.direction * bench.speed * frameTime;
            if (y >= end) {
                y = end;
                bench.direction = -1;
            } else if (y <= 0) {
                y = 0;
                bench.direction = 1;
            }
            bench.flick.contentY = y;
        }
    }

    Timer {
        id: warmup

        interval: 2000
        onTriggered: {
            bench.stats.reset();
            bench.measuring = true;
            measure.start();
        }
    }

    Timer {
        id: measure

        interval: bench.seconds * 1000
        onTriggered: {
            const report = bench.stats.report();
            report.scheme = bench.schemes[bench.run];
            report.reduceMotion = Theme.reduceMotion;
            report.platform = Qt.platform.pluginName;
            report.graphicsApi = ["unknown", "software", "openvg", "opengl", "direct3d11", "vulkan",
                                  "metal", "null", "direct3d12"][bench.GraphicsInfo.api] || String(bench.GraphicsInfo.api);
            report.width = bench.Window.width;
            report.height = bench.Window.height;
            console.info("BENCH " + JSON.stringify(report));
            bench.startRun(bench.run + 1);
        }
    }
}
