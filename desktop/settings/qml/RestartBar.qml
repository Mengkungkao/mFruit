// A bar at the bottom edge of a page, while changed settings wait for a
// restart: it says which, and Restart Now asks to restart. With none it has
// no height.
//
//     RestartBar { width: parent.width; system: systemSettings; onAsked: confirm.open() }
import QtQuick
import MFruit

Rectangle {
    id: bar

    required property SystemSettings system
    // As wide as the page's settings above it.
    property real contentWidth: width
    // Something else that waits for a restart, in a sentence; "" for nothing.
    property string reason: ""
    readonly property alias row: restartRow
    readonly property bool shown: system !== null && (reason !== "" || system.restartNeeded.length > 0)

    signal asked()

    // The settings that can wait, by mfruitos-system's names, in the order of
    // the page.
    readonly property var names: [["i2c", "I2C"], ["spi", "SPI"], ["serial", "the serial port"],
                                  ["camera", "the camera"], ["hostname", "the name"]]

    // "I2C, SPI and the camera change when the computer restarts."
    function sentence(waiting) {
        const known = names.filter(([name]) => waiting.includes(name)).map(([, text]) => text);
        const what = known.concat(waiting.filter(name => !names.some(([other]) => other === name)));
        if (what.length === 0)
            return "";
        const list = what.length === 1 ? what[0] : what.slice(0, -1).join(", ") + " and " + what[what.length - 1];
        return list.charAt(0).toUpperCase() + list.slice(1) + (what.length === 1 ? " changes" : " change")
               + " when the computer restarts.";
    }

    height: shown ? card.height + 2 * Theme.space.md : 0
    visible: shown
    color: Theme.color.groupedBackground

    // The line between it and the page above.
    Rectangle {
        width: parent.width
        height: 1
        color: Theme.color.separator
    }

    GroupedList {
        id: card

        width: bar.contentWidth
        anchors.centerIn: parent

        ListRow {
            id: restartRow
            objectName: "restartNow"

            readonly property bool restarting: bar.system?.busy.includes("restart") ?? false

            glyph: "update"
            glyphColor: Theme.color.orange
            text: restarting ? "Restarting\u2026" : "Restart Now"
            subtitle: bar.reason !== "" ? bar.reason : bar.sentence(bar.system?.restartNeeded ?? [])
            enabled: !restarting
            onClicked: bar.asked()
            Keys.onReturnPressed: click()
        }
    }
}
