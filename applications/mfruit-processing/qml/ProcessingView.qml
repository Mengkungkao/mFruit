// What is in Processing's window: the figures, the list, and the details of
// what was clicked.
//
// Keys: the list has the keyboard at first. Up and Down move, Enter opens the
// details; typing goes into the search field, and so does Ctrl+F; Escape
// clears it and goes back to the list.
pragma ComponentBehavior: Bound
import QtQuick
import MFruit

FocusScope {
    id: view

    required property Activity activity
    readonly property ActivityList rows: activity.list
    // One column of figures less, and Who under the name.
    readonly property bool narrow: width < 640
    readonly property bool low: height < 560
    // Over the on-screen keyboard of a small screen: only the search field
    // and what it finds have room, and not the title and the figures.
    readonly property bool squeezed: height < 420
    readonly property real margin: narrow ? Theme.space.margin : Theme.space.xl
    readonly property real pageWidth: Math.min(width - 2 * margin, 1100)
    // How long the rows wait after the pointer moved over them.
    property int pause: 3000
    readonly property bool asking: sheet.opened || quitAlert.opened || forceAlert.opened || failedAlert.opened

    function openRow(row: int): void {
        const key = rows.keyAt(row);
        if (key === "")
            return;
        list.currentIndex = row;
        activity.choose(key);
        sheet.open();
        details.forceActiveFocus();
    }

    function enterList(): void {
        if (list.currentIndex < 0 && list.count > 0)
            list.currentIndex = 0;
        list.forceActiveFocus();
    }

    // The desktop's light or dark and its accent.
    Binding {
        target: Theme
        property: "colorScheme"
        value: view.activity.dark ? Qt.ColorScheme.Dark : Qt.ColorScheme.Light
        when: view.activity.accent !== ""
    }
    Binding {
        target: Theme
        property: "accent"
        value: view.activity.accent
        when: view.activity.accent !== ""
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

    Connections {
        target: view.activity

        function onEnded(): void {
            quitAlert.close();
            forceAlert.close();
            sheet.close();
            list.forceActiveFocus();
        }
        function onFailed(name: string, why: string): void {
            failedAlert.title = "\u201c" + name + "\u201d could not be quit";
            failedAlert.message = why;
            failedAlert.open();
        }
    }

    Shortcut {
        sequences: [StandardKey.Find]
        enabled: !view.asking
        onActivated: field.forceActiveFocus()
    }

    Item {
        id: top

        x: Math.round((view.width - width) / 2)
        y: Theme.space.sm
        width: view.pageWidth
        height: tools.y + tools.height

        Label {
            id: title

            height: Math.max(40, implicitHeight)
            visible: !view.squeezed
            textStyle: Theme.type.title1
            emphasized: true
            text: "Processing"
        }

        Grid {
            id: tiles

            readonly property int shown: view.activity.temperature.available ? 4 : 3
            readonly property real tileWidth: (width - (columns - 1) * spacing) / columns

            y: title.height + Theme.space.xs
            width: parent.width
            visible: !view.squeezed
            columns: view.narrow ? 2 : shown
            spacing: Theme.space.sm

            MeterTile {
                objectName: "processor"
                width: tiles.tileWidth
                low: view.low || view.narrow
                title: "Processor"
                meter: view.activity.processor
            }
            MeterTile {
                objectName: "memory"
                width: tiles.tileWidth
                low: view.low || view.narrow
                title: "Memory"
                meter: view.activity.memory
            }
            MeterTile {
                objectName: "network"
                width: tiles.tileWidth
                low: view.low || view.narrow
                title: "Network"
                meter: view.activity.network
            }
            MeterTile {
                objectName: "temperature"
                width: tiles.tileWidth
                visible: view.activity.temperature.available
                low: view.low || view.narrow
                title: "Temperature"
                meter: view.activity.temperature
            }
        }

        Item {
            id: tools

            y: view.squeezed ? 0 : tiles.y + tiles.height + Theme.space.md
            width: parent.width
            height: view.narrow ? segments.height + Theme.space.xs + field.height : field.height

            SegmentedControl {
                id: segments

                objectName: "segments"
                width: view.narrow ? parent.width : 240
                anchors.verticalCenter: view.narrow ? undefined : field.verticalCenter
                model: ["Apps", "Everything"]
                currentIndex: view.rows.everything ? 1 : 0
                onActivated: index => view.rows.everything = index === 1
            }
            SearchField {
                id: field

                objectName: "search"
                x: parent.width - width
                y: parent.height - height
                width: view.narrow ? parent.width : 280
                onTextChanged: {
                    view.rows.search = text;
                    // Down goes to the first line that was found.
                    list.currentIndex = -1;
                }
                onAccepted: view.openRow(0)
                Keys.onDownPressed: view.enterList()
                Keys.onEscapePressed: {
                    clear();
                    list.forceActiveFocus();
                }
            }
        }
    }

    Item {
        id: headings

        // The figures have 16 at their right, where the headings have an arrow.
        readonly property real whoWidth: view.narrow ? 0 : 160 * Theme.textScale
        readonly property real cpuWidth: (view.narrow ? 48 : 104) * Theme.textScale + 16
        readonly property real memoryWidth: (view.narrow ? 68 : 104) * Theme.textScale + 16

        anchors.top: top.bottom
        anchors.topMargin: Theme.space.xs
        x: top.x + Theme.space.md
        width: top.width - 2 * Theme.space.md
        height: 32

        ListHeading {
            objectName: "byName"
            text: "Name"
            ordered: view.rows.column === ActivityList.Name
            descending: view.rows.descending
            onClicked: view.rows.orderBy(ActivityList.Name)
        }
        ListHeading {
            objectName: "byWho"
            x: parent.width - headings.memoryWidth - headings.cpuWidth - headings.whoWidth
            visible: headings.whoWidth > 0
            text: "Who"
            ordered: view.rows.column === ActivityList.Who
            descending: view.rows.descending
            onClicked: view.rows.orderBy(ActivityList.Who)
        }
        ListHeading {
            objectName: "byProcessor"
            x: parent.width - headings.memoryWidth - width
            overFigures: true
            text: "Processor"
            ordered: view.rows.column === ActivityList.Processor
            descending: view.rows.descending
            onClicked: view.rows.orderBy(ActivityList.Processor)
        }
        ListHeading {
            objectName: "byMemory"
            x: parent.width - width
            overFigures: true
            text: "Memory"
            ordered: view.rows.column === ActivityList.Memory
            descending: view.rows.descending
            onClicked: view.rows.orderBy(ActivityList.Memory)
        }
    }

    Rectangle {
        anchors.top: headings.bottom
        anchors.bottom: parent.bottom
        anchors.bottomMargin: Theme.space.md
        x: top.x
        width: top.width
        radius: Theme.radius.card
        color: Theme.color.secondaryGroupedBackground

        ListView {
            id: list

            objectName: "list"
            anchors.fill: parent
            anchors.topMargin: Theme.space.xxs
            anchors.bottomMargin: Theme.space.xxs
            clip: true
            focus: true
            activeFocusOnTab: true
            currentIndex: -1
            reuseItems: true
            boundsBehavior: Flickable.StopAtBounds
            model: view.rows

            Keys.onReturnPressed: view.openRow(currentIndex)
            Keys.onEnterPressed: view.openRow(currentIndex)
            Keys.onPressed: event => {
                // A letter starts a search with it.
                if (event.text.trim() !== "" && event.text >= " " && event.text !== "\u007f"
                        && !(event.modifiers & (Qt.ControlModifier | Qt.AltModifier | Qt.MetaModifier))) {
                    field.forceActiveFocus();
                    field.insert(field.length, event.text);
                    event.accepted = true;
                }
            }

            delegate: ActivityRow {
                id: line

                required property int index
                required property string name
                required property string picture
                required property string glyphName
                required who
                required cpuText
                required memoryText
                required busy

                width: ListView.view.width
                text: name
                iconSource: picture === "" ? "" : Icons.url(picture)
                glyph: iconSource.toString() === "" ? glyphName : ""
                whoWidth: headings.whoWidth
                cpuWidth: headings.cpuWidth
                memoryWidth: headings.memoryWidth
                last: index === ListView.view.count - 1
                current: ListView.isCurrentItem && list.activeFocus
                onClicked: view.openRow(index)
            }

            // A row slides to its new place.
            move: Transition {
                NumberAnimation {
                    property: "y"
                    duration: Theme.motion.medium
                    easing.type: Theme.motion.easeOut
                }
            }
            moveDisplaced: move
            displaced: move
        }

        // The rows wait while the pointer moves over them, or while they are
        // scrolled: a row that jumps away cannot be clicked.
        HoverHandler {
            id: pointer

            property point last
            property bool moves: false

            // It is told again when only the rows under it changed.
            onPointChanged: {
                if (point.scenePosition === last)
                    return;
                last = point.scenePosition;
                moves = true;
                still.restart();
            }
        }
        Timer {
            id: still

            interval: view.pause
            onTriggered: pointer.moves = false
        }
        Binding {
            target: view.rows
            property: "steady"
            value: pointer.hovered && pointer.moves || list.moving || view.asking
        }

        ActivityIndicator {
            anchors.centerIn: parent
            visible: !view.activity.ready
            running: visible
        }

        Column {
            objectName: "nothing"
            anchors.centerIn: parent
            width: parent.width - 2 * Theme.space.xl
            visible: view.activity.ready && view.rows.count === 0
            spacing: Theme.space.sm

            Label {
                width: parent.width
                horizontalAlignment: Text.AlignHCenter
                elide: Text.ElideRight
                textStyle: Theme.type.headline
                color: Theme.color.secondaryLabel
                text: field.text === "" ? "No app is open" : (view.rows.everything ? "Nothing" : "No app") + " with \u201c"
                                                             + field.text + "\u201d is running"
            }
            PillButton {
                objectName: "lookInEverything"
                anchors.horizontalCenter: parent.horizontalCenter
                visible: view.rows.others > 0
                text: "Show " + view.rows.others + " in Everything"
                onClicked: view.rows.everything = true
            }
        }
    }

    Sheet {
        id: sheet

        objectName: "sheet"
        title: view.activity.chosen.name
        doneText: "Done"
        detent: view.low ? 1 : 0.72
        onAccepted: {
            view.activity.unchoose();
            list.forceActiveFocus();
        }
        onRejected: {
            view.activity.unchoose();
            list.forceActiveFocus();
        }

        Details {
            id: details

            anchors.fill: parent
            focus: true
            chosen: view.activity.chosen
            // It closes its windows, and can ask to save. Without one it is told
            // to end.
            onQuitClicked: {
                if (chosen.hasWindow)
                    view.activity.quit();
                else
                    quitAlert.open();
            }
            onForceQuitClicked: forceAlert.open()
        }
    }

    Alert {
        id: quitAlert

        objectName: "quitAlert"
        title: "Quit \u201c" + view.activity.chosen.name + "\u201d?"
        message: "It has no window that can be closed, so it cannot ask you to save. What is not saved may be lost."
        buttons: [{ text: "Cancel", role: "cancel" }, { text: "Quit", role: "destructive" }]
        onClicked: index => {
            if (index === 1)
                view.activity.quit();
            details.forceActiveFocus();
        }
    }
    Alert {
        id: forceAlert

        objectName: "forceAlert"
        title: "Force \u201c" + view.activity.chosen.name + "\u201d to quit?"
        message: "It ends at once. What is not saved in it is lost."
        buttons: [{ text: "Cancel", role: "cancel" }, { text: "Force Quit", role: "destructive" }]
        onClicked: index => {
            if (index === 1)
                view.activity.forceQuit();
            details.forceActiveFocus();
        }
    }
    Alert {
        id: failedAlert

        objectName: "failedAlert"
        buttons: [{ text: "OK", role: "default" }]
    }
}
