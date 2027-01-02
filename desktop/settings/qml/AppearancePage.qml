// Appearance: light or dark, the accent colour and the wallpaper.
//
// They are kept in GNOME's settings (AppearanceSettings), and the shell
// applies them, at once. None can leave the screen unreadable, so nothing is
// asked.
pragma ComponentBehavior: Bound
import QtQuick
import MFruit

DetailPage {
    id: page

    required property AppearanceSettings appearance
    // The PictureChooser, once it was opened.
    property var chooser: null
    // For tests.
    readonly property alias messageAlert: messageAlert

    function tell(message) {
        messageAlert.message = message;
        messageAlert.open();
    }

    function openChooser() {
        if (chooser === null) {
            const component = Qt.createComponent("MFruit.Settings", "PictureChooser");
            chooser = component.createObject(page, { nameFilters: appearance.nameFilters,
                                                     currentFolder: appearance.startFolder });
            if (chooser === null) {
                console.warn(component.errorString());
                tell("The pictures cannot be shown.");
                return;
            }
            chooser.accepted.connect(() => appearance.choosePicture(chooser.selectedFile));
            chooser.visibleChanged.connect(() => {
                // Unless a message about the picture has the keyboard.
                if (!chooser.visible && !messageAlert.opened)
                    chooseRow.forceActiveFocus();
            });
        }
        chooser.open();
    }

    Connections {
        target: page.appearance

        function onFailed(message: string) {
            page.tell(message);
        }
    }

    GroupedList {
        objectName: "item-mode"

        width: parent.width
        header: "Light and Dark"
        footer: page.appearance.available ? ""
                : "The desktop's settings are not installed, so Settings cannot change how it looks."

        ChoiceGrid {
            id: modes

            focus: true
            enabled: page.appearance.available
            tileWidth: 190
            leastColumns: 2
            spacing: Theme.space.xxl
            model: [{ mode: "light", text: "Light" }, { mode: "dark", text: "Dark" }]

            delegate: ChoiceTile {
                id: mode

                required property var modelData
                readonly property bool dark: modelData.mode === "dark"

                objectName: "mode-" + modelData.mode
                width: modes.cellWidth
                text: modelData.text
                checked: page.appearance.available && page.appearance.dark === dark
                onClicked: page.appearance.setDark(dark)

                contentItem: Column {
                    spacing: Theme.space.sm

                    DesktopPreview {
                        objectName: "preview"

                        width: parent.width
                        dark: mode.dark
                        picture: mode.dark ? page.appearance.darkWallpaper : page.appearance.lightWallpaper
                        chrome: true
                    }
                    Row {
                        anchors.horizontalCenter: parent.horizontalCenter
                        spacing: Theme.space.xs

                        Rectangle {
                            anchors.verticalCenter: parent.verticalCenter
                            width: 18
                            height: 18
                            radius: 9
                            color: mode.checked ? Theme.color.accent : "transparent"
                            border.width: mode.checked ? 0 : 1.5
                            border.color: Theme.color.tertiaryLabel

                            Glyph {
                                anchors.centerIn: parent
                                visible: mode.checked
                                name: "checkmark"
                                size: 12
                                weight: 3
                                color: Theme.color.accentLabel
                            }
                        }
                        Label {
                            anchors.verticalCenter: parent.verticalCenter
                            textStyle: Theme.type.body
                            text: mode.text
                        }
                    }
                }
            }
        }
    }

    GroupedList {
        objectName: "item-accent"

        width: parent.width
        header: "Accent Colour"

        ChoiceGrid {
            enabled: page.appearance.accent !== ""
            tileWidth: 38
            spacing: Theme.space.xl
            model: Theme.accents

            delegate: ChoiceTile {
                id: accent

                required property AccentColors modelData

                objectName: "accent-" + modelData.name
                text: modelData.name.charAt(0).toUpperCase() + modelData.name.slice(1)
                checked: modelData.name === page.appearance.accent
                focusRadius: (38 + 2 * Theme.space.xs) / 2
                onClicked: page.appearance.setAccent(modelData.name)

                contentItem: Item {
                    implicitWidth: 38
                    implicitHeight: 38

                    Rectangle {
                        anchors.fill: parent
                        radius: width / 2
                        color: "transparent"
                        border.width: 3
                        border.color: accent.modelData.accent
                        visible: accent.checked
                    }
                    Rectangle {
                        objectName: "circle"

                        anchors.centerIn: parent
                        width: 28
                        height: 28
                        radius: 14
                        color: accent.modelData.accent
                    }
                }
            }
        }
    }

    GroupedList {
        objectName: "item-wallpaper"

        width: parent.width
        header: "Wallpaper"
        footer: "Settings keeps its own copy of a picture, so it stays when the original is gone."

        ChoiceGrid {
            id: wallpapers
            objectName: "wallpaperGrid"

            enabled: page.appearance.available
            tileWidth: 184
            leastColumns: 2
            model: page.appearance.wallpapers

            delegate: ChoiceTile {
                id: tile

                required property var model

                objectName: "wallpaper-" + model.wallpaper
                width: wallpapers.cellWidth
                text: model.name
                checked: model.current
                onClicked: page.appearance.chooseWallpaper(model.wallpaper)

                contentItem: Column {
                    spacing: Theme.space.sm

                    Item {
                        width: parent.width
                        height: preview.height

                        DesktopPreview {
                            id: preview
                            objectName: "preview"

                            width: parent.width
                            dark: Theme.dark
                            picture: Theme.dark ? tile.model.dark : tile.model.light
                        }
                        Rectangle {
                            anchors.fill: parent
                            anchors.margins: -4
                            radius: 4
                            color: "transparent"
                            border.width: 3
                            border.color: Theme.color.accent
                            visible: tile.checked
                        }
                    }
                    Label {
                        width: parent.width
                        horizontalAlignment: Text.AlignHCenter
                        textStyle: Theme.type.footnote
                        emphasized: tile.checked
                        color: tile.checked ? Theme.color.label : Theme.color.secondaryLabel
                        elide: Text.ElideRight
                        text: tile.text
                    }
                }
            }
        }
        ListRow {
            id: chooseRow
            objectName: "choosePicture"

            text: "Choose a Picture…"
            value: page.appearance.busy ? "Copying…" : ""
            accessory: ListRow.Chevron
            enabled: page.appearance.available && !page.appearance.busy
            onClicked: page.openChooser()
            Keys.onReturnPressed: page.openChooser()
            Keys.onEnterPressed: page.openChooser()
        }
    }

    overlay: [
        Alert {
            id: messageAlert
            objectName: "messageAlert"

            title: "Appearance"
            buttons: [{ text: "OK", role: "default" }]
            onClicked: page.giveBackKeyboard()
            Keys.onEscapePressed: choose(0)
        }
    ]
}
