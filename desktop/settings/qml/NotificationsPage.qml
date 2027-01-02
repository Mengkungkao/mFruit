// Notifications: Do Not Disturb, by hand or at the same hours every day, how
// long a banner shows, and which apps may show one.
//
// They are the person's own, in GNOME's settings (NotificationChoices). The
// shell, which shows the notifications, follows them at once, and its Control
// Centre has the same Do Not Disturb. What the shell itself warns of, such as
// wrong passwords, goes by no app's choice here.
pragma ComponentBehavior: Bound
import QtQuick
import MFruit

DetailPage {
    id: page

    readonly property alias choices: notificationChoices
    readonly property alias apps: notificationApps
    readonly property alias clock: wallClock
    // For tests.
    readonly property alias timeSheet: timeSheet
    readonly property alias choiceSheet: choiceSheet
    readonly property alias messageAlert: messageAlert

    // Goes up when something was chosen: what an app may do is asked for, not
    // a property.
    property int revision: 0

    function timeText(minutes) {
        return Qt.formatTime(new Date(2000, 0, 1, Math.floor(minutes / 60), minutes % 60), clock.timeFormat);
    }

    function secondsText(seconds) {
        return seconds === 0 ? "Until Closed" : seconds === 1 ? "1 Second" : seconds + " Seconds";
    }

    function showText(show) {
        return show === NotificationChoices.Off ? "Off" : show === NotificationChoices.Quietly ? "Quietly" : "Banners";
    }

    // revision makes a binding that calls this follow the choices.
    function showOf(app, revision) {
        return choices.show(app);
    }

    // Each is opened from its row, where the keyboard comes back to.
    function openTime(row, setting, minutes) {
        lastSetting = row;
        timeSheet.setting = setting;
        timeSheet.title = row.text;
        timeSheet.hour = Math.floor(minutes / 60);
        timeSheet.minute = minutes % 60;
        timeSheet.open();
        hourColumn.forceActiveFocus();
    }

    function openBannerTime(row) {
        lastSetting = row;
        choiceSheet.app = "";
        choiceSheet.show(row.text, [5, 10, 0].map(seconds => ({
            value: String(seconds),
            text: secondsText(seconds),
            detail: "",
            current: seconds === choices.bannerSeconds
        })));
    }

    function openApp(row, app, name) {
        lastSetting = row;
        choiceSheet.app = app;
        const details = {
            [NotificationChoices.Banners]: "As they come.",
            [NotificationChoices.Quietly]: "Straight to Notification Centre.",
            [NotificationChoices.Off]: "Nothing at all."
        };
        const now = choices.show(app);
        choiceSheet.show(name, [NotificationChoices.Banners, NotificationChoices.Quietly, NotificationChoices.Off]
                               .map(show => ({
            value: String(show),
            text: showText(show),
            detail: details[show],
            current: show === now
        })));
    }

    NotificationChoices {
        id: notificationChoices

        onChanged: page.revision++
    }

    NotificationApps {
        id: notificationApps

        choices: notificationChoices
        onFailed: message => {
            messageAlert.message = message;
            messageAlert.open();
        }
    }

    WallClock {
        id: wallClock
    }

    GroupedList {
        objectName: "quietGroup"

        width: parent.width
        header: "Do Not Disturb"
        footer: !page.choices.available
                ? "The desktop\u2019s settings are not installed, so this page cannot change anything."
              : page.choices.quietHours && page.choices.quietFrom === page.choices.quietTo
                ? "From and To are the same time, so it does not turn on by itself."
                : "Only urgent notifications show a banner. The rest wait in Notification Centre."

        ListRow {
            objectName: "item-do-not-disturb"

            text: "Do Not Disturb"
            // The keyboard starts here.
            focus: true
            enabled: page.choices.available
            accessory: ListRow.Toggle
            onToggled: page.choices.doNotDisturb = checked

            // The setting's word, after a tap as well.
            Binding on checked {
                value: page.choices.doNotDisturb
            }
        }
        ListRow {
            objectName: "item-quiet-hours"

            visible: page.choices.canSchedule
            enabled: page.choices.available
            text: "Turn On by Itself"
            subtitle: "Every day, at the same hours."
            accessory: ListRow.Toggle
            onToggled: page.choices.quietHours = checked

            Binding on checked {
                value: page.choices.quietHours
            }
        }
        ListRow {
            id: fromRow
            objectName: "quietFrom"

            visible: page.choices.canSchedule && page.choices.quietHours
            text: "From"
            value: page.timeText(page.choices.quietFrom)
            accessory: ListRow.Chevron
            onClicked: page.openTime(fromRow, "quietFrom", page.choices.quietFrom)
            Keys.onReturnPressed: click()
        }
        ListRow {
            id: toRow
            objectName: "quietTo"

            visible: page.choices.canSchedule && page.choices.quietHours
            text: "To"
            value: page.timeText(page.choices.quietTo)
            accessory: ListRow.Chevron
            onClicked: page.openTime(toRow, "quietTo", page.choices.quietTo)
            Keys.onReturnPressed: click()
        }
    }

    GroupedList {
        width: parent.width
        header: "Banners"

        ListRow {
            id: bannerRow
            objectName: "item-banner-time"

            visible: page.choices.canSchedule
            text: "Show Banners For"
            value: page.secondsText(page.choices.bannerSeconds)
            accessory: ListRow.Chevron
            onClicked: page.openBannerTime(bannerRow)
            Keys.onReturnPressed: click()
        }
        ActionRow {
            objectName: "item-try-banner"

            text: "Show One to Try It"
            subtitle: canAct ? "" : "Do Not Disturb is on."
            actionText: "Show"
            canAct: !page.choices.doNotDisturb
            onActed: page.apps.tryOne()
        }
    }

    GroupedList {
        objectName: "item-apps"

        width: parent.width
        header: "Apps"
        footer: "An app is listed once it has sent a notification. mFruit OS\u2019s own security warnings always show."

        Repeater {
            model: page.apps.list

            ListRow {
                id: appRow

                required property var modelData

                objectName: "app-" + modelData.id
                text: modelData.name
                iconSource: Icons.url(modelData.icon)
                // One without a picture of its own.
                glyph: iconSource.toString() === "" ? "bell" : ""
                value: page.showText(page.showOf(modelData.id, page.revision))
                accessory: ListRow.Chevron
                onClicked: page.openApp(appRow, modelData.id, modelData.name)
                Keys.onReturnPressed: click()
            }
        }
        InfoRow {
            objectName: visible ? "noApps" : ""

            visible: page.apps.list.length === 0
            text: "No app has sent one yet"
        }
    }

    overlay: [
        ChoiceSheet {
            id: choiceSheet

            // Whose choice it is; "" for how long banners show.
            property string app: ""

            onChosen: value => {
                page.giveBackKeyboard();
                if (app === "")
                    page.choices.bannerSeconds = Number(value);
                else
                    page.choices.setShow(app, Number(value));
            }
            onRejected: page.giveBackKeyboard()
        },

        Sheet {
            id: timeSheet

            // The choice it is for: "quietFrom" or "quietTo".
            property string setting: ""
            // Of the day, whichever way it is written.
            property int hour: 0
            property int minute: 0
            readonly property bool twelve: !page.clock.twentyFourHour

            cancelText: "Cancel"
            doneText: "Set"
            detent: Math.min(0.9, 280 / Math.max(1, height))
            onRejected: page.giveBackKeyboard()
            onAccepted: {
                page.giveBackKeyboard();
                page.choices[setting] = hour * 60 + minute;
            }
            Keys.onReturnPressed: accept()
            Keys.onEnterPressed: accept()

            Row {
                anchors.horizontalCenter: parent.horizontalCenter
                y: Theme.space.sm
                spacing: Theme.space.md

                NumberColumn {
                    id: hourColumn
                    objectName: "hour"

                    text: "Hour"
                    to: 23
                    value: timeSheet.hour
                    shown: timeSheet.twelve ? String((value + 11) % 12 + 1) : String(value).padStart(2, "0")
                    onMoved: value => timeSheet.hour = value
                    KeyNavigation.right: minuteColumn
                }
                NumberColumn {
                    id: minuteColumn
                    objectName: "minute"

                    text: "Minute"
                    value: timeSheet.minute
                    onMoved: value => timeSheet.minute = value
                    KeyNavigation.right: halfColumn
                }
                // Morning or afternoon.
                NumberColumn {
                    id: halfColumn
                    objectName: "half"

                    visible: timeSheet.twelve
                    text: "AM or PM"
                    to: 1
                    value: timeSheet.hour < 12 ? 0 : 1
                    shown: value === 0 ? "AM" : "PM"
                    onMoved: timeSheet.hour = (timeSheet.hour + 12) % 24
                }
            }
        },

        Alert {
            id: messageAlert

            title: "Could not show a notification"
            buttons: [{ text: "OK", role: "default" }]
            onClicked: page.giveBackKeyboard()
        }
    ]
}
