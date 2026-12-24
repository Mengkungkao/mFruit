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

    Item {
        anchors.fill: parent
        focus: true

        Keys.onPressed: event => {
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
