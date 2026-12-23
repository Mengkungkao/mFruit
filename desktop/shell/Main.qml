// mfruit-shell: on every screen, the background (the wallpaper, under every
// app), the status bar along the top and the dock along the bottom, each a
// layer-shell surface; on the first screen the home screen on the background
// and, over everything, search, the app switcher, Control Centre,
// Notification Centre and notification banners. Screens that come and go get
// theirs made and removed.
pragma ComponentBehavior: Bound
import QtQuick
import MFruit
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
                onNotificationsRequested: shell.only(shell.notificationCentre)
                onControlCentreRequested: shell.only(shell.controlCentre)
            }
            property Dock dock: Dock {
                screen: perScreen.modelData
                visible: true
            }
            // The first screen's status bar: the panels sit under it.
            property Binding bar: Binding {
                target: shell
                property: "barHeight"
                value: perScreen.statusBar.height
                when: perScreen.index === 0
            }
        }
    }

    // How tall the first screen's status bar is.
    property int barHeight: 0

    // Over everything on the first screen, one at a time: search for apps
    // (Super), the app switcher (Alt+Tab, Super+Tab), Control Centre
    // (Super+S) and Notification Centre (Super+N). labwc asks over D-Bus.
    property Search search: Search {
        screen: Application.screens[0]
    }
    property Switcher switcher: Switcher {
        screen: Application.screens[0]
    }
    property ControlCentre controlCentre: ControlCentre {
        screen: Application.screens[0]
        barHeight: shell.barHeight
    }
    property NotificationCentre notificationCentre: NotificationCentre {
        screen: Application.screens[0]
        barHeight: shell.barHeight
    }
    // Banners show whatever is open: they are notifications.
    property Banners banners: Banners {
        screen: Application.screens[0]
    }

    // Opens one of the panels over everything, or closes it if it is open;
    // the others close.
    function only(panel: var) {
        const wasOpen = panel.visible;
        for (const other of [search, switcher, controlCentre, notificationCentre]) {
            if (other !== panel && other.visible)
                other.close();
        }
        if (wasOpen)
            panel.close();
        else
            panel.open();
    }

    property Connections service: Connections {
        target: ShellService

        function onToggleSearchRequested() {
            shell.only(shell.search);
        }
        function onSwitchRequested(step: int) {
            for (const other of [shell.search, shell.controlCentre, shell.notificationCentre]) {
                if (other.visible)
                    other.close();
            }
            shell.switcher.step(step);
        }
        function onToggleSwitcherRequested() {
            shell.only(shell.switcher);
        }
        function onToggleControlCentreRequested() {
            shell.only(shell.controlCentre);
        }
        function onToggleNotificationsRequested() {
            shell.only(shell.notificationCentre);
        }
    }

    // Light or dark, for the shell itself: what Control Centre's Dark Mode
    // and GNOME's interface settings say.
    property Binding colorScheme: Binding {
        target: Theme
        property: "colorScheme"
        value: Appearance.dark ? Qt.ColorScheme.Dark : Qt.ColorScheme.Light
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
