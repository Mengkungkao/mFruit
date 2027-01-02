// Log Out, Restart or Shut Down, once the person says so: what Control Centre
// and the computer's button ask first. It does nothing itself.
//
//     PowerQuestion { id: question; onAgreed: action => SessionControl.act(action) }
//     ... question.ask("restart")
import QtQuick
import MFruit

Alert {
    id: root

    // "logOut", "restart" or "shutDown".
    property string action: ""

    signal agreed(string action)

    function ask(action: string) {
        root.action = action;
        title = action === "logOut" ? qsTr("Log out now?")
                : action === "restart" ? qsTr("Restart now?") : qsTr("Shut down now?");
        message = action === "logOut" ? qsTr("Apps that are open will close.")
                  : qsTr("Apps that are open will close, and the Raspberry Pi will %1.")
                    .arg(action === "restart" ? qsTr("start again") : qsTr("turn off"));
        buttons = [{ text: qsTr("Cancel"), role: "cancel" },
                   { text: action === "logOut" ? qsTr("Log Out")
                           : action === "restart" ? qsTr("Restart") : qsTr("Shut Down"),
                     role: "destructive" }];
        open();
    }

    onClicked: index => {
        if (index === 1)
            agreed(action);
    }
}
