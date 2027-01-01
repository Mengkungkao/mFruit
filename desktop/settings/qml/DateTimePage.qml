// Date & Time: the time zone, 12 or 24 hours, and the clock, which sets
// itself from the network or is set here.
//
// The time zone and the clock are the computer's, so mfruitos-system changes
// them (SystemSettings), as an administrator may. How the time is written is
// the person's own, in GNOME's settings (WallClock), and the status bar
// follows it.
pragma ComponentBehavior: Bound
import QtQuick
import MFruit
import "typing.js" as Typing

DetailPage {
    id: page

    // Somebody can see the window.
    property bool seen: true
    readonly property alias system: systemSettings
    readonly property alias clock: wallClock
    readonly property alias clockState: kernelClock
    readonly property alias zones: timeZones
    // For tests.
    readonly property alias zoneSheet: zoneSheet
    readonly property alias dateSheet: dateSheet
    readonly property alias timeSheet: timeSheet
    readonly property alias messageAlert: messageAlert

    // What was asked for is shown until it is so, or refused.
    property string askedZone: ""
    property bool askedAutomatic: false
    readonly property string zone: system.busy.includes("timezone") ? askedZone
                                                                    : system.values.timezone ?? clock.zone
    readonly property var zonePlace: zones.place(zone)
    // undefined when nothing here sets the clock from the network.
    readonly property var networkTime: system.busy.includes("networkTime") ? askedAutomatic
                                                                           : system.values.networkTime
    readonly property bool byHand: system.available && networkTime !== true

    // Each is opened from its row, where the keyboard comes back to.
    function openZones(row) {
        if (system.busy.includes("timezone"))
            return;
        lastSetting = row;
        zoneSearch.clear();
        zoneSheet.used = true;
        zoneView.currentIndex = zoneView.model.findIndex(place => place.id === page.zone);
        zoneView.positionViewAtIndex(Math.max(0, zoneView.currentIndex), ListView.Center);
        zoneSheet.open();
        // Not the search field, which would bring up the on-screen keyboard.
        zoneView.forceActiveFocus();
    }

    // The time now, in the zone it is now: JavaScript keeps the zone the
    // program started in until told.
    function timeNow() {
        Date.timeZoneUpdated();
        return new Date();
    }

    function openDate(row) {
        lastSetting = row;
        const now = timeNow();
        dateSheet.year = Math.max(dateSheet.firstYear, Math.min(dateSheet.lastYear, now.getFullYear()));
        dateSheet.month = now.getMonth();
        dateSheet.day = now.getDate();
        dateSheet.open();
        dayColumn.forceActiveFocus();
    }

    function openTime(row) {
        lastSetting = row;
        const now = timeNow();
        timeSheet.hour = now.getHours();
        timeSheet.minute = now.getMinutes();
        timeSheet.open();
        hourColumn.forceActiveFocus();
    }

    function tell(title, text) {
        messageAlert.title = title;
        messageAlert.message = text;
        messageAlert.open();
    }

    SystemSettings {
        id: systemSettings
    }

    WallClock {
        id: wallClock
    }

    ClockState {
        id: kernelClock

        active: page.seen && page.networkTime === true
    }

    TimeZones {
        id: timeZones
    }

    Connections {
        target: page.system

        function onFailed(name: string, message: string) {
            page.tell(name === "timezone" ? "Could not change the time zone"
                      : name === "networkTime" ? "Could not change how the clock is set"
                                               : "Could not set the clock", message);
        }
    }

    // The date and time now, large.
    Column {
        width: parent.width
        spacing: Theme.space.xxs

        Label {
            objectName: "clockTime"

            width: parent.width
            horizontalAlignment: Text.AlignHCenter
            textStyle: Theme.type.largeTitle
            emphasized: true
            text: Qt.formatTime(page.clock.now, page.clock.timeFormat)
        }
        Label {
            objectName: "clockDate"

            width: parent.width
            horizontalAlignment: Text.AlignHCenter
            textStyle: Theme.type.callout
            color: Theme.color.secondaryLabel
            text: page.clock.now.toLocaleDateString(Qt.locale(), Locale.LongFormat)
        }
    }

    GroupedList {
        width: parent.width

        ListRow {
            id: zoneRow
            objectName: "item-timezone"

            text: "Time Zone"
            // The keyboard starts here.
            focus: true
            enabled: page.system.available
            value: {
                const offset = page.zones.offset(page.zone, page.clock.now);
                const city = page.zonePlace.city ?? "";
                return offset === "" || city === "UTC" ? city : city + ", " + offset;
            }
            accessory: ListRow.Chevron
            onClicked: page.openZones(zoneRow)
            Keys.onReturnPressed: click()
        }
        ListRow {
            objectName: "item-format"

            text: "24-Hour Time"
            accessory: ListRow.Toggle
            enabled: page.clock.canChooseFormat
            onToggled: page.clock.setTwentyFourHour(checked)

            // The setting's word, after a tap as well.
            Binding on checked {
                value: page.clock.twentyFourHour
            }
        }
    }

    GroupedList {
        objectName: "automaticGroup"

        width: parent.width
        footer: page.system.missing ? "mFruit OS\u2019s system service is not installed, so the time zone and the clock "
                                      + "cannot be changed here."
              : !page.system.available ? ""
              : page.networkTime === undefined ? "No service that sets the clock from the network is installed."
              : page.networkTime ? (page.clockState.synchronised ? "Set from the network."
                                                                 : "Waiting for the network to set the clock.")
              : page.clockState.keepsTime ? "Set the date and time by hand."
              : "This computer\u2019s clock does not run while it is switched off: a time set by hand is lost then."

        ListRow {
            objectName: "item-automatic"

            text: "Set Automatically"
            accessory: ListRow.Toggle
            enabled: page.system.available && page.networkTime !== undefined
            onToggled: {
                page.askedAutomatic = checked;
                page.system.set("networkTime", checked);
            }

            // The service's word, after a tap as well.
            Binding on checked {
                value: page.networkTime === true
            }
        }
        ListRow {
            id: dateRow
            objectName: "item-date"

            visible: page.byHand
            text: "Date"
            value: page.clock.now.toLocaleDateString(Qt.locale(), Locale.ShortFormat)
            accessory: ListRow.Chevron
            onClicked: page.openDate(dateRow)
            Keys.onReturnPressed: click()
        }
        ListRow {
            id: timeRow
            objectName: "item-time"

            visible: page.byHand
            text: "Time"
            value: Qt.formatTime(page.clock.now, page.clock.timeFormat)
            accessory: ListRow.Chevron
            onClicked: page.openTime(timeRow)
            Keys.onReturnPressed: click()
        }
    }

    overlay: [
        // The time zones, by city, with a search field.
        Sheet {
            id: zoneSheet

            // Opened once: its rows are not made with the page, which would
            // take longer to show.
            property bool used: false

            function choose(id) {
                close();
                page.giveBackKeyboard();
                if (id === page.zone)
                    return;
                page.askedZone = id;
                page.system.set("timezone", id);
            }

            title: "Time Zone"
            cancelText: "Cancel"
            detent: 0.9
            onRejected: page.giveBackKeyboard()

            SearchField {
                id: zoneSearch
                objectName: "zoneSearch"

                x: Theme.space.margin
                y: Theme.space.sm
                width: parent.width - 2 * Theme.space.margin
                placeholderText: "City or Country"
                Keys.onDownPressed: {
                    zoneView.currentIndex = 0;
                    zoneView.forceActiveFocus();
                }
                onAccepted: {
                    if (zoneView.count > 0)
                        zoneSheet.choose(zoneView.model[0].id);
                }
            }

            ListView {
                id: zoneView
                objectName: "zoneList"

                anchors.top: zoneSearch.bottom
                anchors.topMargin: Theme.space.sm
                anchors.bottom: parent.bottom
                width: parent.width
                clip: true
                boundsBehavior: Flickable.StopAtBounds
                model: zoneSheet.used ? page.zones.matching(zoneSearch.text) : []
                keyNavigationEnabled: true
                Keys.onPressed: event => event.accepted = Typing.search(event, zoneSearch)
                Keys.onUpPressed: event => {
                    if (currentIndex <= 0)
                        zoneSearch.forceActiveFocus();
                    else
                        event.accepted = false;
                }

                delegate: ListRow {
                    id: zoneItem

                    required property var modelData

                    objectName: "zone-" + modelData.id
                    width: ListView.view.width
                    text: modelData.city
                    subtitle: [modelData.country, page.zones.offset(modelData.id, page.clock.now)]
                              .filter(part => part !== "").join(", ")
                    value: page.zones.time(modelData.id, page.clock.now, page.clock.timeFormat)
                    accessory: ListRow.Checkmark
                    checked: modelData.id === page.zone
                    focus: ListView.isCurrentItem
                    onClicked: zoneSheet.choose(zoneItem.modelData.id)
                    Keys.onReturnPressed: zoneSheet.choose(zoneItem.modelData.id)
                    Keys.onEnterPressed: zoneSheet.choose(zoneItem.modelData.id)
                }
            }
        },

        // The date by hand.
        Sheet {
            id: dateSheet

            // As mfruitos-system takes them.
            readonly property int firstYear: 2000
            readonly property int lastYear: 2099
            property int day: 1
            // From 0, as JavaScript has them.
            property int month: 0
            property int year: firstYear
            readonly property int days: new Date(year, month + 1, 0).getDate()

            // The 31st of a month that has none is its last day.
            onDaysChanged: day = Math.min(day, days)

            title: "Date"
            cancelText: "Cancel"
            doneText: "Set"
            detent: Math.min(0.9, 280 / Math.max(1, height))
            onRejected: page.giveBackKeyboard()
            onAccepted: {
                page.giveBackKeyboard();
                // The time of day goes on.
                const now = page.timeNow();
                page.system.setTime(new Date(year, month, day, now.getHours(), now.getMinutes(), now.getSeconds(),
                                             now.getMilliseconds()));
            }
            Keys.onReturnPressed: accept()
            Keys.onEnterPressed: accept()

            Row {
                anchors.horizontalCenter: parent.horizontalCenter
                y: Theme.space.sm
                spacing: Theme.space.md

                NumberColumn {
                    id: dayColumn
                    objectName: "day"

                    text: "Day"
                    from: 1
                    to: dateSheet.days
                    value: dateSheet.day
                    shown: String(value)
                    onMoved: value => dateSheet.day = value
                    KeyNavigation.right: monthColumn
                }
                NumberColumn {
                    id: monthColumn
                    objectName: "month"

                    width: 170
                    text: "Month"
                    to: 11
                    value: dateSheet.month
                    shown: Qt.locale().standaloneMonthName(value, Locale.LongFormat)
                    onMoved: value => dateSheet.month = value
                    KeyNavigation.right: yearColumn
                }
                NumberColumn {
                    id: yearColumn
                    objectName: "year"

                    width: 100
                    text: "Year"
                    from: dateSheet.firstYear
                    to: dateSheet.lastYear
                    wraps: false
                    value: dateSheet.year
                    shown: String(value)
                    onMoved: value => dateSheet.year = value
                }
            }
        },

        // The time by hand.
        Sheet {
            id: timeSheet

            // Of the day, whichever way it is written.
            property int hour: 0
            property int minute: 0
            readonly property bool twelve: !page.clock.twentyFourHour

            title: "Time"
            cancelText: "Cancel"
            doneText: "Set"
            detent: Math.min(0.9, 280 / Math.max(1, height))
            onRejected: page.giveBackKeyboard()
            onAccepted: {
                page.giveBackKeyboard();
                const now = page.timeNow();
                page.system.setTime(new Date(now.getFullYear(), now.getMonth(), now.getDate(), hour, minute));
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

            buttons: [{ text: "OK", role: "default" }]
            onClicked: page.giveBackKeyboard()
        }
    ]
}
