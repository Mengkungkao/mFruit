// Asks the shell's MFruit.Shell module for app icons, as the dock and the
// home screen do (Icons.url, then an Image from the image provider), and
// prints one line per icon: ICON <name> <url> <status> <width>x<height>.
// Image.Ready is 1. The session test runs it with the installed module, on
// the offscreen platform, which gives Qt no icon theme folders of its own.
import QtQuick
import MFruit.Shell

Item {
    id: root

    property var names: ["system-file-manager", "chromium", "folder"]
    property int done: 0

    Repeater {
        model: root.names

        Image {
            required property string modelData

            source: Icons.url(modelData)
            sourceSize: Qt.size(64, 64)
            onStatusChanged: {
                if (status === Image.Ready || status === Image.Error)
                    root.report(modelData, source, status, implicitWidth, implicitHeight);
            }
            Component.onCompleted: {
                if (source.toString() === "")
                    root.report(modelData, "", -1, 0, 0);
            }
        }
    }

    function report(name, url, status, width, height) {
        console.log("ICON " + name + " " + (url.toString() || "-") + " " + status + " " + width + "x" + height);
        if (++done === names.length)
            Qt.callLater(Qt.quit);
    }
}
