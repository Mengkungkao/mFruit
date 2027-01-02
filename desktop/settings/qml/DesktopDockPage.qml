// Desktop & Dock: how large the dock is and where it is while windows are
// open, the icons on the home screen, and two habits of the windows.
//
// They are the person's own (DeskChoices), and the shell follows at once: the
// dock comes in front of this window while its sliders move. Which apps are
// in the dock, and where the apps are on the home screen, is changed there,
// by dragging; here they can be put back (DeskShell).
pragma ComponentBehavior: Bound
import QtQuick
import MFruit

DetailPage {
    id: page

    readonly property alias choices: deskChoices
    readonly property alias shell: deskShell
    // For tests.
    readonly property alias choiceSheet: choiceSheet
    readonly property alias dockAlert: dockAlert
    readonly property alias homeAlert: homeAlert
    readonly property alias messageAlert: messageAlert

    readonly property var placeNames: ({
        behind: "Behind Windows",
        visible: "Always Visible",
        hidden: "Hidden"
    })
    readonly property var sizeNames: ({
        small: "Small",
        medium: "Medium",
        large: "Large"
    })
    readonly property var clickNames: ({
        "full-screen": "Full Screen",
        minimise: "Minimise",
        nothing: "Nothing"
    })

    // Opened from its row, where the keyboard comes back to. setting is the
    // one of choices that it is for.
    function openChoice(row, setting, names, details) {
        lastSetting = row;
        choiceSheet.setting = setting;
        choiceSheet.show(row.text, Object.keys(names).map(value => ({
            value: value,
            text: names[value],
            detail: details[value] ?? "",
            current: value === choices[setting]
        })));
    }

    DeskChoices {
        id: deskChoices
    }

    DeskShell {
        id: deskShell

        onFailed: message => {
            messageAlert.message = message;
            messageAlert.open();
        }
    }

    GroupedList {
        width: parent.width
        header: "Dock"
        footer: page.choices.available
                ? "Drag an app into the dock to keep it there, and out of it to take it away."
                : "The desktop\u2019s settings are not installed, so this page cannot change anything."

        StepRow {
            objectName: "item-dock-size"

            width: parent.width
            // The keyboard starts here.
            focus: true
            enabled: page.choices.available
            text: "Size"
            startText: "Small"
            endText: "Large"
            steps: [0.7, 0.8, 0.9, 1, 1.15, 1.3, 1.5]
            value: page.choices.dockSize
            live: true
            onChosen: value => page.choices.dockSize = value
            onBack: page.back()
        }
        StepRow {
            objectName: "item-dock-grow"

            width: parent.width
            enabled: page.choices.available
            text: "Grow Under the Pointer"
            startText: "Off"
            endText: "Large"
            steps: [1, 1.25, 1.5, 1.75, 2]
            value: page.choices.magnification
            live: true
            onChosen: value => page.choices.magnification = value
            onBack: page.back()
        }
        ListRow {
            id: placeRow
            objectName: "item-dock-place"

            enabled: page.choices.available
            text: "With Windows Open"
            value: page.placeNames[page.choices.withWindows]
            accessory: ListRow.Chevron
            onClicked: page.openChoice(placeRow, "withWindows", page.placeNames, {
                behind: "It comes up at the bottom edge of the screen.",
                visible: "Windows stop above it.",
                hidden: "Away until you go to the bottom edge, with no window open too."
            })
            Keys.onReturnPressed: click()
        }
        ListRow {
            objectName: "item-dock-running"

            enabled: page.choices.available
            text: "Show Running Apps"
            subtitle: "Also the ones you do not keep in the dock."
            accessory: ListRow.Toggle
            onToggled: page.choices.runningApps = checked

            // The setting's word, after a tap as well.
            Binding on checked {
                value: page.choices.runningApps
            }
        }
        ActionRow {
            id: dockRow
            objectName: "item-dock-reset"

            text: "Put the Dock Back"
            actionText: "Reset\u2026"
            canAct: page.choices.available
            onActed: {
                page.lastSetting = dockRow;
                dockAlert.open();
            }
        }
    }

    GroupedList {
        width: parent.width
        header: "Home Screen"
        footer: "With larger icons fewer fit, and some apps move to the next page."

        ListRow {
            id: sizeRow
            objectName: "item-home-icons"

            enabled: page.choices.available
            text: "Icon Size"
            value: page.sizeNames[page.choices.homeIconSize]
            accessory: ListRow.Chevron
            onClicked: page.openChoice(sizeRow, "homeIconSize", page.sizeNames, {})
            Keys.onReturnPressed: click()
        }
        ActionRow {
            id: homeRow
            objectName: "item-home-reset"

            text: "Put the Apps Back"
            actionText: "Reset\u2026"
            canAct: page.choices.available
            onActed: {
                page.lastSetting = homeRow;
                homeAlert.open();
            }
        }
    }

    GroupedList {
        width: parent.width
        header: "Windows"

        ListRow {
            id: clickRow
            objectName: "item-title-click"

            visible: page.choices.canDoubleClick
            text: "Double-Click the Title Bar"
            value: page.clickNames[page.choices.doubleClick]
            accessory: ListRow.Chevron
            onClicked: page.openChoice(clickRow, "doubleClick", page.clickNames, {})
            Keys.onReturnPressed: click()
        }
        ListRow {
            objectName: "item-edge-split"

            enabled: page.choices.available
            text: "Drag to an Edge to Split"
            subtitle: "Half the screen at the side, all of it at the top."
            accessory: ListRow.Toggle
            onToggled: page.choices.edgeSplit = checked

            Binding on checked {
                value: page.choices.edgeSplit
            }
        }
    }

    overlay: [
        ChoiceSheet {
            id: choiceSheet

            property string setting: ""

            onChosen: value => {
                page.giveBackKeyboard();
                page.choices[setting] = value;
            }
            onRejected: page.giveBackKeyboard()
        },

        Alert {
            id: dockAlert
            objectName: "dockAlert"

            title: "Put the Dock Back?"
            message: "It gets its first apps, size and place again. No app is removed from the computer."
            buttons: [{ text: "Cancel", role: "cancel" }, { text: "Reset", role: "destructive" }]
            onClicked: index => {
                page.giveBackKeyboard();
                if (index === 1) {
                    page.choices.restoreDock();
                    page.shell.resetDock();
                }
            }
        },

        Alert {
            id: homeAlert
            objectName: "homeAlert"

            title: "Put the Apps Back?"
            message: "Your pages and folders on the home screen are arranged as they were at first. "
                     + "No app is removed from the computer."
            buttons: [{ text: "Cancel", role: "cancel" }, { text: "Reset", role: "destructive" }]
            onClicked: index => {
                page.giveBackKeyboard();
                if (index === 1) {
                    page.choices.restoreHome();
                    page.shell.resetHome();
                }
            }
        },

        Alert {
            id: messageAlert

            title: "Could not put it back"
            buttons: [{ text: "OK", role: "default" }]
            onClicked: page.giveBackKeyboard()
        }
    ]
}
