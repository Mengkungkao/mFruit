// How one screen's status bar, dock and home screen come in when the shell
// starts, or the screen comes back: together, over the wallpaper, instead of
// each popping up when it happens to be drawn.
//
// Their surfaces are there from the start, so apps keep their place, but
// what is on them is out of sight until each has drawn and the icons have
// their pictures (ready). Then it fades in while the bar comes down and the
// dock up into place on one spring. Under Reduce Motion it only fades. If
// something is not ready in time (patience, from the first surface drawn),
// it all comes in as it is: a bar with a missing picture is better than none.
//
//     Entrance { id: entrance; started: ...; ready: ... }
//     Item { opacity: entrance.opacity; y: (entrance.place - 1) * height }
import QtQuick
import MFruit

QtObject {
    id: entrance

    // One of the surfaces has drawn; all have, and their icons are loaded.
    property bool started: false
    property bool ready: false
    // The longest to wait for the rest, in milliseconds.
    property int patience: 1000
    // How far in: 0 out of its place, 1 in it.
    readonly property real place: Theme.reduceMotion ? 1 : moved
    // Never quite 0 while waiting: too faint to see, but Qt Quick draws it,
    // so the blur and the icons are on the GPU before anything moves. At 0
    // it would leave them all to the first frame that shows.
    readonly property real opacity: Math.max(0.004, faded)
    // In place. It stays so.
    readonly property bool done: _begun && !coming.running

    property real moved: 0
    property real faded: 0
    property bool _begun: false

    function begin() {
        if (_begun)
            return;
        waiting.stop();
        coming.start();
        _begun = true;
    }

    onStartedChanged: {
        if (started && !_begun)
            waiting.start();
    }
    onReadyChanged: {
        if (ready)
            begin();
    }

    property PauseAnimation waiting: PauseAnimation {
        duration: entrance.patience
        onFinished: entrance.begin()
    }

    property SequentialAnimation coming: SequentialAnimation {
        // A few frames for the last pictures and the blur to reach the GPU.
        PauseAnimation {
            duration: 80
        }
        ParallelAnimation {
            Spring {
                target: entrance
                property: "moved"
                to: 1
                preset: Theme.motion.gentle
                epsilon: 0.001
            }
            NumberAnimation {
                target: entrance
                property: "faded"
                to: 1
                duration: Theme.reduceMotion ? Theme.motion.fade : Theme.motion.slow
                easing.type: Theme.motion.easeInOut
            }
        }
    }
}
