// An app window for the session test (test_session_dpkg.py): a plain Qt
// Quick window, filled with one colour so a picture shows where it is. It
// asks for 480 by 320; the session opens it maximised.
import QtQuick

Window {
    width: 480
    height: 320
    visible: true
    title: "mFruit session probe"
    color: "#3c4fa2"
}
