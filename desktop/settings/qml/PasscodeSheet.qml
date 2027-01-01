// Asks for a new passcode, twice: the second time it has to be the same.
//
//     PasscodeSheet { id: sheet; onChosen: code => passcode.set(code) }
//     ... sheet.show()
import QtQuick
import MFruit

Sheet {
    id: sheet

    property string first: ""

    signal chosen(string code)

    function show() {
        startAgain("");
        open();
        pane.forceActiveFocus();
    }

    function startAgain(why: string) {
        first = "";
        pane.clear();
        pane.errorText = why;
    }

    function entered() {
        const code = pane.text;
        if (first === "") {
            first = code;
            pane.clear();
        } else if (code === first) {
            startAgain("");
            close();
            chosen(code);
        } else {
            startAgain("They were not the same. Start again.");
            pane.shake();
        }
    }

    title: "New Passcode"
    cancelText: "Cancel"
    // All of the pane, under the title bar.
    detent: Math.min(1, (Theme.space.md + Theme.space.touchTarget + pane.implicitHeight + 2 * Theme.space.lg)
                        / Math.max(1, height))
    onRejected: startAgain("")

    Keyboards {
        id: keyboards
    }

    PasscodePane {
        id: pane
        objectName: "passcodePane"

        anchors.horizontalCenter: parent.horizontalCenter
        y: Math.max(0, Math.round((parent.height - height) / 2))
        passwordOffered: false
        padShown: keyboards.touchScreen || !keyboards.connected
        room: sheet.height - Theme.space.md - Theme.space.touchTarget - 2 * Theme.space.lg
        hint: sheet.first === "" ? "Choose six digits" : "Enter them again"
        onSubmitted: sheet.entered()
        // Otherwise the pane would take it, to empty itself.
        Keys.onEscapePressed: sheet.reject()
    }
}
