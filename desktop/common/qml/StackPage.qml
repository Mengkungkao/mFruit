// A page of an app's stack: as big as the window, sliding in from the right
// when it is opened and out when it is left; under the page above it, it
// moves a third of the way to the left and dims, following that page, so a
// swipe from the left edge shows it coming back. Under Reduce Motion pages
// fade in and out instead of sliding.
//
// The app's view makes them and moves them: slide is where this page is (0 on
// screen, the stack's width off it to the right), above the page on top of
// it, leaving true once it is on its way out.
import QtQuick
import MFruit

FocusScope {
    id: page

    property real slide: 0
    property StackPage above: null
    property bool leaving: false
    // A finger dragging the page from the left edge: it follows, unanimated.
    property bool dragging: false
    property bool animated: true
    // The title of the page under this one, for the back button.
    property string backTitle: ""
    readonly property bool covered: above !== null && !(Theme.reduceMotion && above.leaving)

    // It is gone. The view deletes it, which takes effect a moment later:
    // until then it is hidden, so that it takes no taps meant for the page
    // under it.
    signal finished()
    property bool gone: false

    visible: !gone

    // Says once that it is gone.
    function finish() {
        if (!gone) {
            gone = true;
            finished();
        }
    }

    // The view calls it as well once it has sent the page away: one that had
    // not moved yet when it was left is gone already, and nothing changes.
    function finishIfGone() {
        if (leaving && (slide >= width - 0.5 || opacity <= 0.001))
            finish();
    }

    x: covered ? -0.3 * (width - above.slide) : slide

    onSlideChanged: finishIfGone()
    onOpacityChanged: finishIfGone()
    // The window changed while the page slides out: it has another way to go,
    // or it would stop short and stay.
    onWidthChanged: {
        if (leaving && !Theme.reduceMotion)
            slide = width;
    }

    Behavior on slide {
        enabled: page.animated && !page.dragging && !Theme.reduceMotion

        Spring {
            preset: Theme.motion.smooth
        }
    }
    Behavior on opacity {
        enabled: page.animated && Theme.reduceMotion

        NumberAnimation {
            duration: Theme.motion.fade
        }
    }

    // The page's own background: what is under it does not show through.
    Rectangle {
        anchors.fill: parent
        z: -1
        color: Theme.color.groupedBackground
    }

    // Dimmed while the page above covers it.
    Rectangle {
        anchors.fill: parent
        z: 10
        color: "black"
        opacity: page.covered ? 0.12 * (1 - page.above.slide / Math.max(1, page.width)) : 0
        visible: opacity > 0
    }

    // A soft edge on the left while the page slides over the one under it.
    Rectangle {
        x: -width
        width: 16
        height: parent.height
        z: 10
        visible: page.slide > 0 && page.slide < page.width
        gradient: Gradient {
            orientation: Gradient.Horizontal

            GradientStop {
                position: 0
                color: "transparent"
            }
            GradientStop {
                position: 1
                color: Qt.rgba(0, 0, 0, 0.12)
            }
        }
    }
}
