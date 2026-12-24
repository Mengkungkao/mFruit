// mfruitos-greeter: the login screen, in dark, filling the screen cage gives
// it. It quits once greetd has accepted the session and the login screen has
// faded to black, so greetd can start the session.
import QtQuick
import MFruit
import MFruit.Greeter

Window {
    id: window

    width: 1280
    height: 800
    visible: true
    title: "mFruit OS"
    color: "black"

    Component.onCompleted: Theme.colorScheme = Qt.ColorScheme.Dark

    LoginScreen {
        anchors.fill: parent
        focus: true
        onDone: Qt.quit()
    }
}
