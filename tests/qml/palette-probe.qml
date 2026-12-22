// Prints the colours Qt's platform theme gives apps, as PROBE {json}: with
// QT_QPA_PLATFORMTHEME=gtk3, the ones it reads from the GTK theme. Run by
// test_desktop_theme.py and test_session_dpkg.py with Qt's qml tool.
import QtQuick

QtObject {
    property SystemPalette palette: SystemPalette {
        colorGroup: SystemPalette.Active
    }

    Component.onCompleted: {
        console.log("PROBE " + JSON.stringify({
            highlight: String(palette.highlight),
            highlightedText: String(palette.highlightedText),
            window: String(palette.window),
            windowText: String(palette.windowText)
        }))
        Qt.quit()
    }
}
