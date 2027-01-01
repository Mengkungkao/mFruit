// How one screen's desktop comes in when the shell starts, or the screen
// comes back: all of it at once, out of black. The wallpaper, the home
// screen, the status bar and the dock fade in while the dock rises from the
// bottom edge, all on one clock, so they start together and end together.
//
// Each is under the same black (cover), so at any moment all of the screen
// is equally bright. Under it they are drawn from the start: the blur and
// the icons are on the GPU before anything shows, and apps keep their place.
// It lifts once each surface has drawn and the icons have their pictures
// (ready). If something is not ready in time (patience, from the first
// surface drawn), it all comes in as it is: a dock with a missing picture is
// better than none. Under Reduce Motion the dock only fades too.
//
//     Entrance { id: entrance; started: ...; ready: ... }
//     Item { y: (1 - entrance.place) * height }
//     Rectangle { color: "black"; opacity: entrance.cover; visible: opacity > 0 }
import QtQuick
import MFruit

QtObject {
    id: entrance

    // One of the surfaces has drawn; all have, and their icons are loaded.
    property bool started: false
    property bool ready: false
    // The longest to wait for the rest, and how long coming in takes, in
    // milliseconds.
    property int patience: 1000
    readonly property int duration: 400

    // How far in, 0 to 1: the one clock for all that follow.
    property real progress: 0
    // Of the dock: 0 below the edge, 1 in its place.
    readonly property real place: Theme.reduceMotion ? 1 : progress
    // How much black is over everything.
    readonly property real cover: 1 - progress
    // On its way, or in place already.
    readonly property alias began: entrance._begun
    // In place. It stays so.
    readonly property bool done: _begun && !coming.running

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
        NumberAnimation {
            target: entrance
            property: "progress"
            to: 1
            duration: entrance.duration
            easing.type: Theme.motion.easeInOut
        }
    }
}
