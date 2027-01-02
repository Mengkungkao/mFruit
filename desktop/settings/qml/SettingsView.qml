// Everything in the Settings window: the list of pages and the pages opened
// from it. The Navigator says which pages are open; this view follows it.
//
// In a wide window the list is a sidebar and the page that is open is beside
// it. There is always one, General at first, and another takes its place
// at once, with a short fade. A page inside another, such as Storage in
// General, goes over that one, and has the way back to it.
//
// In a narrow one the pages are in a stack over the list, the last on top:
// each new page slides in from the right, and each page left slides out to
// the right, the one under it coming back. When the window becomes narrow or
// wide, the page that is open stays, the same one.
//
// Keys: Ctrl+F goes to the search field. Wide, Escape goes from the page to
// its row, and Alt+Left, the Back key and the mouse's back button from a page
// to the one it is inside. Narrow, these all leave a page, and so does, on a
// touch screen, a swipe from the left edge.
pragma ComponentBehavior: Bound
import QtQuick
import MFruit

FocusScope {
    id: view

    // A page to open at once, as on the command line: "page" or "page/item".
    property string startPath: ""
    readonly property string title: topPage !== null && topPage !== rootPage
                                    ? (topPage as DetailPage).info.title ?? "Settings" : "Settings"
    readonly property alias catalog: catalog
    readonly property alias navigator: navigator
    readonly property alias search: search
    readonly property alias rootPage: rootPage
    readonly property alias wifi: wifi
    readonly property alias bluetooth: bluetooth
    readonly property alias sound: sound
    readonly property alias display: display
    readonly property alias appearance: appearance
    readonly property alias access: access
    readonly property alias updates: updates
    readonly property alias storage: storage
    // The list and the page are side by side.
    readonly property bool wide: width >= 720
    // The page on top, and whether every page is where it is going.
    property StackPage topPage: rootPage
    readonly property bool settled: leavingCount === 0 && topPage !== null && topPage.slide === 0
                                    && topPage.opacity === 1 && !appear.running
    property int leavingCount: 0
    // Pages move only once the window is there.
    property bool animated: false
    // The page over the list, or null.
    property StackPage firstPage: null
    // The page that is open is the one there at first: nobody chose it.
    property bool byDefault: false
    // The page to start with is open, if there is one.
    property bool started: false
    // The page that was open before this one.
    property string lastPage: ""

    readonly property var components: ({
        wifi: wifiComponent,
        bluetooth: bluetoothComponent,
        general: generalComponent,
        about: aboutComponent,
        "software-update": softwareUpdateComponent,
        storage: storageComponent,
        "startup-apps": startupAppsComponent,
        "default-apps": defaultAppsComponent,
        datetime: dateTimeComponent,
        accessibility: accessibilityComponent,
        appearance: appearanceComponent,
        display: displayComponent,
        keyboard: keyboardComponent,
        "lock-screen": lockScreenComponent,
        notifications: notificationsComponent,
        "desktop-dock": desktopDockComponent,
        sound: soundComponent,
        users: usersComponent,
        "raspberry-pi": raspberryPiComponent
    })

    // Side by side there is always a page, and in one column only one that
    // was chosen. The page at first is one that starts no radio, as Wi-Fi's
    // and Bluetooth's do.
    function arrange() {
        if (!started)
            return;
        navigator.single = wide;
        if (wide && navigator.depth === 1) {
            byDefault = true;
            navigator.open("general");
        } else if (!wide && byDefault) {
            navigator.home();
        }
    }

    // The keyboard is in a sheet or an alert.
    function isAsking(): bool {
        for (let item = view.Window.activeFocusItem; item !== null; item = item.parent) {
            if (item === overlays)
                return true;
        }
        return false;
    }

    function putAbove(below, page) {
        if (below === rootPage)
            firstPage = page;
        else
            below.above = page;
    }

    function push(pageId, itemId) {
        const animate = animated && width > 0 && !wide;
        const below = topPage;
        const page = components[pageId].createObject(stack, {
            pageId: pageId,
            itemId: itemId,
            backTitle: below === rootPage ? "Settings" : (below as DetailPage).info.title,
            beside: Qt.binding(() => view.wide),
            overlayHost: overlays,
            width: Qt.binding(() => stack.width),
            height: Qt.binding(() => stack.height),
            animated: Qt.binding(() => view.animated),
            slide: animate && !Theme.reduceMotion ? stack.width : 0,
            opacity: animate && Theme.reduceMotion ? 0 : 1
        });
        // Back to the page the last one is inside, which was not under it.
        if (page instanceof GeneralPage && catalog.page(lastPage).parent === pageId)
            page.from = lastPage;
        putAbove(below, page);
        topPage = page;
        page.slide = 0;
        page.opacity = 1;
        if (wide && animated)
            appear.restart();
        // The page at first leaves the keyboard with the list.
        if (!byDefault)
            page.forceActiveFocus();
        frame.awaited = 1;
    }

    function pop(count) {
        const last = (topPage as DetailPage)?.pageId ?? "";
        lastPage = last;
        for (let i = 0; i < count && topPage !== rootPage; ++i) {
            const page = topPage;
            const below = pageBelow(page);
            topPage = below;
            leavingCount += 1;
            page.leaving = true;
            page.finished.connect(() => {
                // Another page may be there by now.
                if ((below === rootPage ? firstPage : below.above) === page)
                    putAbove(below, null);
                leavingCount -= 1;
                page.destroy();
            });
            if (!animated || width <= 0 || wide) {
                page.finish();
            } else {
                if (Theme.reduceMotion)
                    page.opacity = 0;
                else
                    page.slide = stack.width;
                page.finishIfGone();
            }
        }
        if (wide && animated && topPage !== rootPage)
            appear.restart();
        // The keyboard to the row of the page left, unless it is in the list.
        if (topPage === rootPage && !rootPage.activeFocus)
            rootPage.restoreFocus(last);
        else if (topPage !== rootPage)
            topPage.forceActiveFocus();
    }

    function pageBelow(page) {
        for (const child of stack.children) {
            if (child instanceof StackPage && child !== page && child.above === page)
                return child;
        }
        return rootPage;
    }

    Keys.onPressed: event => {
        const back = event.key === Qt.Key_Escape || event.key === Qt.Key_Back
                     || (event.key === Qt.Key_Left && (event.modifiers & Qt.AltModifier));
        if (back && wide && topPage.activeFocus) {
            if (event.key === Qt.Key_Escape || !navigator.back())
                rootPage.restoreFocus(navigator.currentPage);
            event.accepted = true;
        } else if (back && !wide && navigator.depth > 1) {
            navigator.back();
            event.accepted = true;
        }
    }

    onWideChanged: arrange()
    // How much is in use may have changed since.
    onTopPageChanged: {
        if (topPage instanceof GeneralPage)
            storage.refresh();
    }

    Component.onCompleted: {
        navigator.single = wide;
        if (startPath !== "")
            navigator.openPath(startPath);
        started = true;
        arrange();
        // Moves start with the first frame; the start page just appears.
        Qt.callLater(() => view.animated = true);
    }

    Catalog {
        id: catalog
    }

    Navigator {
        id: navigator

        catalog: catalog
        onPushed: (page, item) => {
            // One over the page at first, which stays under it.
            if (navigator.depth > 2)
                view.byDefault = false;
            view.push(page, item);
        }
        onPopped: count => {
            view.byDefault = false;
            view.pop(count);
        }
        onHighlighted: item => {
            view.byDefault = false;
            view.topPage.forceActiveFocus();
            if (view.topPage !== view.rootPage)
                (view.topPage as DetailPage).highlight(item);
        }
    }

    // Wi-Fi, for its page and the value beside it in the list; it scans
    // while its page is on top.
    Wifi {
        id: wifi

        active: eyes.seen && (view.topPage as DetailPage)?.pageId === "wifi"
    }

    // Bluetooth, likewise; it looks for devices while its page is on top.
    Bluetooth {
        id: bluetooth

        active: (view.topPage as DetailPage)?.pageId === "bluetooth"
    }

    // The sound, for its page and the output in the list.
    Sound {
        id: sound
    }

    // The screens, for their page and the resolution in the list.
    DisplaySettings {
        id: display
    }

    // How the desktop looks, for its page and light or dark in the list.
    AppearanceSettings {
        id: appearance
    }

    // What is chosen on the Accessibility page, which Settings follows too.
    AccessChoices {
        id: access
    }

    // When the screen turns off, for its page.
    RestChoices {
        id: rest
    }

    // When it asks for the password after that.
    LockChoices {
        id: lock
    }

    // Nobody sees the window while the screen is off, it is minimised or it is
    // covered: what looks again and again waits.
    WindowSeen {
        id: eyes

        window: view.Window.window
    }

    // The updates, for their page and how many there are in the list. An
    // installation goes on when its page is left.
    SoftwareUpdates {
        id: updates

        active: (view.topPage as DetailPage)?.pageId === "software-update"
    }

    // The space in use, for the Storage page, which has it counted while it
    // is open, and for General.
    Storage {
        id: storage

        active: (view.topPage as DetailPage)?.pageId === "storage"
    }

    // Settings itself looks so at once, as the shell does.
    Binding {
        target: Theme
        property: "colorScheme"
        value: appearance.dark ? Qt.ColorScheme.Dark : Qt.ColorScheme.Light
        when: appearance.available
    }
    Binding {
        target: Theme
        property: "accent"
        value: appearance.accent
        when: appearance.accent !== ""
    }
    Binding {
        target: Theme
        property: "textScale"
        value: access.textScale
    }
    Binding {
        target: Theme
        property: "highContrast"
        value: true
        when: access.highContrast
    }
    Binding {
        target: Theme
        property: "reduceMotion"
        value: true
        when: access.reduceMotion
    }

    SettingsSearch {
        id: search

        catalog: catalog
        query: rootPage.searchText
    }

    Shortcut {
        sequences: [StandardKey.Find]
        onActivated: {
            // A sheet or a question beside the list is answered first.
            if (view.wide && view.isAsking())
                return;
            if (!view.wide)
                navigator.home();
            rootPage.focusSearch();
        }
    }

    TapHandler {
        acceptedButtons: Qt.BackButton
        onTapped: navigator.back()
    }

    // When the page opened last is on the screen, for the log: once a frame
    // that has it in it was made (2), handed to the renderer (3) and shown.
    // One that was still being drawn when the page was opened does not count.
    Connections {
        id: frame

        property int awaited: 0

        target: view.Window.window
        enabled: awaited > 0

        function onAfterAnimating() {
            if (frame.awaited === 1)
                frame.awaited = 2;
        }
        function onAfterSynchronizing() {
            if (frame.awaited === 2)
                frame.awaited = 3;
        }
        function onFrameSwapped() {
            if (frame.awaited !== 3)
                return;
            frame.awaited = 0;
            navigator.shown();
        }
    }

    Item {
        id: area

        anchors.fill: parent
        clip: true

        RootPage {
            id: rootPage

            width: view.wide ? Math.min(280, Math.round(0.3 * area.width)) : area.width
            height: area.height
            compact: view.wide
            above: view.wide ? null : view.firstPage
            focus: true
            catalog: catalog
            search: search
            navigator: navigator
            animated: view.animated
            // General says what there is to do in it.
            values: ({ wifi: wifi.summary, bluetooth: bluetooth.summary, general: updates.summary,
                       appearance: appearance.summary, display: display.summary, sound: sound.summary })
        }

        Rectangle {
            x: rootPage.width
            width: 1
            height: area.height
            visible: view.wide
            color: Theme.color.separator
        }

        // The pages opened: beside the list, or over it.
        Item {
            id: stack

            x: view.wide ? rootPage.width + 1 : 0
            width: area.width - x
            height: area.height
            clip: view.wide

            NumberAnimation {
                id: appear

                target: stack
                property: "opacity"
                from: 0
                to: 1
                duration: Theme.motion.fade
                easing.type: Theme.motion.easeOut
            }
        }
    }

    // The pages' sheets and alerts, over the list as well.
    Item {
        id: overlays

        anchors.fill: parent
    }

    Component {
        id: wifiComponent

        WifiPage {
            catalog: catalog
            wifi: wifi
            onBack: navigator.back()
        }
    }

    Component {
        id: bluetoothComponent

        BluetoothPage {
            catalog: catalog
            bluetooth: bluetooth
            onBack: navigator.back()
        }
    }

    Component {
        id: generalComponent

        GeneralPage {
            catalog: catalog
            navigator: navigator
            values: ({ "software-update": updates.summary, storage: storage.summary })
            onBack: navigator.back()
        }
    }

    Component {
        id: storageComponent

        StoragePage {
            catalog: catalog
            storage: storage
            onBack: navigator.back()
        }
    }

    Component {
        id: soundComponent

        SoundPage {
            catalog: catalog
            sound: sound
            onBack: navigator.back()
        }
    }

    Component {
        id: displayComponent

        DisplayPage {
            catalog: catalog
            display: display
            onBack: navigator.back()
        }
    }

    Component {
        id: keyboardComponent

        KeyboardPage {
            catalog: catalog
            onBack: navigator.back()
        }
    }

    Component {
        id: notificationsComponent

        NotificationsPage {
            catalog: catalog
            onBack: navigator.back()
        }
    }

    Component {
        id: desktopDockComponent

        DesktopDockPage {
            catalog: catalog
            onBack: navigator.back()
        }
    }

    Component {
        id: accessibilityComponent

        AccessibilityPage {
            catalog: catalog
            access: access
            onBack: navigator.back()
        }
    }

    Component {
        id: lockScreenComponent

        LockScreenPage {
            catalog: catalog
            rest: rest
            lock: lock
            onBack: navigator.back()
        }
    }

    Component {
        id: appearanceComponent

        AppearancePage {
            catalog: catalog
            appearance: appearance
            onBack: navigator.back()
        }
    }

    Component {
        id: dateTimeComponent

        DateTimePage {
            catalog: catalog
            seen: eyes.seen
            onBack: navigator.back()
        }
    }

    Component {
        id: raspberryPiComponent

        RaspberryPiPage {
            catalog: catalog
            onBack: navigator.back()
        }
    }

    Component {
        id: softwareUpdateComponent

        SoftwareUpdatePage {
            catalog: catalog
            updates: updates
            onBack: navigator.back()
        }
    }

    Component {
        id: defaultAppsComponent

        DefaultAppsPage {
            catalog: catalog
            onBack: navigator.back()
        }
    }

    Component {
        id: startupAppsComponent

        StartupAppsPage {
            catalog: catalog
            onBack: navigator.back()
        }
    }

    Component {
        id: usersComponent

        UsersPage {
            catalog: catalog
            navigator: navigator
            onBack: navigator.back()
        }
    }

    Component {
        id: aboutComponent

        AboutPage {
            catalog: catalog
            seen: eyes.seen
            onBack: navigator.back()
        }
    }
}
