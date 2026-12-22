// --shots DIR: saves a picture of every section, in light and in dark, as
// DIR/<scheme>-<section>.png (the section's name in lower case, with
// hyphens for spaces), prints "SHOT <file>" for each, then quits.
// The directory has to exist.
import QtQuick
import MFruit

Item {
    id: shots

    // The Gallery's window: Main.qml.
    required property var window
    property string directory: ""
    property var queue: []
    property int step: 0
    property bool done: false
    property bool waiting: false
    readonly property bool running: directory !== "" && !done

    function arrange() {
        const shot = queue[step];
        Theme.colorScheme = shot.scheme === "dark" ? Qt.ColorScheme.Dark : Qt.ColorScheme.Light;
        window.scrollToSection(shot.section);
    }

    // Takes the picture at the next frame; only then moves on to the next
    // section, so the picture shows the section it is named after.
    function grab() {
        const shot = queue[step];
        const file = directory + "/" + shot.scheme + "-" + window.slug(window.sectionNames[shot.section]) + ".png";
        waiting = true;
        window.contentItem.grabToImage(function (result) {
            console.info("SHOT " + file + (result.saveToFile(file) ? "" : " FAILED"));
            shots.waiting = false;
            shots.step++;
            if (shots.step >= shots.queue.length) {
                shots.done = true;
                Qt.exit(0);
            } else {
                shots.arrange();
            }
        });
    }

    Component.onCompleted: {
        if (directory === "")
            return;
        const list = [];
        for (const scheme of ["light", "dark"])
            for (let i = 0; i < window.sectionNames.length; i++)
                list.push({ scheme: scheme, section: i });
        queue = list;
        Qt.callLater(arrange);
    }

    // Arrange, then wait for the blurred backdrop and the layout to settle
    // before taking the picture.
    Timer {
        interval: 700
        running: shots.running
        repeat: true
        onTriggered: {
            if (!shots.waiting && shots.step < shots.queue.length)
                shots.grab();
        }
    }
}
