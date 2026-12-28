// Everything in mFruit Store's window: the list of apps, and the page of the
// app opened from it, which slides in over it.
//
// Keys: Escape, Alt+Left or the Back key leave the page; Ctrl+F goes back to
// the list and its search field. The mouse's back button leaves a page too,
// and on a touch screen a swipe from the left edge.
pragma ComponentBehavior: Bound
import QtQuick
import MFruit

FocusScope {
    id: view

    required property Store store
    // What to open at once, as on the command line: see openWord().
    property string startWord: ""
    readonly property alias listPage: listPage
    // The app's page, while one is open.
    property AppPage appPage: null
    readonly property string title: appPage !== null ? appPage.app.name : "mFruit Store"
    // Every page is where it is going.
    readonly property bool settled: leavingCount === 0
                                    && (appPage === null || (appPage.slide === 0 && appPage.opacity === 1))
    property int leavingCount: 0
    // Pages move only once the window is there.
    property bool animated: false
    // Asked for before there was a list.
    property string pendingWord: ""

    // The page of an app, by its ID.
    function openApp(id) {
        const software = store.package(id);
        if (software === null)
            return;
        if (appPage !== null) {
            if (appPage.app.id === id)
                return;
            leave(false);
        }
        const animate = animated && width > 0;
        const page = appComponent.createObject(stack, {
            app: store.apps.app(id),
            software: software,
            slide: animate && !Theme.reduceMotion ? stack.width : 0,
            opacity: animate && Theme.reduceMotion ? 0 : 1
        }) as AppPage;
        listPage.above = page;
        appPage = page;
        page.slide = 0;
        page.opacity = 1;
        page.forceActiveFocus();
    }

    // The page of an app, by its ID, its package or its desktop file; or, for
    // any other word, what search finds for it.
    function openWord(word) {
        if (word === "")
            return;
        if (store.apps.total === 0) {
            pendingWord = word;
            return;
        }
        const id = store.apps.find(word);
        if (id !== "") {
            openApp(id);
            return;
        }
        back();
        listPage.searchText = word;
        listPage.focusSearch();
    }

    function back() {
        if (appPage !== null)
            leave(true);
    }

    function leave(animate) {
        const page = appPage;
        appPage = null;
        leavingCount += 1;
        page.leaving = true;
        page.finished.connect(() => {
            if (listPage.above === page)
                listPage.above = null;
            leavingCount -= 1;
            page.destroy();
        });
        if (!animate || !animated || width <= 0) {
            page.finish();
        } else {
            if (Theme.reduceMotion)
                page.opacity = 0;
            else
                page.slide = stack.width;
            page.finishIfGone();
        }
        listPage.restoreFocus();
    }

    Keys.onPressed: event => {
        const back = event.key === Qt.Key_Escape || event.key === Qt.Key_Back
                     || (event.key === Qt.Key_Left && (event.modifiers & Qt.AltModifier));
        if (back && appPage !== null) {
            view.back();
            event.accepted = true;
        }
    }

    Component.onCompleted: {
        openWord(startWord);
        // Moves start with the first frame; the start page just appears.
        Qt.callLater(() => view.animated = true);
    }

    Connections {
        target: view.store.apps

        function onTotalChanged() {
            const word = view.pendingWord;
            view.pendingWord = "";
            view.openWord(word);
        }
    }

    // The desktop's light or dark and its accent.
    Binding {
        target: Theme
        property: "colorScheme"
        value: view.store.dark ? Qt.ColorScheme.Dark : Qt.ColorScheme.Light
        when: view.store.accent !== ""
    }
    Binding {
        target: Theme
        property: "accent"
        value: view.store.accent
        when: view.store.accent !== ""
    }

    Shortcut {
        sequences: [StandardKey.Find]
        onActivated: {
            view.back();
            listPage.focusSearch();
        }
    }

    TapHandler {
        acceptedButtons: Qt.BackButton
        onTapped: view.back()
    }

    Item {
        id: stack

        anchors.fill: parent
        clip: true

        ListPage {
            id: listPage

            width: stack.width
            height: stack.height
            focus: true
            store: view.store
            animated: view.animated
            onOpened: appId => view.openApp(appId)
        }
    }

    Component {
        id: appComponent

        AppPage {
            width: stack.width
            height: stack.height
            store: view.store
            backTitle: "mFruit Store"
            animated: view.animated
            onBack: view.back()
        }
    }
}
