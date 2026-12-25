// The desktop's file chooser, for a picture. In a file of its own: what it
// needs is only loaded when it is opened (AppearancePage).
import QtQuick.Dialogs

FileDialog {
    title: "Choose a Picture"
    fileMode: FileDialog.OpenFile
    acceptLabel: "Choose"
}
