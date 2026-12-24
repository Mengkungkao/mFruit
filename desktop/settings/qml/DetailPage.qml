// A page of Settings opened from the list: its icon, name and what it is
// for, and the settings it will hold. In this version the pages are
// placeholders: they list their settings, which do not work yet.
//
// Opened at one of its settings (from search, or mfruit-settings PAGE/ITEM),
// the page scrolls to it and lights it up for a moment.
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
    // The setting lit up, for tests.
    readonly property string highlightedItem: flash.item

    signal back()

    // Scrolls to a setting and lights it up.
    function highlight(item) {
        flash.item = "";
        if (item === "")
            return;
        for (const row of rows.children) {
            if (row.objectName === "item-" + item) {
                reveal(row);
                flash.item = item;
                flash.restart();
                return;
            }
        }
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

    Accessible.role: Accessible.Pane
    Accessible.name: info.title ?? ""

    // Once laid out: to the setting asked for.
    Component.onCompleted: Qt.callLater(() => page.highlight(page.itemId))

    NavigationBar {
        id: bar

        width: parent.width
        z: 1
        title: page.info.title ?? ""
        // The small title once the large one has scrolled under the bar.
        titleShown: flick.contentY > header.y + header.height - Theme.space.xl
        lineShown: flick.contentY > 0
        backTitle: page.backTitle
        onBack: page.back()
    }

    Flickable {
        id: flick

        anchors.fill: parent
        anchors.topMargin: bar.height
        contentWidth: width
        contentHeight: content.height + Theme.space.xxl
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
            x: (flick.width - width) / 2
            spacing: Theme.space.xl

            // The page's icon, name and summary, on a card.
            Rectangle {
                id: header

                width: parent.width
                height: headerColumn.height + 2 * Theme.space.xl
                radius: Theme.radius.card
                color: Theme.color.secondaryGroupedBackground

                Column {
                    id: headerColumn

                    y: Theme.space.xl
                    x: Theme.space.lg
                    width: parent.width - 2 * Theme.space.lg
                    spacing: Theme.space.sm

                    AppIcon {
                        anchors.horizontalCenter: parent.horizontalCenter
                        size: 64
                        glyph: page.info.glyph ?? ""
                        color: Theme.color[page.info.tint ?? "gray"]
                        enabled: false
                    }
                    Label {
                        objectName: "pageTitle"

                        width: parent.width
                        horizontalAlignment: Text.AlignHCenter
                        textStyle: Theme.type.title2
                        wrapMode: Text.Wrap
                        text: page.info.title ?? ""
                        Accessible.role: Accessible.Heading
                    }
                    Label {
                        width: parent.width
                        horizontalAlignment: Text.AlignHCenter
                        textStyle: Theme.type.callout
                        color: Theme.color.secondaryLabel
                        wrapMode: Text.Wrap
                        text: page.info.summary ?? ""
                    }
                }
            }

            GroupedList {
                width: parent.width
                header: "On this page"
                footer: "These settings are not ready yet: they come with a later version of mFruit OS."

                Column {
                    id: rows

                    width: parent.width

                    Repeater {
                        model: page.info.items ?? []

                        ListRow {
                            id: row

                            required property var modelData
                            required property int index

                            objectName: "item-" + modelData.id
                            width: rows.width
                            text: modelData.title
                            value: "Not yet"
                            focusPolicy: Qt.NoFocus
                            hoverEnabled: false

                            // The setting asked for, lit up for a moment.
                            Rectangle {
                                anchors.fill: parent
                                z: -1
                                topLeftRadius: row.first ? Theme.radius.card : 0
                                topRightRadius: row.first ? Theme.radius.card : 0
                                bottomLeftRadius: row.last ? Theme.radius.card : 0
                                bottomRightRadius: row.last ? Theme.radius.card : 0
                                color: Theme.color.accent
                                opacity: flash.item === row.modelData.id ? flash.level : 0
                            }
                        }
                    }
                }
            }
        }
    }

    // The light on the setting asked for: on at once, then fading.
    QtObject {
        id: flash

        property string item: ""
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

    // A swipe from the left edge takes the page back, as on a phone.
    Item {
        width: Theme.space.lg
        height: parent.height
        z: 2

        DragHandler {
            id: edgeSwipe

            target: null
            yAxis.enabled: false
            acceptedDevices: PointerDevice.TouchScreen
            grabPermissions: PointerHandler.CanTakeOverFromAnything
            onActiveChanged: {
                page.dragging = active;
                if (active)
                    return;
                if (page.slide > page.width / 3 || centroid.velocity.x > 500)
                    page.back();
                else
                    page.slide = 0;
            }
            // In the window's coordinates: the strip moves with the page.
            onCentroidChanged: {
                if (active)
                    page.slide = Math.max(0, centroid.scenePosition.x - centroid.scenePressPosition.x);
            }
        }
    }
}
