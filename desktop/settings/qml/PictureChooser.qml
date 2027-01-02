// Chooses a picture: a sheet over the whole window with the pictures
// themselves, in the places where a person keeps them. A tap on one shows it
// large in the place of the others, and Choose, at the top right, takes it.
// The sheet keeps its size and Choose its place, whatever the picture. It fits
// every window Settings has, down to the smallest screen; the desktop's file
// chooser grew with the picture, and its button was off the edge.
//
//     const component = Qt.createComponent("MFruit.Settings", "PictureChooser");
//     const chooser = component.createObject(page, { nameFilters: [...], currentFolder: url });
//     chooser.accepted.connect(() => take(chooser.selectedFile));
//     chooser.open();
//
// The arrow keys go from one to the next, Enter shows one and then takes it,
// Backspace goes back to the others, or to the folder above, and Escape leaves.
pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Templates as T
import MFruit

Sheet {
    id: chooser

    // As QtQuick.Dialogs has them: ["Pictures (*.jpg *.png)"].
    property alias nameFilters: folder.nameFilters
    // Where it opens the first time; after that, where it was left.
    property url currentFolder
    property url selectedFile
    // For tests.
    readonly property alias folder: folder
    property bool started: false
    // The picture that is shown large, of the folder's entries, or null.
    property var shown: null

    function show(entry) {
        if (entry.folder) {
            folder.folder = entry.url;
            return;
        }
        shown = entry;
        large.forceActiveFocus();
    }

    function goBack() {
        if (shown === null) {
            folder.folder = folder.up;
            return;
        }
        shown = null;
        grid.forceActiveFocus();
    }

    title: "Choose a Picture"
    cancelText: "Cancel"
    doneText: "Choose"
    doneEnabled: shown !== null && large.status !== Image.Error
    // Before whoever opened it hears of it.
    onAccepted: selectedFile = shown.url
    // Nearly all of it: a little of the page shows that it is still there.
    detent: 1 - Theme.space.md / Math.max(Theme.space.md, height)
    // Over the list beside the page too, as the page's own sheets are.
    z: 4
    Component.onCompleted: {
        // qmllint disable missing-property
        if (parent?.overlayHost !== undefined)
            parent = parent.overlayHost;
        // qmllint enable missing-property
    }
    onOpenedChanged: {
        if (!opened)
            return;
        shown = null;
        if (started)
            folder.refresh();
        else
            folder.start(currentFolder);
        started = true;
        // The keyboard came here with a key: show where it is.
        // qmllint disable missing-property
        grid.byKeyboard = Window.activeFocusItem?.visualFocus === true;
        // qmllint enable missing-property
        grid.forceActiveFocus();
    }

    PictureFolder {
        id: folder
    }

    // The places, one beside the other, and the one it is in.
    ListView {
        id: places
        objectName: "places"

        width: parent.width
        height: Theme.space.touchTarget
        visible: chooser.shown === null
        leftMargin: Theme.space.md
        rightMargin: Theme.space.md
        orientation: ListView.Horizontal
        boundsBehavior: Flickable.StopAtBounds
        spacing: Theme.space.xs
        model: folder.places
        currentIndex: folder.place

        delegate: T.AbstractButton {
            id: place

            required property var modelData
            required property int index
            readonly property bool current: index === folder.place

            objectName: "place-" + modelData.name
            width: Math.min(180, name.implicitWidth + 2 * Theme.space.md)
            height: Theme.space.touchTarget
            focusPolicy: Qt.TabFocus
            text: modelData.name
            opacity: down ? 0.7 : 1
            onClicked: folder.folder = modelData.url
            Keys.onReturnPressed: click()
            Keys.onEnterPressed: click()
            Accessible.role: Accessible.RadioButton
            Accessible.name: text
            Accessible.checkable: true
            Accessible.checked: current

            background: Item {
                Rectangle {
                    anchors.fill: parent
                    anchors.topMargin: Theme.space.xxs
                    anchors.bottomMargin: Theme.space.xxs
                    radius: height / 2
                    color: place.current ? Theme.color.accent : Theme.color.fill
                    border.width: place.visualFocus ? 2 : 0
                    border.color: place.current ? Theme.color.label : Theme.color.focusRing
                }
            }
            contentItem: Label {
                id: name

                leftPadding: Theme.space.md
                rightPadding: Theme.space.md
                horizontalAlignment: Text.AlignHCenter
                verticalAlignment: Text.AlignVCenter
                textStyle: Theme.type.subheadline
                emphasized: place.current
                color: place.current ? Theme.color.accentLabel : Theme.color.label
                elide: Text.ElideRight
                text: place.text
            }
        }
    }

    // In a folder of a place, and over a large picture: its name, and the way
    // back.
    Item {
        id: bar

        y: places.visible ? places.height : 0
        width: parent.width
        height: Theme.space.touchTarget
        visible: chooser.shown !== null || folder.upName !== ""

        T.AbstractButton {
            id: back
            objectName: "folderAbove"

            x: Theme.space.xs
            width: Math.min(parent.width * 0.4, arrow.width + backName.implicitWidth + Theme.space.md)
            height: parent.height
            focusPolicy: Qt.TabFocus
            text: chooser.shown !== null ? folder.name : folder.upName
            opacity: down ? 0.5 : 1
            onClicked: chooser.goBack()
            Keys.onReturnPressed: click()
            Keys.onEnterPressed: click()
            Accessible.role: Accessible.Button
            Accessible.name: "Back to " + text

            background: Rectangle {
                radius: Theme.radius.control
                color: "transparent"
                border.width: back.visualFocus ? 2 : 0
                border.color: Theme.color.focusRing
            }
            contentItem: Item {
                Glyph {
                    id: arrow

                    anchors.verticalCenter: parent.verticalCenter
                    name: "chevronLeft"
                    size: 24
                    color: Theme.color.accent
                }
                Label {
                    id: backName

                    anchors.verticalCenter: parent.verticalCenter
                    x: arrow.width
                    width: parent.width - x
                    color: Theme.color.accent
                    elide: Text.ElideRight
                    text: back.text
                }
            }
        }
        Label {
            objectName: "folderName"

            anchors.centerIn: parent
            width: parent.width - 2 * (back.x + back.width + Theme.space.xs)
            horizontalAlignment: Text.AlignHCenter
            textStyle: Theme.type.headline
            elide: Text.ElideMiddle
            text: chooser.shown !== null ? chooser.shown.name : folder.name
            Accessible.role: Accessible.Heading
        }
    }

    GridView {
        id: grid
        objectName: "pictures"

        readonly property int columns: Math.max(2, Math.floor(width / 140))
        // Between two pictures.
        readonly property int gap: Theme.space.sm
        readonly property int tileHeight: Math.round((cellWidth - gap) * 0.75)
        // The ring is for the keyboard: a tap needs none.
        property bool byKeyboard: false

        // The keyboard at the first picture, and the folder's top in sight.
        function rest() {
            currentIndex = folder.entries.length === 0 ? -1
                           : folder.firstPicture < folder.entries.length ? folder.firstPicture : 0;
            positionViewAtBeginning();
        }

        x: Theme.space.md - gap / 2
        // Where it is also while a large picture is in front: it is still at
        // the same pictures after that.
        y: places.height + (folder.upName !== "" ? bar.height : 0) + Theme.space.xs
        width: parent.width - 2 * x
        height: parent.height - y
        visible: chooser.shown === null
        clip: true
        boundsBehavior: Flickable.StopAtBounds
        bottomMargin: Theme.space.md
        cellWidth: Math.floor(width / columns)
        cellHeight: tileHeight + Theme.type.footnote.lineHeight + Theme.space.md
        keyNavigationEnabled: true
        activeFocusOnTab: true
        highlightMoveDuration: Theme.reduceMotion ? 0 : 150
        model: folder.entries
        // Not with the folder: the grid starts again with its new pictures.
        onModelChanged: rest()

        Keys.onReturnPressed: showCurrent()
        Keys.onEnterPressed: showCurrent()
        Keys.onSpacePressed: showCurrent()
        Keys.onPressed: event => {
            byKeyboard = true;
            if (event.key === Qt.Key_Backspace && folder.upName !== "") {
                event.accepted = true;
                chooser.goBack();
            }
        }

        function showCurrent() {
            if (currentIndex >= 0)
                chooser.show(folder.entries[currentIndex]);
        }

        delegate: Item {
            id: cell

            required property var modelData
            required property int index

            objectName: "entry-" + modelData.name
            width: grid.cellWidth
            height: grid.cellHeight
            opacity: tap.pressed ? 0.6 : 1
            Accessible.role: Accessible.Button
            Accessible.name: modelData.name
            Accessible.description: modelData.folder ? "Folder" : "Picture"
            Accessible.onPressAction: chooser.show(cell.modelData)

            Rectangle {
                id: tile

                x: grid.gap / 2
                y: Theme.space.xxs
                width: parent.width - 2 * x
                height: grid.tileHeight
                radius: Theme.radius.control
                color: Theme.color.fill

                Glyph {
                    anchors.centerIn: parent
                    visible: cell.modelData.folder || picture.status === Image.Error
                    name: cell.modelData.folder ? "folder" : "appearance"
                    size: 40
                    color: cell.modelData.folder ? Theme.color.accent : Theme.color.tertiaryLabel
                }
                // Read on a thread of its own, no larger than it shows.
                Image {
                    id: picture

                    anchors.fill: parent
                    visible: status === Image.Ready
                    asynchronous: true
                    autoTransform: true
                    fillMode: Image.PreserveAspectCrop
                    sourceSize: Qt.size(160 * Screen.devicePixelRatio, 160 * Screen.devicePixelRatio)
                    source: cell.modelData.folder ? "" : cell.modelData.url
                }
                // Rounds its corners, with the sheet's own colour around it:
                // that costs nothing while it scrolls, as cutting them would.
                Rectangle {
                    anchors.fill: parent
                    anchors.margins: -border.width
                    visible: picture.visible
                    radius: tile.radius + border.width
                    color: "transparent"
                    border.width: grid.gap / 2
                    border.color: Theme.material.thick.fallback
                }
                Rectangle {
                    anchors.fill: parent
                    anchors.margins: -3
                    radius: tile.radius + 3
                    color: "transparent"
                    border.width: 2
                    border.color: Theme.color.focusRing
                    visible: grid.activeFocus && cell.GridView.isCurrentItem && grid.byKeyboard
                }
            }
            Label {
                anchors.top: tile.bottom
                anchors.topMargin: Theme.space.xxs
                x: tile.x
                width: tile.width
                horizontalAlignment: Text.AlignHCenter
                textStyle: Theme.type.footnote
                color: Theme.color.secondaryLabel
                elide: Text.ElideMiddle
                text: cell.modelData.name
            }
            TapHandler {
                id: tap

                onTapped: {
                    grid.currentIndex = cell.index;
                    chooser.show(cell.modelData);
                }
            }
        }
    }

    // The one that was tapped, all of it, as large as there is room for.
    Image {
        id: large
        objectName: "largePicture"

        x: Theme.space.md
        y: bar.y + bar.height + Theme.space.xs
        width: parent.width - 2 * x
        height: Math.max(0, parent.height - y - Theme.space.md)
        visible: chooser.shown !== null
        asynchronous: true
        autoTransform: true
        fillMode: Image.PreserveAspectFit
        sourceSize: Qt.size(Math.round(width * Screen.devicePixelRatio), Math.round(height * Screen.devicePixelRatio))
        source: chooser.shown !== null ? chooser.shown.url : ""
        Accessible.role: Accessible.Graphic
        Accessible.name: chooser.shown !== null ? chooser.shown.name : ""
        Keys.onReturnPressed: chooser.accept()
        Keys.onEnterPressed: chooser.accept()
        Keys.onSpacePressed: chooser.accept()
        Keys.onPressed: event => {
            if (event.key === Qt.Key_Backspace) {
                event.accepted = true;
                chooser.goBack();
            }
        }

        Label {
            objectName: "notAPicture"

            anchors.centerIn: parent
            width: parent.width
            visible: large.visible && large.status === Image.Error
            horizontalAlignment: Text.AlignHCenter
            textStyle: Theme.type.subheadline
            color: Theme.color.secondaryLabel
            wrapMode: Text.Wrap
            text: "This picture cannot be shown."
        }
    }

    Column {
        anchors.centerIn: grid
        width: grid.width - 2 * Theme.space.lg
        visible: folder.entries.length === 0
        spacing: Theme.space.xxs

        Label {
            objectName: "noPictures"

            width: parent.width
            horizontalAlignment: Text.AlignHCenter
            textStyle: Theme.type.headline
            text: "No Pictures Here"
        }
        Label {
            width: parent.width
            horizontalAlignment: Text.AlignHCenter
            textStyle: Theme.type.subheadline
            color: Theme.color.secondaryLabel
            wrapMode: Text.Wrap
            text: "Choose another place above, or plug in a USB stick."
        }
    }
}
