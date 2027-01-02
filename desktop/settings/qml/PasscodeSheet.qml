// Turns the passcode on, changes it or turns it off. A new one is typed twice:
// the second time it has to be the same. Then the person's password, without
// which nothing changes; a wrong one is typed again.
//
//     PasscodeSheet { id: sheet; passcode: passcode; onDone: row.forceActiveFocus() }
//     PasscodeSettings { id: passcode }
//     ... sheet.show(), sheet.showRemoval()
import QtQuick
import MFruit

Sheet {
    id: sheet

    required property PasscodeSettings passcode
    property bool removes: false
    property string first: ""
    // The new one, typed twice.
    property string code: ""

    readonly property bool proving: removes || code !== ""

    // It was changed, and the sheet is closed.
    signal done

    function show() {
        removes = false;
        startAgain("");
        open();
        pane.forceActiveFocus();
    }

    function showRemoval() {
        removes = true;
        startAgain("");
        open();
        field.forceActiveFocus();
    }

    function startAgain(why: string) {
        first = code = "";
        field.clear();
        proof.problem = "";
        pane.clear();
        pane.errorText = why;
    }

    function entered() {
        const typed = pane.text;
        if (first === "") {
            first = typed;
            pane.clear();
        } else if (typed === first) {
            code = typed;
            pane.clear();
            field.forceActiveFocus();
        } else {
            startAgain("They were not the same. Start again.");
            pane.shake();
        }
    }

    function prove() {
        const password = field.text;
        if (password === "" || passcode.busy)
            return;
        proof.problem = "";
        if (removes)
            passcode.remove(password);
        else
            passcode.set(code, password);
    }

    title: removes ? "Turn Off Passcode" : "New Passcode"
    cancelText: "Cancel"
    // All of the pane, or of the password with what is wrong with it, under
    // the title bar.
    detent: Math.min(1, (Theme.space.md + Theme.space.touchTarget + Math.max(pane.implicitHeight, proof.fullHeight)
                         + 2 * Theme.space.lg) / Math.max(1, height))
    onRejected: startAgain("")

    Connections {
        target: sheet.passcode
        enabled: sheet.opened

        function onDone() {
            sheet.startAgain("");
            sheet.close();
            sheet.done();
        }
        function onDenied() {
            field.clear();
            field.forceActiveFocus();
            proof.problem = "That was not your password. Try again.";
            if (!Theme.reduceMotion)
                shaking.restart();
        }
        // The page says what it was.
        function onFailed() {
            sheet.startAgain("");
            sheet.close();
        }
    }

    Keyboards {
        id: keyboards
    }

    PasscodePane {
        id: pane
        objectName: "passcodePane"

        anchors.horizontalCenter: parent.horizontalCenter
        y: Math.max(0, Math.round((parent.height - height) / 2))
        visible: !sheet.proving
        active: !sheet.proving
        passwordOffered: false
        padShown: keyboards.touchScreen || !keyboards.connected
        room: sheet.height - Theme.space.md - Theme.space.touchTarget - 2 * Theme.space.lg
        hint: sheet.first === "" ? "Choose six digits" : "Enter them again"
        onSubmitted: sheet.entered()
        // Otherwise the pane would take it, to empty itself.
        Keys.onEscapePressed: sheet.reject()
    }

    Column {
        id: proof
        objectName: "passcodeProof"

        property string problem: ""
        property real shakeOffset: 0
        readonly property real fullHeight: message.implicitHeight + field.implicitHeight + wrong.implicitHeight
                                           + 2 * spacing

        x: Math.round((parent.width - width) / 2) + shakeOffset
        // Above the middle: the on-screen keyboard comes from below.
        y: Math.max(0, Math.round((parent.height - height) * 0.3))
        width: Math.min(parent.width, 320)
        spacing: Theme.space.sm
        visible: sheet.proving

        Label {
            id: message
            objectName: "proofMessage"

            width: parent.width
            horizontalAlignment: Text.AlignHCenter
            wrapMode: Text.Wrap
            text: sheet.removes ? "Enter your password to turn off the passcode."
                                : "Enter your password to finish."
        }
        PasswordField {
            id: field
            objectName: "proofField"

            width: parent.width
            active: sheet.proving
            busy: sheet.passcode.busy
            placeholderText: "Password"
            submitText: sheet.removes ? "Turn Off" : "Finish"
            onSubmitted: sheet.prove()
            Keys.onEscapePressed: sheet.reject()
        }
        Label {
            id: wrong
            objectName: "proofProblem"

            width: parent.width
            visible: text !== ""
            horizontalAlignment: Text.AlignHCenter
            wrapMode: Text.Wrap
            textStyle: Theme.type.footnote
            color: Theme.color.danger
            text: proof.problem
        }

        SequentialAnimation {
            id: shaking

            NumberAnimation { target: proof; property: "shakeOffset"; to: -12; duration: 50 }
            NumberAnimation { target: proof; property: "shakeOffset"; to: 12; duration: 80 }
            NumberAnimation { target: proof; property: "shakeOffset"; to: -8; duration: 70 }
            NumberAnimation { target: proof; property: "shakeOffset"; to: 6; duration: 60 }
            NumberAnimation { target: proof; property: "shakeOffset"; to: 0; duration: 50 }
        }
    }
}
