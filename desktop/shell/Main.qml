// mfruit-shell: on every screen, the background (the wallpaper, under every
// app), the status bar along the top and the dock along the bottom, under
// the apps and, brought forward, over them, each a layer-shell surface; on
// the first screen the home screen on the background and, over everything,
// search, the app switcher, Control Centre, Notification Centre and
// notification banners. Screens that come and go get theirs made and
// removed.
pragma ComponentBehavior: Bound
import QtQuick
import MFruit
import MFruit.Shell

QtObject {
    id: shell

    // The surfaces of one screen: its background, status bar and dock, on
    // the desktop and in front.
    property Component perScreenComponent: Component {
        QtObject {
            id: perScreen

            required property var screen
            required property string name
            // The first screen also has the home screen, and the panels sit
            // under its status bar.
            property bool first: false

            property Background background: Background {
                screen: perScreen.screen
                barHeight: perScreen.statusBar.height
                dockHeight: perScreen.dock.dockHeight
                showsHome: perScreen.first
                visible: true
                onSearchRequested: shell.search.open()

                Component.onCompleted: console.info("mfruit-shell: background on " + perScreen.name)
            }
            property StatusBar statusBar: StatusBar {
                screen: perScreen.screen
                now: shell.now
                visible: true
                onNotificationsRequested: shell.only(shell.notificationCentre)
                onControlCentreRequested: shell.only(shell.controlCentre)
            }
            property Dock dock: Dock {
                screen: perScreen.screen
                visible: true
            }
            property DockFront dockFront: DockFront {
                screen: perScreen.screen
                dock: perScreen.dock
                visible: true
            }
            property Binding bar: Binding {
                target: shell
                property: "barHeight"
                value: perScreen.statusBar.height
                when: perScreen.first
            }

            // The screen has gone: its surfaces come down now, before Qt
            // would move them to whatever screen is left.
            function retire() {
                background.visible = false;
                statusBar.visible = false;
                dockFront.visible = false;
                dock.visible = false;
                destroy();
            }
        }
    }

    // One for each screen, in Qt's order. Only real screens get one: with no
    // screen at all, when the cable is pulled out, Qt makes a stand-in with
    // no name, and nothing is drawn on that. A screen that stays keeps its
    // surfaces while others come and go, so nothing on it flickers.
    property var perScreens: []

    // The first real screen, for what shows over everything (Qt's stand-in
    // while there is none).
    property var firstScreen: Application.screens[0]

    function syncScreens() {
        const real = [];
        for (const screen of Application.screens) {
            if (screen.name !== "")
                real.push(screen);
        }
        const names = real.map(screen => screen.name);
        const kept = [];
        for (const one of perScreens) {
            if (names.includes(one.name)) {
                kept.push(one);
            } else {
                console.info("mfruit-shell: " + one.name + " has gone");
                one.retire();
            }
        }
        const next = real.map(screen => kept.find(one => one.name === screen.name)
                              ?? perScreenComponent.createObject(shell, {
                                                                    screen: screen,
                                                                    name: screen.name
                                                                }));
        next.forEach((one, i) => one.first = i === 0);
        const firstName = next.length > 0 ? next[0].name : "";
        if (perScreens.length > 0 && perScreens[0].name !== firstName) {
            // With no screen too: a panel left on Qt's stand-in would be
            // closed by labwc, which has no output to put it on.
            for (const panel of [search, switcher, controlCentre, notificationCentre]) {
                if (panel.visible)
                    panel.close();
            }
        }
        if (perScreens.length > 0 && next.length === 0)
            console.info("mfruit-shell: no screen");
        perScreens = next;
        firstScreen = real.length > 0 ? real[0] : Application.screens[0];
    }

    // Whether there is a screen to draw on. With none, the panels and the
    // banners wait: on Qt's stand-in they would be placed wrongly, and labwc
    // closes them.
    readonly property bool hasScreen: perScreens.length > 0

    property Connections screenWatch: Connections {
        target: Application

        function onScreensChanged() {
            shell.syncScreens();
        }
    }

    Component.onCompleted: syncScreens()

    // How tall the first screen's status bar is.
    property int barHeight: 0

    // Over everything on the first screen, one at a time: search for apps
    // (Super), the app switcher (Alt+Tab, Super+Tab), Control Centre
    // (Super+S) and Notification Centre (Super+N). labwc asks over D-Bus.
    property Search search: Search {
        screen: shell.firstScreen
    }
    property Switcher switcher: Switcher {
        screen: shell.firstScreen
    }
    property ControlCentre controlCentre: ControlCentre {
        screen: shell.firstScreen
        barHeight: shell.barHeight
    }
    property NotificationCentre notificationCentre: NotificationCentre {
        screen: shell.firstScreen
        barHeight: shell.barHeight
    }
    // Banners show whatever is open: they are notifications.
    property Banners banners: Banners {
        screen: shell.firstScreen
        hasScreen: shell.hasScreen
    }

    // Opens one of the panels over everything, or closes it if it is open;
    // the others close.
    function only(panel: var) {
        if (!hasScreen) {
            console.info("mfruit-shell: no screen to open a panel on");
            return;
        }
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
            if (!shell.hasScreen)
                return;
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
