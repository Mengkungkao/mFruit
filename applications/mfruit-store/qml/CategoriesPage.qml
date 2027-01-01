// The categories of mFruit Store: a coloured tile for each, with how many apps
// are in it.
//
// Keys: the arrows move, Enter opens.
pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Templates as T
import MFruit

FocusScope {
    id: page

    // Of AppList.categories, and "all" for all apps: { id, name, count }.
    required property var categories
    required property int columns
    required property real margin
    readonly property alias grid: grid
    readonly property var colors: ({
        all: Theme.color.accent,
        mfruit: Theme.color.mint,
        games: Theme.color.purple,
        graphics: Theme.color.pink,
        media: Theme.color.red,
        office: Theme.color.orange,
        coding: Theme.color.indigo,
        internet: Theme.color.blue,
        education: Theme.color.green,
        science: Theme.color.teal,
        tools: Theme.color.brown,
        system: Theme.color.gray
    })

    signal opened(string id)

    Rectangle {
        anchors.fill: parent
        color: Theme.color.groupedBackground
    }

    GridView {
        id: grid
        objectName: "categories"

        anchors.fill: parent
        anchors.leftMargin: page.margin - Theme.space.xs
        anchors.rightMargin: page.margin - Theme.space.xs
        focus: true
        clip: true
        boundsBehavior: Flickable.StopAtBounds
        cellWidth: Math.floor(width / Math.max(2, page.columns))
        cellHeight: 112
        bottomMargin: Theme.space.xl
        model: page.categories
        highlightMoveDuration: 0

        Keys.onReturnPressed: page.opened(page.categories[currentIndex].id)
        Keys.onEnterPressed: page.opened(page.categories[currentIndex].id)

        header: Item {
            width: grid.width
            height: title.y + title.height + Theme.space.sm

            Label {
                id: title

                x: Theme.space.xs
                y: Theme.space.md
                textStyle: Theme.type.largeTitle
                text: "Categories"
                Accessible.role: Accessible.Heading
            }
        }

        delegate: Item {
            id: cell

            required property var modelData
            required property int index

            width: grid.cellWidth
            height: grid.cellHeight

            T.AbstractButton {
                id: tile
                objectName: "category-" + cell.modelData.id

                readonly property color hue: page.colors[cell.modelData.id] ?? Theme.color.gray

                anchors.fill: parent
                anchors.margins: Theme.space.xs
                // The grid has the keyboard.
                focusPolicy: Qt.NoFocus
                text: cell.modelData.name
                onClicked: {
                    grid.currentIndex = cell.index;
                    page.opened(cell.modelData.id);
                }

                Accessible.role: Accessible.Button
                Accessible.name: text

                background: Rectangle {
                    radius: Theme.radius.panel
                    gradient: Gradient {
                        GradientStop {
                            position: 0
                            color: tile.hue
                        }
                        GradientStop {
                            position: 1
                            color: Qt.darker(tile.hue, 1.25)
                        }
                    }

                    Rectangle {
                        anchors.fill: parent
                        radius: parent.radius
                        visible: tile.down
                        color: Theme.color.highlight
                    }
                    Rectangle {
                        anchors.fill: parent
                        anchors.margins: -4
                        radius: parent.radius + 4
                        visible: grid.activeFocus && cell.GridView.isCurrentItem
                        color: "transparent"
                        border.width: 2
                        border.color: Theme.color.focusRing
                    }
                }
                contentItem: Item {
                    Column {
                        x: Theme.space.md
                        width: parent.width - 2 * x
                        anchors.bottom: parent.bottom
                        anchors.bottomMargin: Theme.space.sm

                        Label {
                            width: parent.width
                            textStyle: Theme.type.headline
                            color: "#ffffff"
                            elide: Text.ElideRight
                            text: tile.text
                        }
                        Label {
                            width: parent.width
                            textStyle: Theme.type.footnote
                            color: "#ffffff"
                            text: cell.modelData.count === 1 ? "1 app" : cell.modelData.count + " apps"
                        }
                    }
                }
            }
        }
    }
}
