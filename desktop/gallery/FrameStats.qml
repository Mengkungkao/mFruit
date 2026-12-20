// Counts the frames the window shows. fps is the rate over the last half
// second, 0 when nothing moves; report() gives the numbers since reset().
import QtQuick

QtObject {
    id: stats

    property real fps: 0
    property var intervals: []
    property double first: 0
    property double last: 0
    property int frames: 0
    property int recent: 0

    // Called for every frameSwapped of the window.
    function frame() {
        const now = Date.now();
        if (last > 0)
            intervals.push(now - last);
        else
            first = now;
        last = now;
        frames++;
        recent++;
    }

    function reset() {
        intervals = [];
        first = 0;
        last = 0;
        frames = 0;
    }

    function percentile(sorted, p) {
        if (sorted.length === 0)
            return 0;
        return sorted[Math.min(sorted.length - 1, Math.floor(p / 100 * sorted.length))];
    }

    // Frames, the average rate, the frame times in milliseconds at the 50th,
    // 95th and 99th percentile, and how many frames took longer than one and
    // a half refreshes at 60 Hz (25 ms), that is, missed a refresh.
    function report() {
        const sorted = intervals.slice().sort((a, b) => a - b);
        const seconds = (last - first) / 1000;
        const slow = sorted.filter(t => t > 25).length;
        return {
            frames: frames,
            seconds: Math.round(seconds * 100) / 100,
            fps: seconds > 0 ? Math.round((frames - 1) / seconds * 10) / 10 : 0,
            p50: percentile(sorted, 50),
            p95: percentile(sorted, 95),
            p99: percentile(sorted, 99),
            max: sorted.length ? sorted[sorted.length - 1] : 0,
            long: slow,
            longPercent: sorted.length ? Math.round(slow / sorted.length * 1000) / 10 : 0
        };
    }

    property Timer ticker: Timer {
        interval: 500
        running: true
        repeat: true
        onTriggered: {
            stats.fps = stats.recent * 2;
            stats.recent = 0;
        }
    }
}
