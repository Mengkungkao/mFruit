// mfruit-shell: on every screen, the background (the wallpaper, under every
// app), the status bar along the top and the dock along the bottom, each a
// layer-shell surface. Screens that come and go get theirs made and removed.
pragma ComponentBehavior: Bound
import QtQuick

QtObject {
    id: shell

    property Instantiator screens: Instantiator {
        model: Application.screens

        delegate: QtObject {
            id: perScreen

            required property var modelData

            property Background background: Background {
                screen: perScreen.modelData
                dockHeight: perScreen.dock.dockHeight
                visible: true

                Component.onCompleted: console.info("mfruit-shell: background on " + perScreen.modelData.name)
            }
            property StatusBar statusBar: StatusBar {
                screen: perScreen.modelData
                now: shell.now
                visible: true
            }
            property Dock dock: Dock {
                screen: perScreen.modelData
                visible: true
            }
        }
    }

    // The time, kept to the minute by a timer that wakes once a minute.
    property date now: new Date()

    property Timer tick: Timer {
        interval: (60 - shell.now.getSeconds()) * 1000 - shell.now.getMilliseconds() + 50
        running: true
        repeat: true
        onTriggered: shell.now = new Date()
    }
}
