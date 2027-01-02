// mfruit-shell: on every screen, the background (the wallpaper, under every
// app), the status bar along the top with its menus, and the dock along the
// bottom, under the apps and, brought forward, over them, each a
// layer-shell surface, and the home screen on the background with its open
// folder in front of the apps; and on the main screen, over everything,
// search, the app switcher, Control Centre, Notification Centre,
// notification banners and the questions. Screens that come and go get
// theirs made and removed. Of screens that show the same picture, one gets
// them: the compositor draws them on all.
pragma ComponentBehavior: Bound
import QtQuick
import MFruit
import MFruit.Shell

QtObject {
    id: shell

    // The surfaces of one screen: its background, status bar and its menus,
    // and dock, on the desktop and in front.
    property Component perScreenComponent: Component {
        QtObject {
            id: perScreen

            required property var screen
            required property string name
            // The main screen: the panels sit under its status bar.
            property bool first: false

            // The wallpaper, the home screen, the status bar and the dock come
            // in together.
            property Entrance entrance: Entrance {
                started: perScreen.background.drawn || perScreen.statusBar.drawn || perScreen.dock.drawn
                ready: perScreen.background.drawn && perScreen.statusBar.drawn && perScreen.dock.drawn
                       && perScreen.background.loaded && perScreen.statusBar.loaded && perScreen.dock.loaded
                // For the log: how long the black stays once something has
                // drawn, and what it did not wait for any longer.
                onStartedChanged: console.info("mfruit-shell: first drawn on " + perScreen.name)
                onBeganChanged: console.info("mfruit-shell: coming in on " + perScreen.name
                                             + (ready ? "" : ", without " + perScreen.late().join(", ")))
                onDoneChanged: {
                    console.info("mfruit-shell: in place on " + perScreen.name);
                    shell.firstIsIn();
                }
            }
            property Background background: Background {
                screen: perScreen.screen
                entrance: perScreen.entrance
                barHeight: perScreen.statusBar.height
                dockHeight: perScreen.dock.dockHeight
                iconScale: shell.deskChoices.homeIconScale
                visible: true
                onSearchRequested: shell.search.open()

                Component.onCompleted: console.info("mfruit-shell: background on " + perScreen.name)
            }
            property StatusBar statusBar: StatusBar {
                screen: perScreen.screen
                screenName: perScreen.name
                entrance: perScreen.entrance
                now: shell.clock.now
                timeFormat: shell.clock.timeFormat
                visible: true
                // What is open from this bar shows as pressed: this screen's
                // menu, or a panel on the main screen.
                openItem: perScreen.menu.visible ? perScreen.menu.kind
                          : perScreen.first && shell.controlCentre.visible ? "controlCentre"
                          : perScreen.first && shell.notificationCentre.showing ? "notifications" : ""
                onNotificationsRequested: shell.only(shell.notificationCentre)
                onControlCentreRequested: shell.only(shell.controlCentre)
                onSearchRequested: shell.only(shell.search)
                onKeyboardRequested: {
                    // A folder stays: its name can be typed.
                    shell.closeAll(shell.perScreens.find(one => one.folder.open)?.folder ?? null);
                    Keyboard.toggle();
                }
                onMenuRequested: (kind, anchor) => shell.openMenu(perScreen, kind, anchor)
            }
            // The status bar's menus on this screen, one at a time, under its
            // bar.
            property StatusMenu menu: StatusMenu {
                screen: perScreen.screen
                barHeight: perScreen.statusBar.height
            }
            property Dock dock: Dock {
                screen: perScreen.screen
                entrance: perScreen.entrance
                visible: true
                iconScale: shell.deskChoices.dockSize
                magnification: shell.deskChoices.magnification
                withWindows: shell.deskChoices.withWindows
                menuOpen: perScreen.dockMenu.dockStays
                arranging: perScreen.background.homeScreen.editing
                inFront: perScreen.dockFront.replaces
                dropTarget: perScreen.background.homeScreen.overDock
                dropKey: perScreen.background.homeScreen.dockKey
                dropPoint: perScreen.background.homeScreen.pointer
                drag: perScreen.dockDrag
                onMenuRequested: (key, anchor, touch) => shell.openDockMenu(perScreen, key, anchor, touch, true)
            }
            // An app dragged from the dock, over everything.
            property DockDrag dockDrag: DockDrag {
                screen: perScreen.screen
                home: perScreen.background.homeScreen
                onStarted: shell.closeAll(null)
            }
            // An app dragged from the home screen, in front of the dock.
            property HomeDrag homeDrag: HomeDrag {
                screen: perScreen.screen
                home: perScreen.background.homeScreen
            }
            // The menu of an app in the dock or on the home screen.
            property DockMenu dockMenu: DockMenu {
                screen: perScreen.screen
                screenName: perScreen.name
                barHeight: perScreen.statusBar.height
            }
            property Binding dockArea: Binding {
                target: perScreen.background.homeScreen
                property: "dockArea"
                value: perScreen.dock.area
            }
            property Connections homeMenus: Connections {
                target: perScreen.background.homeScreen

                function onDroppedOnDock(desktopId: string) {
                    perScreen.dock.accept(desktopId);
                }
                // A folder's window is under the status bar.
                function onMenuRequested(desktopId: string, icon: rect) {
                    const top = perScreen.folder.open ? perScreen.statusBar.height : 0;
                    shell.openDockMenu(perScreen, desktopId, Qt.rect(icon.x, icon.y + top, icon.width, icon.height),
                                       false, false);
                }
            }
            property DockFront dockFront: DockFront {
                screen: perScreen.screen
                dock: perScreen.dock
                drag: perScreen.dockDrag
                visible: true
            }
            // The home screen's folder that is open, in front of the apps.
            property HomeFolder folder: HomeFolder {
                screen: perScreen.screen
                background: perScreen.background
                onOpenChanged: {
                    if (open)
                        shell.closeAll(perScreen.folder);
                }
            }
            property Binding bar: Binding {
                target: shell
                property: "barHeight"
                value: perScreen.statusBar.height
                when: perScreen.first
            }

            // What has not drawn yet, or has pictures still to come.
            function late(): var {
                const parts = { "the background": perScreen.background,
                                "the status bar": perScreen.statusBar, "the dock": perScreen.dock };
                return Object.keys(parts).filter(part => !parts[part].drawn || !parts[part].loaded);
            }

            // The screen has gone: its surfaces come down now, before Qt
            // would move them to whatever screen is left.
            function retire() {
                menu.close();
                dockMenu.close();
                dockDrag.finish();
                homeDrag.visible = false;
                folder.close();
                folder.visible = false;
                background.visible = false;
                statusBar.visible = false;
                dockFront.visible = false;
                dock.visible = false;
                destroy();
            }
        }
    }

    // What a screen gets that shows the same as the main one.
    property Component mirrorComponent: Component {
        MirrorRoom {
            required property string name

            height: shell.barHeight
            visible: height > 0
        }
    }
    property var mirrors: []

    // One for each screen, the main one first, then in Qt's order. Only real
    // screens get one: with no screen at all, when the cable is pulled out,
    // Qt makes a stand-in with no name, and nothing is drawn on that. A
    // screen that stays keeps its surfaces while others come and go, so
    // nothing on it flickers.
    property var perScreens: []

    // As the shell starts, the main screen comes in first, and the others
    // once it is in place: each window takes its time for its first picture,
    // and all of them wait for one another. Were the main screen not to draw,
    // the others do not wait for long.
    property bool mainIsIn: false
    property PauseAnimation othersComeAnyway: PauseAnimation {
        duration: 3000
        running: true
        onFinished: shell.firstIsIn()
    }

    function firstIsIn() {
        if (mainIsIn)
            return;
        mainIsIn = true;
        othersComeAnyway.stop();
        // Not in the middle of what said so.
        Qt.callLater(syncScreens);
        // The desktop is there: now the apps that open at login.
        StartupApps.begin();
    }

    // The main screen, for what shows over everything (Qt's stand-in while
    // there is none).
    property var firstScreen: Application.screens[0]

    // The screens there are, the main one first.
    function realScreens(): var {
        const real = [];
        for (const screen of Application.screens) {
            if (screen.name !== "")
                real.push(screen);
        }
        const main = real.findIndex(screen => screen.name === Displays.mainScreen);
        if (main > 0)
            real.unshift(...real.splice(main, 1));
        return real;
    }

    function syncScreens() {
        const all = realScreens();
        const same = Displays.arrangement === "duplicate";
        const real = same || !mainIsIn ? all.slice(0, 1) : all;
        const names = real.map(screen => screen.name);
        const kept = [];
        for (const one of perScreens) {
            if (names.includes(one.name)) {
                kept.push(one);
            } else {
                console.info("mfruit-shell: " + one.name
                             + (all.some(screen => screen.name === one.name) ? " shows the same as " + names[0]
                                                                              : " has gone"));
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
                    closePanel(panel);
            }
            for (const one of next) {
                one.menu.close();
                one.dockMenu.close();
            }
        }
        syncMirrors(same ? all.slice(real.length) : []);
        if (perScreens.length > 0 && next.length === 0)
            console.info("mfruit-shell: no screen");
        perScreens = next;
        firstScreen = real.length > 0 ? real[0] : Application.screens[0];
    }

    function syncMirrors(screens: var) {
        const names = screens.map(screen => screen.name);
        for (const one of mirrors) {
            if (!names.includes(one.name)) {
                one.visible = false;
                one.destroy();
            }
        }
        const kept = mirrors.filter(one => names.includes(one.name));
        mirrors = screens.map(screen => kept.find(one => one.name === screen.name)
                              ?? mirrorComponent.createObject(shell, {
                                                                  screen: screen,
                                                                  name: screen.name
                                                              }));
    }

    // Whether there is a screen to draw on. With none, the panels and the
    // banners wait: on Qt's stand-in they would be placed wrongly, and labwc
    // closes them.
    readonly property bool hasScreen: perScreens.length > 0

    property Connections screenWatch: Connections {
        target: Application

        function onScreensChanged() {
            // One that has gone takes its surfaces along at once. For one
            // that has come the compositor says in a moment where it stands.
            const names = Application.screens.map(screen => screen.name);
            if (shell.perScreens.some(one => !names.includes(one.name)) || shell.perScreens.length === 0)
                shell.syncScreens();
            else
                Displays.settle();
        }
    }
    property Connections arrangementWatch: Connections {
        target: Displays

        // Another main screen, or the same picture on both.
        function onSettled() {
            shell.syncScreens();
            shell.screensQuestion.follow(shell.perScreens[0]?.name ?? "");
        }
    }

    Component.onCompleted: syncScreens()

    // How tall the main screen's status bar is.
    property int barHeight: 0

    // Over everything on the main screen, one at a time: search for apps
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
        now: shell.clock.now
        timeFormat: shell.clock.timeFormat
    }
    // Banners show whatever is open, but Notification Centre: it has them.
    property Banners banners: Banners {
        screen: shell.firstScreen
        barHeight: shell.barHeight
        covered: shell.notificationCentre.showing
        hasScreen: shell.hasScreen
    }

    // Puts the on-screen keyboard away, while it shows.
    property KeyboardHide keyboardHide: KeyboardHide {
        screen: shell.firstScreen
        hasScreen: shell.hasScreen
    }

    // An administrator's password, when an app asks polkit for something that
    // needs one: over everything, and nothing else opens until it has gone.
    property PasswordPrompt passwordPrompt: PasswordPrompt {
        screen: shell.firstScreen
        hasScreen: shell.hasScreen
        onVisibleChanged: {
            if (visible)
                shell.closeAll(null);
        }
    }

    // The saved passwords are locked and a program wants them: over
    // everything too, and the app fades in from under it.
    property KeyringScreen keyringScreen: KeyringScreen {
        screen: shell.firstScreen
        hasScreen: shell.hasScreen
        onOpenChanged: {
            if (open)
                shell.closeAll(null);
        }
    }

    // Another arrangement of the screens was chosen: whether to keep it.
    property ScreensQuestion screensQuestion: ScreensQuestion {
        screen: shell.firstScreen
        hasScreen: shell.hasScreen
        onVisibleChanged: {
            if (visible)
                shell.closeAll(null);
        }
    }

    // Closes a panel for something else, or because its screen has gone:
    // without a slide, so that two are never there at once.
    function closePanel(panel: var) {
        if (panel === notificationCentre)
            notificationCentre.closeNow();
        else
            panel.close();
    }

    // Closes what is open over the apps, but `keep`: the panels, and every
    // screen's status bar menu and folder.
    function closeAll(keep: var) {
        powerOpen = false;
        for (const other of [search, switcher, controlCentre, notificationCentre]) {
            if (other !== keep && other.visible)
                closePanel(other);
        }
        for (const one of perScreens) {
            if (one.menu !== keep)
                one.menu.close();
            if (one.dockMenu !== keep)
                one.dockMenu.close();
            if (one.folder !== keep)
                one.folder.close();
        }
    }

    // Opens one of the panels over everything, or closes it if it is open;
    // the others close, and so do the status bar's menus.
    function only(panel: var) {
        if (!hasScreen) {
            console.info("mfruit-shell: no screen to open a panel on");
            return;
        }
        if (passwordPrompt.visible || screensQuestion.visible)
            return;
        // Notification Centre is still visible while it slides out.
        const wasOpen = panel === notificationCentre ? notificationCentre.showing : panel.visible;
        closeAll(panel);
        if (wasOpen)
            panel.close();
        else
            panel.open();
    }

    // Opens a status bar menu under its icon on that screen, or closes it if
    // it is already open there; whatever else is open closes. The anchor is
    // the icon, in the bar's coordinates: the bar sits at the top left of its
    // screen, and the menu's surface covers the screen, so they are the
    // menu's coordinates too.
    function openMenu(one: var, kind: string, anchor: rect) {
        if (!hasScreen || passwordPrompt.visible || screensQuestion.visible)
            return;
        const wasOpen = one.menu.visible && one.menu.kind === kind;
        closeAll(one.menu);
        if (wasOpen)
            one.menu.close();
        else
            one.menu.open(kind, anchor);
    }

    // Opens the menu of an app in the dock or on the home screen; whatever
    // else is open closes. The anchor is its icon on that screen.
    function openDockMenu(one: var, key: string, anchor: rect, touch: bool, fromDock: bool) {
        if (!hasScreen || passwordPrompt.visible || screensQuestion.visible)
            return;
        closeAll(one.dockMenu);
        one.dockMenu.open(key, anchor, touch, fromDock);
    }

    property Connections dockWatch: Connections {
        target: DockApps

        function onTerminateFailed(name: string, why: string) {
            Notifications.notify(qsTr("Dock"), 0, "", qsTr("%1 could not be ended").arg(name), why, [], {}, -1);
        }
    }

    property Connections service: Connections {
        target: ShellService

        function onToggleSearchRequested() {
            shell.only(shell.search);
        }
        function onSwitchRequested(step: int) {
            if (!shell.hasScreen || shell.passwordPrompt.visible || shell.screensQuestion.visible)
                return;
            shell.closeAll(shell.switcher);
            shell.switcher.step(step);
        }
        function onToggleSwitcherRequested() {
            shell.only(shell.switcher);
        }
        function onToggleControlCentreRequested() {
            shell.only(shell.controlCentre);
        }
        function onToggleScreensRequested() {
            if (Displays.arrangements.length === 0) {
                Notifications.notify(qsTr("Screens"), 0, "", qsTr("Only one screen is connected"),
                                     qsTr("Connect another to extend the desktop or show the same on both."), [], {}, -1);
                return;
            }
            const wasOpen = shell.controlCentre.visible;
            shell.only(shell.controlCentre);
            if (!wasOpen && shell.controlCentre.visible)
                shell.controlCentre.openAtScreens();
        }
        function onToggleNotificationsRequested() {
            shell.only(shell.notificationCentre);
        }
    }

    // The black over each screen as it fades to rest and while it is off;
    // over those that show the same as the main one too.
    property Instantiator restCovers: Instantiator {
        model: Application.screens.filter(screen => screen.name !== "")

        delegate: RestCover {
            required property var modelData

            screen: modelData
            main: modelData.name === shell.firstScreen.name
        }
    }
    property Connections restWatch: Connections {
        target: Rest

        // Nothing that was open is there when somebody comes back.
        function onChanged() {
            if (Rest.resting)
                shell.closeAll(null);
        }
    }

    // The computer's own button, on a HAT that has one. A press locks and
    // turns the screens off; the next turns them on again, at the lock screen.
    // Held for three seconds it brings up Log Out, Restart and Shut Down on
    // every screen, and a press takes them away. Nobody gets them while it is
    // locked.
    property bool powerOpen: false
    property string powerAsking: ""
    onPowerOpenChanged: {
        powerAsking = "";
        console.info("mfruit-shell: log out, restart and shut down " + (powerOpen ? "show" : "went"));
    }
    property Connections buttonWatch: Connections {
        target: HatButton

        function onPressed() {
            if (!Rest.dark && !shell.powerOpen)
                return;
            HatButton.swallow();
            shell.powerOpen = false;
            Rest.end();
        }
        function onClicked() {
            shell.closeAll(null);
            Locker.now();
            Rest.now();
        }
        function onHeld() {
            Locker.look();
        }
    }
    property Connections lockedWatch: Connections {
        target: Locker

        function onLooked(locked: bool) {
            if (locked || !shell.hasScreen || shell.passwordPrompt.visible || shell.screensQuestion.visible)
                return;
            shell.closeAll(null);
            shell.powerOpen = true;
        }
    }
    property Instantiator powerScreens: Instantiator {
        model: Application.screens.filter(screen => screen.name !== "")

        delegate: PowerScreen {
            required property var modelData

            screen: modelData
            name: modelData.name
            main: modelData.name === shell.firstScreen.name
            open: shell.powerOpen
            asking: shell.powerAsking
            onAsked: on => shell.powerAsking = on
            onFinished: shell.powerOpen = false
        }
    }

    // Why the light of the Whisplay HAT blinks red. It has to be named to be
    // made.
    readonly property var securityWarnings: SecurityWarnings

    // The password is asked for once the screen has been off for a while.
    property Binding lockWatch: Binding {
        target: Locker
        property: "screenOff"
        value: Rest.resting
    }

    // The sound of a screen on HDMI that the sound server missed.
    property ScreenSound screenSound: ScreenSound {
    }

    // The status bar's keyboard button asked for the on-screen keyboard, and
    // it will not come: say so where the person is looking.
    property Connections keyboardWatch: Connections {
        target: Keyboard

        function onFailed() {
            Notifications.notify(qsTr("On-Screen Keyboard"), 0, "", qsTr("The on-screen keyboard didn’t open"),
                                 qsTr("Try its button in the status bar again."), [], {}, -1);
        }
    }

    // Light or dark, for the shell itself: what Control Centre's Dark Mode
    // and GNOME's interface settings say.
    property Binding colorScheme: Binding {
        target: Theme
        property: "colorScheme"
        value: Appearance.dark ? Qt.ColorScheme.Dark : Qt.ColorScheme.Light
    }

    // The accent colour, as Settings' Appearance page sets it.
    property Binding accent: Binding {
        target: Theme
        property: "accent"
        value: Appearance.accent
    }

    // What Settings' Accessibility page says of how it looks. The size of
    // text is for apps: the bar and the dock have no room for more.
    property AccessChoices accessChoices: AccessChoices {
    }
    property Binding highContrast: Binding {
        target: Theme
        property: "highContrast"
        value: shell.accessChoices.highContrast
    }
    property Binding reduceMotion: Binding {
        target: Theme
        property: "reduceMotion"
        value: shell.accessChoices.reduceMotion
    }

    // The mouse, the trackpad and the keyboard, as Settings' Keyboard & Mouse
    // page has them.
    property InputSettings inputSettings: InputSettings {
    }

    // The dock, the home screen and the windows, as Settings' Desktop & Dock
    // page has them. What is labwc's goes into its file.
    property DeskChoices deskChoices: DeskChoices {
    }
    property WindowSettings windowSettings: WindowSettings {
    }

    // And for the terminals it starts.
    property Binding terminalColours: Binding {
        target: Apps
        property: "dark"
        value: Appearance.dark
    }
    property Binding terminalAccent: Binding {
        target: Apps
        property: "accent"
        value: Theme.color.accent
    }

    // The time to the minute, following the clock and the time zone when they
    // are changed, and how the person wants it written.
    property WallClock clock: WallClock {
        // For JavaScript's own dates: which notifications are today's.
        onZoneChanged: Date.timeZoneUpdated()
    }
}
