// The lock screen on one screen. mfruit-lock (src/main.cpp) makes one for
// each, and shows it once the compositor has locked the session.
import QtQuick

Window {
    id: window

    required property PasswordCheck check
    required property string realName
    required property string initials
    property url picture
    property url wallpaper

    title: "mFruit OS"
    color: "black"

    LockScreen {
        anchors.fill: parent
        focus: true
        check: window.check
        realName: window.realName
        initials: window.initials
        picture: window.picture
        wallpaper: window.wallpaper
    }
}
