// Keyboard & Mouse: how fast the pointer and the wheel go, which button is
// the main one, the keyboard's layout, how a held key repeats, and what Caps
// Lock, Control and Command do.
//
// They are the person's own, in GNOME's settings (InputChoices), and the
// shell has the compositor follow them at once. The layout is also the login
// screen's, where a password is typed: that one is the computer's, so
// mfruitos-system changes it (SystemSettings), as an administrator may.
pragma ComponentBehavior: Bound
import QtQuick
import MFruit
import "typing.js" as Typing

DetailPage {
    id: page

    readonly property alias choices: inputChoices
    readonly property alias layouts: keyboardLayouts
    readonly property alias devices: keyboards
    readonly property alias system: systemSettings
    // For tests.
    readonly property alias layoutSheet: layoutSheet
    readonly property alias choiceSheet: choiceSheet
    readonly property alias messageAlert: messageAlert

    // The login screen's, or "" when it is not known.
    readonly property string loginLayout: system.values.keyboardLayout ?? ""
    // Until one is chosen the desktop has the computer's.
    readonly property string layout: choices.layout !== "" ? choices.layout : loginLayout !== "" ? loginLayout : "us"
    // Without the letters a to z there is English beside it on the desktop,
    // and the login screen keeps one that a password can be typed with.
    readonly property bool latin: layouts.typesLatin(layout)
    readonly property bool loginDiffers: loginLayout !== "" && loginLayout !== layout
                                         && !system.busy.includes("keyboardLayout")

    readonly property var capsLockNames: ({
        caps: "Caps Lock",
        control: "Control",
        escape: "Escape",
        none: "No Action"
    })

    // Each is opened from its row, where the keyboard comes back to.
    function openLayouts(row) {
        if (system.busy.includes("keyboardLayout"))
            return;
        lastSetting = row;
        layoutSearch.clear();
        layoutSheet.used = true;
        layoutView.currentIndex = layoutView.model.findIndex(layout => layout.id === page.layout);
        layoutView.positionViewAtIndex(Math.max(0, layoutView.currentIndex), ListView.Center);
        layoutSheet.open();
        // Not the search field, which would bring up the on-screen keyboard.
        layoutView.forceActiveFocus();
    }

    function openChoice(row, setting, title, names, current) {
        lastSetting = row;
        choiceSheet.setting = setting;
        choiceSheet.show(title, Object.keys(names).map(value => ({
            value: value,
            text: names[value],
            detail: "",
            current: value === current
        })));
    }

    SystemSettings {
        id: systemSettings
    }

    InputChoices {
        id: inputChoices
    }

    KeyboardLayouts {
        id: keyboardLayouts
    }

    Keyboards {
        id: keyboards
    }

    Connections {
        target: page.system

        function onFailed(name: string, message: string) {
            messageAlert.message = message;
            messageAlert.open();
        }
    }

    GroupedList {
        width: parent.width
        header: "Mouse"
        footer: page.choices.available ? ""
                : "The desktop\u2019s settings are not installed, so this page cannot change anything."

        StepRow {
            objectName: "item-pointer-speed"

            width: parent.width
            // The keyboard starts here.
            focus: true
            enabled: page.choices.available
            text: "Pointer Speed"
            startText: "Slow"
            endText: "Fast"
            steps: [-1, -0.8, -0.6, -0.4, -0.2, 0, 0.2, 0.4, 0.6, 0.8, 1]
            value: page.choices.pointerSpeed
            onChosen: value => page.choices.pointerSpeed = value
            onBack: page.back()
        }
        StepRow {
            objectName: "item-scroll-speed"

            width: parent.width
            visible: page.choices.canScrollSpeed
            enabled: page.choices.available
            text: "Scroll Speed"
            startText: "Slow"
            endText: "Fast"
            steps: [0.25, 0.5, 0.75, 1, 1.5, 2, 3]
            value: page.choices.scrollSpeed
            onChosen: value => page.choices.scrollSpeed = value
            onBack: page.back()
        }
        ListRow {
            objectName: "item-natural-scroll"

            enabled: page.choices.available
            text: "Natural Scrolling"
            subtitle: "What is on the screen moves the way your finger does."
            accessory: ListRow.Toggle
            onToggled: page.choices.naturalScroll = checked

            // The setting's word, after a tap as well.
            Binding on checked {
                value: page.choices.naturalScroll
            }
        }
        ListRow {
            id: buttonRow
            objectName: "item-main-button"

            readonly property var names: ({ left: "Left", right: "Right" })

            enabled: page.choices.available
            text: "Main Button"
            value: page.choices.leftHanded ? names.right : names.left
            accessory: ListRow.Chevron
            onClicked: page.openChoice(buttonRow, "button", text, names, page.choices.leftHanded ? "right" : "left")
            Keys.onReturnPressed: click()
        }
        StepRow {
            objectName: "item-double-click"

            width: parent.width
            enabled: page.choices.available
            text: "Double-Click Speed"
            startText: "Slow"
            endText: "Fast"
            steps: [900, 750, 600, 500, 400, 320, 240, 160]
            value: page.choices.doubleClick
            onChosen: value => page.choices.doubleClick = value
            onBack: page.back()
        }
        // It measures by itself: what apps make of two clicks is theirs.
        ListRow {
            id: tryRow
            objectName: "item-try-double-click"

            property double pressedAt: 0

            text: "Double-Click Here to Try It"
            onPressed: {
                const now = Date.now();
                const gap = now - pressedAt;
                const twice = gap <= page.choices.doubleClick;
                // Later than this it is a click of its own.
                value = twice ? "Double-click" : gap <= 1500 ? "Too slow" : "";
                // A third click is the first of the next two.
                pressedAt = twice ? 0 : now;
                clearTry.restart();
            }

            Timer {
                id: clearTry

                interval: 2000
                onTriggered: tryRow.value = ""
            }
        }
    }

    GroupedList {
        objectName: "trackpadGroup"

        width: parent.width
        visible: page.devices.touchpad
        header: "Trackpad"

        ListRow {
            objectName: page.devices.touchpad ? "item-tap-to-click" : ""

            enabled: page.choices.available
            text: "Tap to Click"
            accessory: ListRow.Toggle
            onToggled: page.choices.tapToClick = checked

            Binding on checked {
                value: page.choices.tapToClick
            }
        }
        ListRow {
            objectName: "trackpadNaturalScroll"

            enabled: page.choices.available
            text: "Natural Scrolling"
            accessory: ListRow.Toggle
            onToggled: page.choices.touchpadNaturalScroll = checked

            Binding on checked {
                value: page.choices.touchpadNaturalScroll
            }
        }
    }

    GroupedList {
        objectName: "layoutGroup"

        width: parent.width
        header: "Keyboard"
        footer: [page.latin ? "" : "Hold Super and press Space to switch between this layout and English (US).",
                 page.loginDiffers ? "The login screen uses " + page.layouts.name(page.loginLayout) + "." : ""]
                .filter(part => part !== "").join(" ")

        ListRow {
            id: layoutRow
            objectName: "item-layout"

            enabled: page.choices.available
            text: "Layout"
            value: page.layouts.name(page.layout)
            accessory: ListRow.Chevron
            onClicked: page.openLayouts(layoutRow)
            Keys.onReturnPressed: click()
        }
        // When that was refused, or the two were never the same.
        ActionRow {
            objectName: "loginLayout"

            visible: page.loginDiffers && page.latin
            text: "Use It to Log In Too"
            actionText: "Use"
            onActed: page.system.set("keyboardLayout", page.layout)
        }
    }

    GroupedList {
        width: parent.width

        StepRow {
            objectName: "item-key-repeat"

            width: parent.width
            enabled: page.choices.available
            text: "Key Repeat"
            startText: "Slow"
            endText: "Fast"
            steps: [120, 90, 60, 45, 30, 22, 15]
            value: page.choices.repeatInterval
            onChosen: value => page.choices.repeatInterval = value
            onBack: page.back()
        }
        StepRow {
            objectName: "item-repeat-delay"

            width: parent.width
            enabled: page.choices.available
            text: "Delay Until Repeat"
            startText: "Long"
            endText: "Short"
            steps: [1000, 800, 650, 500, 350, 250, 180]
            value: page.choices.repeatDelay
            onChosen: value => page.choices.repeatDelay = value
            onBack: page.back()
        }
        ListRow {
            id: capsRow
            objectName: "item-caps-lock"

            enabled: page.choices.available
            text: "Caps Lock Key"
            value: page.capsLockNames[page.choices.capsLock]
            accessory: ListRow.Chevron
            onClicked: page.openChoice(capsRow, "capsLock", text, page.capsLockNames, page.choices.capsLock)
            Keys.onReturnPressed: click()
        }
        ListRow {
            objectName: "item-swap-control"

            enabled: page.choices.available
            text: "Swap Control and Command"
            subtitle: "For Mac keyboards. Command is the key with the Windows or Raspberry logo on others."
            accessory: ListRow.Toggle
            onToggled: page.choices.swapControl = checked

            Binding on checked {
                value: page.choices.swapControl
            }
        }
        Item {
            objectName: "item-try-keyboard"

            readonly property bool first: false
            readonly property bool last: true

            width: parent.width
            implicitHeight: tryField.height + 2 * Theme.space.sm

            EntryField {
                id: tryField
                objectName: "tryField"

                x: Theme.space.md
                y: Theme.space.sm
                width: parent.width - 2 * x
                placeholderText: "Type here to try it"
            }
        }
    }

    GroupedList {
        width: parent.width
        footer: "The layout stays as it is."

        ActionRow {
            objectName: "restoreDefaults"

            text: "Restore Defaults"
            actionText: "Restore"
            canAct: page.choices.customised
            onActed: page.choices.restoreDefaults()
        }
    }

    overlay: [
        // The layouts, by name, with a search field.
        Sheet {
            id: layoutSheet

            // Opened once: its rows are not made with the page, which would
            // take longer to show.
            property bool used: false

            function choose(id) {
                close();
                page.giveBackKeyboard();
                if (id === page.layout)
                    return;
                page.choices.layout = id;
                if (page.system.available && page.layouts.typesLatin(id) && id !== page.loginLayout)
                    page.system.set("keyboardLayout", id);
            }

            title: "Keyboard Layout"
            cancelText: "Cancel"
            detent: 0.9
            onRejected: page.giveBackKeyboard()

            SearchField {
                id: layoutSearch
                objectName: "layoutSearch"

                x: Theme.space.margin
                y: Theme.space.sm
                width: parent.width - 2 * Theme.space.margin
                placeholderText: "Language or Layout"
                Keys.onDownPressed: {
                    layoutView.currentIndex = 0;
                    layoutView.forceActiveFocus();
                }
                onAccepted: {
                    if (layoutView.count > 0)
                        layoutSheet.choose(layoutView.model[0].id);
                }
            }

            ListView {
                id: layoutView
                objectName: "layoutList"

                anchors.top: layoutSearch.bottom
                anchors.topMargin: Theme.space.sm
                anchors.bottom: parent.bottom
                width: parent.width
                clip: true
                boundsBehavior: Flickable.StopAtBounds
                model: layoutSheet.used ? page.layouts.matching(layoutSearch.text) : []
                keyNavigationEnabled: true
                Keys.onPressed: event => event.accepted = Typing.search(event, layoutSearch)
                Keys.onUpPressed: event => {
                    if (currentIndex <= 0)
                        layoutSearch.forceActiveFocus();
                    else
                        event.accepted = false;
                }

                delegate: ListRow {
                    id: layoutItem

                    required property var modelData

                    objectName: "layout-" + modelData.id
                    width: ListView.view.width
                    text: modelData.name
                    accessory: ListRow.Checkmark
                    checked: modelData.id === page.layout
                    focus: ListView.isCurrentItem
                    onClicked: layoutSheet.choose(layoutItem.modelData.id)
                    Keys.onReturnPressed: layoutSheet.choose(layoutItem.modelData.id)
                    Keys.onEnterPressed: layoutSheet.choose(layoutItem.modelData.id)
                }
            }
        },

        // The main button, or what Caps Lock does.
        ChoiceSheet {
            id: choiceSheet

            property string setting: ""

            detent: Math.min(0.9, (Theme.space.touchTarget * (choices.length + 2)) / Math.max(1, height))
            onChosen: value => {
                page.giveBackKeyboard();
                if (setting === "button")
                    page.choices.leftHanded = value === "right";
                else
                    page.choices.capsLock = value;
            }
            onRejected: page.giveBackKeyboard()
        },

        Alert {
            id: messageAlert

            title: "Could not change the login screen\u2019s layout"
            buttons: [{ text: "OK", role: "default" }]
            onClicked: page.giveBackKeyboard()
        }
    ]
}
