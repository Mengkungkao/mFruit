// Search for apps: a field and the apps that match, on a card over the
// dimmed screen. Type to search. Up and Down choose an app, Enter starts it
// (the first, unless another is chosen), a tap starts the one tapped.
// Escape closes, and so does a tap beside the card.
pragma ComponentBehavior: Bound
import QtQuick
import MFruit
import MFruit.Shell

Item {
    id: panel

    property alias text: field.text
    // The chosen result.
    property int current: 0
    readonly property int count: search.count

    signal closeRequested
    signal launched(string desktopId)

    // Empty, with the keyboard in the field: as it opens.
    function reset() {
        field.text = "";
        current = 0;
        field.forceActiveFocus();
    }

    function launch(row: int) {
        const id = search.desktopIdAt(row);
        if (id === "")
            return;
        const started = Date.now();
        if (Apps.launch(id)) {
            console.debug(log, "search: started " + id + " in " + (Date.now() - started) + " ms");
            launched(id);
        }
    }

    LoggingCategory {
        id: log

        name: "mfruit.shell.search"
        defaultLogLevel: LoggingCategory.Info
    }

    AppSearch {
        id: search

        query: field.text
        limit: 8
        onQueryChanged: panel.current = 0
    }

    // Beside the card: dimmed, and a tap closes. A MouseArea, not a
    // TapHandler: a handler would see the taps on the card too.
    Rectangle {
        anchors.fill: parent
        color: Theme.color.scrim
        opacity: 0.5

        MouseArea {
            anchors.fill: parent
            onClicked: panel.closeRequested()
        }
    }

    MaterialRect {
        id: card

        x: Math.round((panel.width - width) / 2)
        y: Math.round(panel.height * 0.16)
        width: Math.min(560, panel.width - 2 * Theme.space.xl)
        height: field.height + 2 * Theme.space.sm
                + (results.count > 0 ? results.height + Theme.space.xs : 0)
                + (nothing.visible ? nothing.height + Theme.space.sm : 0)
        radius: Theme.radius.panel
        material: Theme.material.thick

        // Taps on the card stay on the card.
        MouseArea {
            anchors.fill: parent
        }

        SearchField {
            id: field
            objectName: "searchField"

            x: Theme.space.sm
            y: Theme.space.sm
            width: card.width - 2 * Theme.space.sm
            placeholderText: qsTr("Search Apps")
            focus: true

            Keys.onPressed: event => {
                switch (event.key) {
                case Qt.Key_Down:
                    panel.current = Math.min(panel.current + 1, search.count - 1);
                    break;
                case Qt.Key_Up:
                    panel.current = Math.max(panel.current - 1, 0);
                    break;
                case Qt.Key_Return:
                case Qt.Key_Enter:
                    panel.launch(panel.current);
                    break;
                default:
                    return;
                }
                event.accepted = true;
            }
            // After the field's own handler, which clears it.
            Keys.onEscapePressed: panel.closeRequested()
        }

        // At most eight: a column, not a view that makes rows as they show.
        Column {
            id: results

            readonly property int count: search.count

            x: Theme.space.xs
            y: field.y + field.height + Theme.space.xs
            width: card.width - 2 * Theme.space.xs

            Repeater {
                model: search

                delegate: Rectangle {
                    id: result

                    required property int index
                    required property string name
                    required property string subtitle
                    required property string iconName

                    width: results.width
                    height: 52
                    radius: Theme.radius.card
                    color: index === panel.current ? Theme.color.selection : "transparent"

                    Accessible.role: Accessible.Button
                    Accessible.name: name
                    Accessible.description: subtitle
                    Accessible.onPressAction: panel.launch(index)

                    AppIcon {
                        x: Theme.space.xs
                        anchors.verticalCenter: parent.verticalCenter
                        size: 36
                        enabled: false
                        source: Icons.url(result.iconName)
                        color: Theme.color.gray
                        gradientColor: Qt.darker(Theme.color.gray, 1.2)
                    }

                    Column {
                        x: Theme.space.xs + 36 + Theme.space.sm
                        width: result.width - x - Theme.space.sm
                        anchors.verticalCenter: parent.verticalCenter

                        Label {
                            width: parent.width
                            textStyle: Theme.type.body
                            elide: Text.ElideRight
                            text: result.name
                        }
                        Label {
                            width: parent.width
                            visible: text !== ""
                            textStyle: Theme.type.footnote
                            color: Theme.color.secondaryLabel
                            elide: Text.ElideRight
                            text: result.subtitle
                        }
                    }

                    HoverHandler {
                        onHoveredChanged: if (hovered) panel.current = result.index
                    }
                    TapHandler {
                        onTapped: panel.launch(result.index)
                    }
                }
            }
        }

        Label {
            id: nothing

            anchors.horizontalCenter: parent.horizontalCenter
            y: field.y + field.height + Theme.space.sm
            visible: field.text.trim() !== "" && search.count === 0
            textStyle: Theme.type.subheadline
            color: Theme.color.secondaryLabel
            text: qsTr("No Results")
        }
    }
}
