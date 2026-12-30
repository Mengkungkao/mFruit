// Lock Screen: when the screen turns off by itself.
//
// The time is kept in GNOME's settings (RestChoices), and the shell turns the
// screen off (Rest, desktop/shell).
pragma ComponentBehavior: Bound
import QtQuick
import MFruit

DetailPage {
    id: page

    required property RestChoices rest
    readonly property var times: [60, 120, 300, 600, 1800, 3600, 0]

    // "10 minutes", whichever time another program may have chosen.
    function inWords(seconds: int): string {
        if (seconds === 0)
            return "Never";
        const [count, unit] = seconds % 3600 === 0 ? [seconds / 3600, "hour"]
                              : seconds % 60 === 0 ? [seconds / 60, "minute"] : [seconds, "second"];
        return count + " " + unit + (count === 1 ? "" : "s");
    }

    // The times to choose from, with the one in use among them.
    function choices(): var {
        const now = rest.seconds;
        const all = times.includes(now) ? times
                    : [...times, now].sort((a, b) => (a || Infinity) - (b || Infinity));
        return all.map(seconds => ({ value: String(seconds), text: inWords(seconds), detail: "",
                                     current: seconds === now }));
    }

    GroupedList {
        width: parent.width
        footer: !page.rest.available
                ? "The desktop\u2019s settings are not installed, so this page cannot change anything."
                : page.rest.seconds === 0
                ? "The screen stays on. Rest in Control Centre turns it off; any key, the mouse or a touch brings it back."
                : "After this long without the mouse, the keyboard or a touch. Any of them brings it back. The "
                  + "Raspberry Pi stays on: downloads and music go on, and a video keeps the screen on."

        ListRow {
            id: offRow
            objectName: "item-screen-off"

            function open() {
                timeSheet.show(text, page.choices());
            }

            text: "Turn Off the Screen"
            value: page.rest.available ? page.inWords(page.rest.seconds) : ""
            accessory: enabled ? ListRow.Chevron : ListRow.None
            enabled: page.rest.available
            // The keyboard starts here.
            focus: true
            onClicked: open()
            Keys.onReturnPressed: open()
            Keys.onEnterPressed: open()
        }
    }

    overlay: [
        ChoiceSheet {
            id: timeSheet
            objectName: "timeSheet"

            onChosen: value => {
                offRow.forceActiveFocus();
                page.rest.seconds = Number(value);
            }
            onRejected: offRow.forceActiveFocus()
        }
    ]
}
