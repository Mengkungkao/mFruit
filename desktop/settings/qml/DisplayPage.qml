// Display: each screen's resolution, refresh rate, scale and rotation.
//
// The compositor sets them (DisplaySettings). A change that may leave the
// screen unreadable is asked about, and goes back by itself: whoever cannot
// see the question only has to wait.
pragma ComponentBehavior: Bound
import QtQuick
import MFruit

DetailPage {
    id: page

    required property DisplaySettings display
    // The row a sheet was opened from: the keyboard goes back to it.
    property Item lastRow: null
    // For tests.
    readonly property alias keepAlert: keepAlert

    function giveBackFocus() {
        if (lastRow !== null)
            lastRow.forceActiveFocus();
        else
            page.forceActiveFocus();
    }

    // One of a screen's settings: it opens its choices when there are any.
    component SettingRow: ListRow {
        id: row

        required property string screen
        required property string setting
        // How many choices there are.
        required property int choices

        function open() {
            page.lastRow = row;
            choiceSheet.screen = screen;
            choiceSheet.setting = setting;
            choiceSheet.show(text, page.display.choices(screen, setting));
        }

        accessory: enabled ? ListRow.Chevron : ListRow.None
        enabled: choices > 1
        // With one choice it only tells: it is not greyed out.
        opacity: 1
        onClicked: open()
        Keys.onReturnPressed: open()
        Keys.onEnterPressed: open()
    }

    // Away from the page, nobody sees the question.
    onLeavingChanged: display.goBack()

    Connections {
        target: page.display

        function onAskingChanged() {
            if (page.display.asking) {
                keepAlert.open();
            } else if (keepAlert.opened) {
                keepAlert.close();
                page.giveBackFocus();
            }
        }

        function onFailed(message: string) {
            messageAlert.message = message;
            messageAlert.open();
        }
    }

    // The screens may come after the page: to the setting it was opened at.
    Connections {
        target: page.display.screens

        function onCountChanged() {
            if (page.itemId !== "" && page.highlightedItem === "")
                Qt.callLater(() => page.highlight(page.itemId));
        }
    }

    Repeater {
        model: page.display.screens

        GroupedList {
            id: group

            required property var model
            required property int index
            // The keyboard starts at the first setting with a choice, on the
            // first screen.
            readonly property int first: index === 0 ? model.choices.findIndex(count => count > 1) : -1

            objectName: "screen-" + model.name
            width: parent?.width ?? 0
            header: model.title

            SettingRow {
                objectName: "item-resolution"

                screen: group.model.name
                setting: "resolution"
                choices: group.model.choices[0]
                text: "Resolution"
                value: group.model.resolution
                focus: group.first === 0
            }
            SettingRow {
                objectName: "item-refresh"

                screen: group.model.name
                setting: "refresh"
                choices: group.model.choices[1]
                text: "Refresh Rate"
                value: group.model.refresh
                focus: group.first === 1
            }
            SettingRow {
                objectName: "item-scale"

                screen: group.model.name
                setting: "scale"
                choices: group.model.choices[2]
                text: "Scale"
                value: group.model.scale
                focus: group.first === 2
            }
            SettingRow {
                objectName: "item-rotation"

                screen: group.model.name
                setting: "rotation"
                choices: group.model.choices[3]
                text: "Rotation"
                value: group.model.rotation
                focus: group.first === 3
            }
        }
    }

    GroupedList {
        objectName: "noScreens"

        width: parent.width
        visible: page.display.screens.count === 0
        footer: page.display.available ? "" : "The desktop does not let Settings change the screens."

        ListRow {
            objectName: "noScreen"

            text: "No Screens"
            enabled: false
        }
    }

    overlay: [
        ChoiceSheet {
            id: choiceSheet
            objectName: "choiceSheet"

            property string screen: ""
            property string setting: ""

            onChosen: value => {
                page.giveBackFocus();
                page.display.choose(screen, setting, value);
            }
            onRejected: page.giveBackFocus()
        },

        Alert {
            id: keepAlert
            objectName: "keepAlert"

            readonly property var titles: ({ resolution: "Keep This Resolution?", refresh: "Keep This Refresh Rate?",
                                             rotation: "Keep This Rotation?" })
            readonly property int seconds: page.display.secondsLeft
            // Enter means Keep only once a second has gone by: the Enter
            // that chose the setting may still be held down.
            readonly property bool armed: seconds < page.display.secondsToAnswer

            title: titles[page.display.askingAbout] ?? ""
            message: "The screen goes back to how it was in " + seconds + (seconds === 1 ? " second." : " seconds.")
            buttons: [{ text: "Go Back", role: "cancel" }, { text: "Keep", role: armed ? "default" : "" }]
            onClicked: index => {
                if (index === 1)
                    page.display.keep();
                else
                    page.display.goBack();
                page.giveBackFocus();
            }
        },

        Alert {
            id: messageAlert
            objectName: "messageAlert"

            title: "Display"
            buttons: [{ text: "OK", role: "default" }]
            onClicked: page.giveBackFocus()
            Keys.onEscapePressed: choose(0)
        }
    ]
}
