// Everything in the Settings window: the list of pages and the pages opened
// from it, in a stack, the last on top. The Navigator says which pages are
// open; this view follows it, sliding each new page in from the right and
// each page left out to the right, the one under it coming back.
//
// Keys: Escape, Alt+Left or the Back key leave a page; Ctrl+F goes back to
// the list and its search field. The mouse's back button leaves a page too,
// and on a touch screen a swipe from the left edge.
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
    readonly property alias updates: updates
    // The page on top, and whether every page is where it is going.
    property StackPage topPage: rootPage
    readonly property bool settled: leavingCount === 0 && topPage !== null && topPage.slide === 0
                                    && topPage.opacity === 1
    property int leavingCount: 0
    // Pages move only once the window is there.
    property bool animated: false

    function push(pageId, itemId) {
        const animate = animated && width > 0;
        const below = topPage;
        const component = pageId === "wifi" ? wifiComponent
                        : pageId === "bluetooth" ? bluetoothComponent
                        : pageId === "sound" ? soundComponent
                        : pageId === "display" ? displayComponent
                        : pageId === "appearance" ? appearanceComponent
                        : pageId === "datetime" ? dateTimeComponent
                        : pageId === "raspberry-pi" ? raspberryPiComponent
                        : pageId === "software-update" ? softwareUpdateComponent : aboutComponent;
        const page = component.createObject(stack, {
            pageId: pageId,
            itemId: itemId,
            backTitle: below === rootPage ? "Settings" : (below as DetailPage).info.title,
            width: Qt.binding(() => stack.width),
            height: Qt.binding(() => stack.height),
            animated: Qt.binding(() => view.animated),
            slide: animate && !Theme.reduceMotion ? stack.width : 0,
            opacity: animate && Theme.reduceMotion ? 0 : 1
        });
        below.above = page;
        topPage = page;
        page.slide = 0;
        page.opacity = 1;
        page.forceActiveFocus();
    }

    function pop(count) {
        for (let i = 0; i < count && topPage !== rootPage; ++i) {
            const page = topPage;
            const below = pageBelow(page);
            topPage = below;
            leavingCount += 1;
            page.leaving = true;
            page.finished.connect(() => {
                below.above = null;
                leavingCount -= 1;
                page.destroy();
            });
            if (!animated || width <= 0) {
                page.finished();
            } else {
                if (Theme.reduceMotion)
                    page.opacity = 0;
                else
                    page.slide = stack.width;
                page.finishIfGone();
            }
        }
        if (topPage === rootPage)
            rootPage.restoreFocus();
        else
            topPage.forceActiveFocus();
    }

    function pageBelow(page) {
        for (const child of stack.children) {
            if (child instanceof StackPage && child.above === page)
                return child;
        }
        return rootPage;
    }

    Keys.onPressed: event => {
        const back = event.key === Qt.Key_Escape || event.key === Qt.Key_Back
                     || (event.key === Qt.Key_Left && (event.modifiers & Qt.AltModifier));
        if (back && navigator.depth > 1) {
            navigator.back();
            event.accepted = true;
        }
    }

    Component.onCompleted: {
        if (startPath !== "")
            navigator.openPath(startPath);
        // Moves start with the first frame; the start page just appears.
        Qt.callLater(() => view.animated = true);
    }

    Catalog {
        id: catalog
    }

    Navigator {
        id: navigator

        catalog: catalog
        onPushed: (page, item) => view.push(page, item)
        onPopped: count => view.pop(count)
        onHighlighted: item => {
            if (view.topPage !== view.rootPage)
                (view.topPage as DetailPage).highlight(item);
        }
    }

    // Wi-Fi, for its page and the value beside it in the list; it scans
    // while its page is on top.
    Wifi {
        id: wifi

        active: (view.topPage as DetailPage)?.pageId === "wifi"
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

    // The updates, for their page and how many there are in the list. An
    // installation goes on when its page is left.
    SoftwareUpdates {
        id: updates

        active: (view.topPage as DetailPage)?.pageId === "software-update"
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

    SettingsSearch {
        id: search

        catalog: catalog
        query: rootPage.searchText
    }

    Shortcut {
        sequences: [StandardKey.Find]
        onActivated: {
            navigator.home();
            rootPage.focusSearch();
        }
    }

    TapHandler {
        acceptedButtons: Qt.BackButton
        onTapped: navigator.back()
    }

    Item {
        id: stack

        anchors.fill: parent
        clip: true

        RootPage {
            id: rootPage

            width: stack.width
            height: stack.height
            focus: true
            catalog: catalog
            search: search
            navigator: navigator
            animated: view.animated
            values: ({ wifi: wifi.summary, bluetooth: bluetooth.summary, sound: sound.summary,
                       display: display.summary, appearance: appearance.summary,
                       "software-update": updates.summary })
        }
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
        id: aboutComponent

        AboutPage {
            catalog: catalog
            onBack: navigator.back()
        }
    }
}
