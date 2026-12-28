// An app of AppList in a grid: its row, and what the row's button does.
import QtQuick
import MFruit

Item {
    id: cell

    // AppList's roles.
    required property int index
    required property string appId
    required property string name
    required property string summary
    required property url icon
    required property string origin
    required property bool installed
    required property bool update
    required property bool opens
    required property int activity
    required property real progress
    required property bool cancellable
    // The keyboard is on it.
    property bool current: false
    // A list keeps the rows that went, for apps that come: until then they
    // are not there for a screen reader either.
    readonly property bool inUse: index >= 0
    readonly property bool busy: activity !== Software.None
    readonly property string action: !installed ? "Get" : update ? "Update" : opens ? "Open" : ""

    visible: inUse

    // The row was tapped.
    signal clicked()
    // The button: the app's page is wanted, or the app, or to stop, or to
    // start it.
    signal opened()
    signal got()
    signal cancelled()
    signal launched()

    function act() {
        if (busy) {
            if (cancellable)
                cancelled();
        } else if (action === "Open") {
            launched();
        } else if (action !== "" && origin === "pi-apps") {
            // Its page has the warning.
            opened();
        } else if (action !== "") {
            got();
        }
    }

    AppRow {
        objectName: cell.inUse ? "app-" + cell.appId : ""

        x: Theme.space.xxs
        width: parent.width - 2 * x
        height: parent.height
        text: cell.name
        summary: cell.summary
        iconSource: cell.icon
        note: cell.origin === "pi-apps" ? "Pi-Apps" : cell.action === "" ? "Installed" : ""
        command: cell.action
        busy: cell.busy
        progress: cell.progress
        cancellable: cell.cancellable
        current: cell.current
        onClicked: cell.clicked()
        onActed: cell.act()
    }
}
