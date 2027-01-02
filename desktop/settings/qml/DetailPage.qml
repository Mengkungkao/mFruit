// A page of Settings opened from the list: its icon, name and what it is
// for on a line, and under it the page's own settings (content). Sheets and
// alerts go in overlay, over the whole window. Beside the list, in a wide
// window, the page has no bar, as there is nothing to go back to; one that is
// inside another page has the way back to that one.
//
//     DetailPage {
//         GroupedList { objectName: "item-wifi"; ListRow { text: "Wi-Fi"; accessory: ListRow.Toggle } }
//         overlay: [Sheet { id: password }]
//     }
//
// A page whose settings may wait for a restart gives restartSystem: a bar at
// its bottom edge then says which do, with Restart Now (RestartBar).
//
// A page that shows its settings only to the person is shut until it knows who
// it is (LockScreenPage).
//
// Opened at one of its settings (from search, or mfruit-settings PAGE/ITEM),
// the page scrolls to the thing named "item-" + that setting's id and
// lights it up for a moment.
pragma ComponentBehavior: Bound
import QtQuick
import MFruit

StackPage {
    id: page

    required property Catalog catalog
    required property string pageId
    property string itemId: ""
    readonly property var info: catalog.page(pageId)
    readonly property alias flickable: flick
    // Beside the list, not over it.
    property bool beside: false
    // The page this one is inside, or "".
    readonly property string parentId: info.parent ?? ""
    readonly property bool showsBar: !beside || parentId !== ""
    // What sheets and alerts go over: the view gives its own layer, so that
    // they cover the list beside the page too.
    property Item overlayHost: page
    // The page's settings, under its heading.
    default property alias content: content.data
    // Over everything: its sheets and alerts.
    property alias overlay: overlayLayer.data
    // The computer's settings, on a page where some wait for a restart.
    property SystemSettings restartSystem: null
    // Its settings do not show yet.
    property bool shut: false
    // Why the page itself wants one, in a sentence; "" when it does not.
    property string restartReason: ""
    // For tests.
    readonly property alias restartBar: restartBar
    readonly property alias restartAlert: restartAlert
    // The setting lit up, for tests.
    readonly property string highlightedItem: flash.item

    signal back()

    // The item called name, among parent's children and theirs.
    function findItem(parent, name) {
        for (const child of parent.children) {
            if (child.objectName === name)
                return child;
            const found = findItem(child, name);
            if (found !== null)
                return found;
        }
        return null;
    }

    // What the keyboard goes to scrolls into view, as with Tab.
    readonly property Item keyboardItem: Window.activeFocusItem
    // The last of the page's settings that had the keyboard.
    property Item lastSetting: null
    onKeyboardItemChanged: {
        if (isSetting(keyboardItem))
            lastSetting = keyboardItem;
        Qt.callLater(revealKeyboard);
    }

    // Whether it is among the page's settings, not its bar or an overlay.
    function isSetting(item) {
        for (let above = item?.parent ?? null; above !== null; above = above.parent) {
            if (above === content)
                return true;
        }
        return false;
    }

    // For when an alert closes: the keyboard back to where it was.
    function giveBackKeyboard() {
        (lastSetting ?? page).forceActiveFocus();
    }

    function revealKeyboard() {
        // Not what the mouse went to: that is in view, and would move.
        // qmllint disable missing-property
        if (keyboardItem?.visualFocus !== true)
            return;
        // qmllint enable missing-property
        if (isSetting(keyboardItem))
            reveal(keyboardItem);
    }

    // Scrolls to a setting and lights it up.
    function highlight(item) {
        flash.item = "";
        flash.target = null;
        if (item === "" || shut)
            return;
        const target = findItem(content, "item-" + item);
        if (target === null)
            return;
        reveal(target);
        const at = target.mapToItem(flick.contentItem, 0, 0);
        flashRect.x = at.x;
        flashRect.y = at.y;
        flashRect.width = target.width;
        flashRect.height = target.height;
        // A row takes the card's corners at the top and the bottom.
        const row = target.first !== undefined;
        flashRect.topLeftRadius = flashRect.topRightRadius = !row || target.first ? Theme.radius.card : 0;
        flashRect.bottomLeftRadius = flashRect.bottomRightRadius = !row || target.last ? Theme.radius.card : 0;
        flash.target = target;
        flash.item = item;
        flash.restart();
    }

    function reveal(item) {
        const top = item.mapToItem(content, 0, 0).y;
        const bottom = top + item.height;
        const margin = Theme.space.xxl;
        if (top - margin < flick.contentY)
            flick.contentY = Math.max(0, top - margin);
        else if (bottom + margin > flick.contentY + flick.height)
            flick.contentY = Math.max(0, Math.min(flick.contentHeight - flick.height, bottom + margin - flick.height));
    }

    // Beside the list the page over this one covers all of it.
    visible: !gone && !(beside && covered)

    Accessible.role: Accessible.Pane
    Accessible.name: info.title ?? ""

    // Once laid out: to the setting asked for.
    Component.onCompleted: Qt.callLater(() => page.highlight(page.itemId))
    onShutChanged: Qt.callLater(() => page.highlight(page.itemId))

    NavigationBar {
        id: bar

        width: parent.width
        z: 1
        visible: page.showsBar
        title: page.info.title ?? ""
        // The title in the bar once the heading has scrolled under it.
        titleShown: flick.contentY > header.y + header.height - Theme.space.sm
        lineShown: flick.contentY > 0
        backTitle: page.beside && page.parentId !== "" ? page.catalog.page(page.parentId).title ?? "" : page.backTitle
        onBack: page.back()
    }

    Flickable {
        id: flick

        anchors.fill: parent
        anchors.topMargin: page.showsBar ? bar.height : 0
        anchors.bottomMargin: restartBar.height
        contentWidth: width
        contentHeight: content.y + content.height + Theme.space.xxl
        boundsBehavior: Flickable.StopAtBounds
        clip: true

        Behavior on contentY {
            enabled: !Theme.reduceMotion && page.animated

            Spring {
                preset: Theme.motion.smooth
            }
        }

        Column {
            id: content

            width: Math.min(flick.width - 2 * Theme.space.margin, 680)
            // On whole pixels: half of one blurs every edge.
            x: Math.round((flick.width - width) / 2)
            y: page.showsBar ? 0 : Theme.space.md
            spacing: Theme.space.lg

            // The page's icon, name and summary.
            Item {
                id: header

                width: parent.width
                height: Math.max(icon.height, names.height)

                AppIcon {
                    id: icon

                    x: Theme.space.xxs
                    anchors.verticalCenter: parent.verticalCenter
                    size: 40
                    glyph: page.info.glyph ?? ""
                    color: Theme.color[page.info.tint ?? "gray"]
                    enabled: false
                }
                Column {
                    id: names

                    anchors.verticalCenter: parent.verticalCenter
                    x: icon.x + icon.width + Theme.space.sm
                    width: parent.width - x

                    Label {
                        objectName: "pageTitle"

                        width: parent.width
                        textStyle: Theme.type.title3
                        wrapMode: Text.Wrap
                        text: page.info.title ?? ""
                        Accessible.role: Accessible.Heading
                    }
                    Label {
                        width: parent.width
                        textStyle: Theme.type.subheadline
                        color: Theme.color.secondaryLabel
                        wrapMode: Text.Wrap
                        text: page.info.summary ?? ""
                    }
                }
            }
        }

        // The setting asked for, lit up for a moment.
        Rectangle {
            id: flashRect

            z: 1
            color: Theme.color.accent
            opacity: flash.level
            visible: flash.target !== null
        }
    }

    // The light on the setting asked for: on at once, then fading.
    QtObject {
        id: flash

        property string item: ""
        property Item target: null
        property real level: 0

        function restart() {
            fade.stop();
            level = 0.22;
            fade.start();
        }

        readonly property SequentialAnimation fade: SequentialAnimation {
            PauseAnimation {
                duration: 900
            }
            NumberAnimation {
                target: flash
                property: "level"
                to: 0
                duration: 700
            }
        }
    }

    BackSwipe {
        target: page
        visible: !page.beside
        onBack: page.back()
    }

    RestartBar {
        id: restartBar

        width: parent.width
        anchors.bottom: parent.bottom
        contentWidth: content.width
        system: page.restartSystem
        reason: page.restartReason
        onAsked: restartAlert.open()
    }

    // Sheets and alerts, over everything else. They go with the page.
    Item {
        id: overlayLayer

        parent: page.overlayHost
        anchors.fill: parent
        z: 3
        visible: !page.gone
    }

    Alert {
        id: restartAlert
        objectName: "restartAlert"

        parent: page.overlayHost
        z: 4
        title: "Restart now?"
        message: "Apps that are open are closed. Save your work in them first."
        buttons: [{ text: "Cancel", role: "cancel" }, { text: "Restart", role: "default" }]
        onClicked: index => {
            restartBar.row.forceActiveFocus();
            if (index === 1)
                page.restartSystem.restart();
        }
    }
}
