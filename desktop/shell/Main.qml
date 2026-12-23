// mfruit-shell: on every screen, the background (the wallpaper, under every
// app), the status bar along the top and the dock along the bottom, each a
// layer-shell surface; on the first screen the home screen on the background
// and search over everything. Screens that come and go get theirs made and
// removed.
pragma ComponentBehavior: Bound
import QtQuick
import MFruit.Shell

QtObject {
    id: shell

    property Instantiator screens: Instantiator {
        model: Application.screens

        delegate: QtObject {
            id: perScreen

            required property var modelData
            required property int index

            property Background background: Background {
                screen: perScreen.modelData
                barHeight: perScreen.statusBar.height
                dockHeight: perScreen.dock.dockHeight
                showsHome: perScreen.index === 0
                visible: true
                onSearchRequested: shell.search.open()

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

    // Search for apps, on the first screen. Super opens and closes it: labwc
    // asks over D-Bus.
    property Search search: Search {
        screen: Application.screens[0]
    }

    property Connections service: Connections {
        target: ShellService

        function onToggleSearchRequested() {
            shell.search.toggle();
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
