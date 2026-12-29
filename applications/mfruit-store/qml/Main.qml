// mFruit Store's window. mfruit-store (src/main.cpp) loads it, with its Store
// and with what to open first from its command line.
import QtQuick
import MFruit

Window {
    id: window

    required property Store store
    property string startWord: ""

    // mFruit Store was started again, with an app.
    function openWord(word: string): void {
        view.openWord(word);
    }

    width: 1100
    height: 760
    minimumWidth: 360
    minimumHeight: 420
    title: view.title
    color: Theme.color.groupedBackground

    StoreView {
        id: view

        anchors.fill: parent
        focus: true
        store: window.store
        startWord: window.startWord
    }
}
