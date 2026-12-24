// An app window for the session test (test_session_dpkg.py): a plain Qt
// Quick window, filled with one colour so a picture shows where it is. It
// asks for 480 by 320; the session opens it maximised. Keys change it: n
// makes it a plain window again, t as tall as the screen, m maximised.
import QtQuick

Window {
    id: window

    width: 480
    height: 320
    visible: true
    title: "mFruit session probe"
    color: "#3c4fa2"

    // On release: wtype's key reaches a window that has the keyboard only
    // in the keyboard's enter, as a key already down, which Qt does not
    // count as a press. The release comes as a key.
    Item {
        anchors.fill: parent
        focus: true

        Keys.onReleased: event => {
            if (event.text === "n")
                window.showNormal();
            else if (event.text === "t")
                window.height = Screen.height;
            else if (event.text === "m")
                window.showMaximized();
            console.info("probe: key " + event.text);
        }
    }
}
