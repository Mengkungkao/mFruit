// Everything in mFruit Store's window: where to go (Navigation), Discover, a list
// of apps or the categories, the updates, and the page of the app opened from it, which
// slides in over it. The window's width decides how: layout is "wide" with a sidebar,
// "medium" with a rail of icons, or "narrow" with tabs along the bottom. What
// is open stays open when it changes.
//
// Keys: Escape, Alt+Left or the Back key leave a page or a category; Ctrl+F
// goes to the search field, and Ctrl+1 to Ctrl+4 to the places. The mouse's back
// button leaves a page too, and on a touch screen a swipe from the left edge.
pragma ComponentBehavior: Bound
import QtQuick
import MFruit

FocusScope {
    id: view

    required property Store store
    // What to open at once, as on the command line: see openWord().
    property string startWord: ""
    readonly property alias listPage: listPage
    readonly property alias categoriesPage: categoriesPage
    readonly property string layout: width >= 900 ? "wide" : width >= 600 ? "medium" : "narrow"
    readonly property var places: [
        { id: "discover", title: "Discover", glyph: "star" },
        { id: "categories", title: "Categories", glyph: "shapes" },
        { id: "updates", title: "Updates", glyph: "update" },
        { id: "installed", title: "Installed", glyph: "checkCircle" }
    ]
    // Which of them is shown, and which category, when one is open: "all" has
    // all apps.
    property string place: "discover"
    property string category: ""
    readonly property var categories: store.apps.total === 0 ? []
        : [{ id: "all", name: "All Apps", count: store.apps.total }].concat(store.apps.categories)
    readonly property bool showsCategories: place === "categories" && category === "" && !store.apps.searching
    // Without a list of apps for it all of them are there.
    readonly property bool showsDiscover: place === "discover" && category === "" && !store.apps.searching
                                          && store.discover.rows.length > 0
    // Made when it is first seen.
    readonly property DiscoverPage discoverPage: discoverLoader.item as DiscoverPage
    readonly property bool wantsDiscover: showsDiscover && appPage === null
    onWantsDiscoverChanged: makeDiscover()
    readonly property bool showsUpdates: place === "updates" && !store.apps.searching
    readonly property real margin: layout === "narrow" ? Theme.space.margin : Theme.space.xl
    // Of apps: as many as have the room, up to four.
    readonly property int columns: layout === "narrow" ? 1
                                   : Math.max(2, Math.min(4, Math.floor((stack.width - 2 * margin) / 300)))
    readonly property string placeTitle: places.find(p => p.id === place).title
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

    function makeDiscover() {
        if (wantsDiscover && pendingWord === "")
            discoverLoader.active = true;
    }

    // To one of the places, at its start.
    function goTo(id) {
        if (appPage !== null)
            leave(false);
        listPage.searchText = "";
        category = "";
        place = id;
        listPage.reset();
        discoverPage?.reset();
        if (showsCategories)
            categoriesPage.forceActiveFocus();
    }

    // The keyboard goes back to where it was on what is shown.
    function restoreFocus() {
        if (showsCategories)
            categoriesPage.forceActiveFocus();
        else if (showsDiscover && discoverPage !== null && discoverPage.at >= 0)
            discoverPage.forceActiveFocus();
        else
            listPage.restoreFocus();
    }

    function openCategory(id) {
        category = id;
        listPage.list.currentIndex = 0;
        listPage.list.forceActiveFocus();
    }

    // The packages, when there are any, and the mFruit apps.
    function updateAll() {
        if (store.updates.state === SoftwareUpdates.Available)
            store.updates.install();
        store.updateApps();
    }

    function categoryName(id) {
        const found = categories.find(c => c.id === id);
        return found !== undefined ? found.name : "";
    }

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
        if (!store.complete) {
            pendingWord = word;
            return;
        }
        back();
        listPage.searchText = word;
        listPage.focusSearch();
    }

    function openPending() {
        const word = pendingWord;
        pendingWord = "";
        openWord(word);
        makeDiscover();
    }

    function back() {
        if (appPage !== null) {
            leave(true);
        } else if (category !== "" && !store.apps.searching) {
            category = "";
            restoreFocus();
        }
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
        restoreFocus();
    }

    Keys.onPressed: event => {
        const back = event.key === Qt.Key_Escape || event.key === Qt.Key_Back
                     || (event.key === Qt.Key_Left && (event.modifiers & Qt.AltModifier));
        if (back && (appPage !== null || (category !== "" && !store.apps.searching))) {
            view.back();
            event.accepted = true;
        }
    }

    Component.onCompleted: {
        listPage.searchField.forceActiveFocus();
        openWord(startWord);
        makeDiscover();
        // Moves start with the first frame; the start page just appears.
        Qt.callLater(() => view.animated = true);
    }

    Connections {
        target: view.store.apps

        function onTotalChanged() {
            if (view.store.apps.total === 0)
                return;
            view.openPending();
        }
    }

    Connections {
        target: view.store

        function onChanged() {
            if (view.pendingWord !== "" && view.store.complete)
                view.openPending();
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
    // And as chosen on Settings' Accessibility page.
    AccessChoices {
        id: access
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

    Shortcut {
        sequences: [StandardKey.Find]
        onActivated: {
            if (view.appPage !== null)
                view.leave(true);
            listPage.focusSearch();
        }
    }
    Repeater {
        model: view.places

        Item {
            id: key

            required property var modelData
            required property int index

            Shortcut {
                sequence: "Ctrl+" + (key.index + 1)
                onActivated: view.goTo(key.modelData.id)
            }
        }
    }
    Binding {
        target: view.store.apps
        property: "filter"
        value: view.place === "installed" || view.place === "updates" ? view.place
               : view.category === "all" ? "" : view.category
    }
    // It looks for updates when their page is opened.
    Binding {
        target: view.store.updates
        property: "active"
        value: view.place === "updates"
    }

    TapHandler {
        acceptedButtons: Qt.BackButton
        onTapped: view.back()
    }

    Navigation {
        id: navigation
        objectName: "navigation"

        z: 1
        y: view.layout === "narrow" ? view.height - height : 0
        width: view.layout === "narrow" ? view.width : implicitWidth
        height: view.layout === "narrow" ? implicitHeight : view.height
        layout: view.layout
        places: view.places
        current: view.place
        badges: ({ updates: view.store.updateCount })
        onChosen: id => view.goTo(id)
    }

    Item {
        id: stack
        objectName: "stack"

        x: view.layout === "narrow" ? 0 : navigation.width
        width: view.width - x
        height: view.layout === "narrow" ? view.height - navigation.height : view.height
        clip: true

        ListPage {
            id: listPage

            width: stack.width
            height: stack.height
            focus: true
            store: view.store
            animated: view.animated
            visible: !gone && !view.showsCategories
            title: view.category !== "" ? view.categoryName(view.category)
                   : view.place === "discover" && view.store.discover.empty ? "All Apps" : view.placeTitle
            showsLogo: view.place === "discover" && view.category === ""
            backText: view.category !== "" ? view.placeTitle : ""
            showsList: !view.showsDiscover
            bodyScrolled: view.discoverPage !== null && !view.discoverPage.atYBeginning
            columns: view.columns
            margin: view.margin
            searchHost: view.layout === "wide" ? navigation.searchSlot : null
            header: view.showsUpdates ? updatesHeader : null
            footer: view.showsUpdates ? updatesFooter : null
            onOpened: appId => view.openApp(appId)
            onGot: appId => view.store.get(appId)
            onCancelled: appId => view.store.cancel(appId)
            onLaunched: appId => view.store.open(appId)
            onBackClicked: view.back()
            onBodyEntered: view.discoverPage?.enter()
            onSearched: {
                if (view.appPage !== null)
                    view.leave(false);
            }
        }

        CategoriesPage {
            id: categoriesPage

            width: stack.width
            height: stack.height
            visible: view.showsCategories
            categories: view.categories
            columns: view.columns
            margin: view.margin
            onOpened: id => view.openCategory(id)
        }
    }

    Loader {
        id: discoverLoader

        parent: listPage.bodySlot
        anchors.fill: parent
        active: false
        sourceComponent: DiscoverPage {
            store: view.store
            columns: view.columns
            onOpened: appId => view.openApp(appId)
            onCategoryWanted: id => view.openCategory(id)
            onExited: listPage.searchField.forceActiveFocus()
        }
    }
    Component {
        id: updatesHeader

        UpdatesHeader {
            width: listPage.list.width
            store: view.store
            appCount: listPage.list.count
            onUpdateAll: {
                if (view.store.updates.removals.length > 0)
                    updateAlert.open();
                else
                    view.updateAll();
            }
            onRestart: restartAlert.open()
            onEntered: listPage.enterList()
            onExited: listPage.searchField.forceActiveFocus()
        }
    }
    Component {
        id: updatesFooter

        UpdatesFooter {
            width: listPage.list.width
            store: view.store
        }
    }
    Alert {
        id: updateAlert
        objectName: "updateAlert"

        readonly property var goes: view.store.updates.removals

        z: 3
        title: goes.length === 1 ? "Remove 1 package?" : "Remove " + goes.length + " packages?"
        message: "Installing the updates also removes " + goes.slice(0, 5).join(", ")
                 + (goes.length > 5 ? " and " + (goes.length - 5) + " more." : ".")
        buttons: [{ text: "Cancel", role: "cancel" }, { text: "Update All", role: "default" }]
        onClicked: index => {
            if (index === 1)
                view.updateAll();
        }
    }
    Alert {
        id: restartAlert
        objectName: "restartAlert"

        z: 3
        title: "Restart this computer?"
        message: "All open apps close. Save your work first."
        buttons: [{ text: "Cancel", role: "cancel" }, { text: "Restart", role: "default" }]
        onClicked: index => {
            if (index === 1)
                view.store.restart();
        }
    }

    // What was asked for in a list did not work. An app's own page says so
    // itself.
    Connections {
        target: view.store

        function onGetFailed(appId: string, name: string, problem: string) {
            if (view.appPage !== null && view.appPage.app.id === appId)
                return;
            listAlert.appId = appId;
            listAlert.title = name;
            listAlert.message = problem;
            listAlert.open();
        }
        function onRestartFailed(message: string) {
            listAlert.appId = "";
            listAlert.title = "Not Restarted";
            listAlert.message = message;
            listAlert.open();
        }
        function onOpenFailed(message: string) {
            if (view.appPage !== null)
                return;
            listAlert.appId = "";
            listAlert.title = "Not Opened";
            listAlert.message = message;
            listAlert.open();
        }
    }
    Alert {
        id: listAlert
        objectName: "listAlert"

        property string appId: ""

        z: 3
        buttons: appId === "" ? [{ text: "OK", role: "default" }]
                              : [{ text: "OK", role: "cancel" }, { text: "Show App", role: "default" }]
        onClicked: index => {
            if (index === 1)
                view.openApp(appId);
            else if (view.appPage === null && !view.showsCategories)
                Qt.callLater(view.restoreFocus);
        }
    }

    Component {
        id: appComponent

        AppPage {
            width: stack.width
            height: stack.height
            store: view.store
            margin: view.margin
            backTitle: listPage.title
            animated: view.animated
            onBack: view.back()
        }
    }
}
