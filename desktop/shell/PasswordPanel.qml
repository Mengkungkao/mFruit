// The password prompt's box: what the password is for, whose it is, a field
// for it, and Cancel and Allow. PasswordPrompt shows it over the dimmed
// screen and gives it what PasswordAgent says.
//
//     PasswordPanel {
//         message: "A password is needed to change the time zone."
//         people: [{ name: "alex", realName: "Alex Rivera", initials: "AR" }]
//         onAnswered: text => agent.answer(text)
//     }
//
// Enter allows and Escape cancels, also while a password is being checked.
// With several people, their row opens a list to choose from. In less room
// than it needs (above an on-screen keyboard on a small screen) it leaves
// out the lock, then the person, if there is only one.
pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Templates as T
import MFruit

FocusScope {
    id: panel

    property string message: ""
    // Whose password will do: { name, realName, initials }; and which it is.
    property var people: []
    property int person: 0
    // What is asked for, when it is not the password, and whether the answer
    // may be seen.
    property string question: ""
    property bool answerVisible: false
    property bool checking: false
    property string problem: ""
    // The height there is for it; 0 for as much as it wants.
    property real room: 0

    readonly property var who: people[person] ?? null
    readonly property bool several: people.length > 1
    property bool choosing: false
    // What it cannot do without, and what the rest adds.
    readonly property real least: body.topPadding + texts.height + body.spacing + body.bottomPadding + buttons.height
                                  + (choosing ? list.height
                                              : entry.height + (problem !== "" ? body.spacing + problemLabel.height : 0))
    readonly property real personAdds: personRow.height + body.spacing
    readonly property real lockAdds: lock.height + body.spacing
    readonly property bool showsPerson: several || room <= 0 || least + personAdds <= room
    readonly property bool showsLock: room <= 0 || least + personAdds + lockAdds <= room

    signal answered(string text)
    signal cancelled
    signal personChosen(int index)

    // Empty, with the keyboard in the field: as it opens.
    function reset() {
        choosing = false;
        field.clear();
        field.forceActiveFocus();
    }

    // The password was wrong.
    function shake() {
        if (!Theme.reduceMotion)
            shaking.restart();
    }

    function submit() {
        if (checking || choosing || field.text === "")
            return;
        const text = field.text;
        field.clear();
        answered(text);
    }

    function cancel() {
        choosing = false;
        field.clear();
        cancelled();
    }

    function openList() {
        if (!several || checking)
            return;
        list.currentIndex = person;
        choosing = true;
        list.forceActiveFocus();
    }

    function closeList() {
        choosing = false;
        field.forceActiveFocus();
    }

    function choose(index) {
        closeList();
        if (index === person)
            return;
        // What was typed was for the other one.
        field.clear();
        personChosen(index);
    }

    implicitWidth: 340
    implicitHeight: body.height + buttons.height
    width: implicitWidth
    height: implicitHeight

    Accessible.role: Accessible.Dialog
    Accessible.name: title.text

    Keys.onEscapePressed: {
        if (choosing)
            closeList();
        else
            cancel();
    }

    SequentialAnimation {
        id: shaking

        NumberAnimation { target: entry; property: "x"; to: -12; duration: 50 }
        NumberAnimation { target: entry; property: "x"; to: 12; duration: 80 }
        NumberAnimation { target: entry; property: "x"; to: -8; duration: 70 }
        NumberAnimation { target: entry; property: "x"; to: 6; duration: 60 }
        NumberAnimation { target: entry; property: "x"; to: 0; duration: 50 }
    }

    // Nothing shows through: the material's border on a plain ground.
    Rectangle {
        anchors.fill: parent
        radius: Theme.radius.sheet
        color: Theme.color.secondaryGroupedBackground
        border.width: 1
        border.color: Theme.material.thick.border
    }

    Column {
        id: body

        x: Theme.space.lg
        width: panel.width - 2 * Theme.space.lg
        topPadding: Theme.space.lg
        bottomPadding: Theme.space.md
        spacing: Theme.space.sm

        Rectangle {
            id: lock
            objectName: "lock"

            anchors.horizontalCenter: parent.horizontalCenter
            visible: panel.showsLock
            width: 52
            height: 52
            radius: height / 2
            color: Theme.color.accent

            Glyph {
                anchors.centerIn: parent
                name: "lock"
                size: 28
                weight: 2.2
                color: Theme.color.accentLabel
            }
        }

        Column {
            id: texts

            width: parent.width
            spacing: Theme.space.xxs

            Label {
                id: title
                objectName: "title"

                width: parent.width
                textStyle: Theme.type.headline
                horizontalAlignment: Text.AlignHCenter
                wrapMode: Text.WordWrap
                text: qsTr("Administrator Password")
            }
            Label {
                objectName: "message"

                width: parent.width
                visible: text !== ""
                textStyle: Theme.type.subheadline
                horizontalAlignment: Text.AlignHCenter
                wrapMode: Text.Wrap
                maximumLineCount: 5
                elide: Text.ElideRight
                // What an app says is text, whatever it looks like.
                textFormat: Text.PlainText
                text: panel.message
            }
        }

        T.AbstractButton {
            id: personRow
            objectName: "personRow"

            width: parent.width
            height: 48
            visible: panel.showsPerson
            focusPolicy: panel.several ? Qt.TabFocus : Qt.NoFocus
            Accessible.name: panel.who ? panel.who.realName : ""
            onClicked: {
                if (panel.choosing)
                    panel.closeList();
                else
                    panel.openList();
            }
            Keys.onReturnPressed: panel.openList()
            Keys.onEnterPressed: panel.openList()
            Keys.onDownPressed: panel.openList()

            background: Rectangle {
                radius: Theme.radius.card
                color: Theme.color.tertiaryFill
                border.width: personRow.visualFocus ? 2 : 0
                border.color: Theme.color.focusRing
            }
            contentItem: Item {
                Rectangle {
                    id: picture

                    x: Theme.space.xs
                    anchors.verticalCenter: parent.verticalCenter
                    width: 32
                    height: 32
                    radius: height / 2
                    gradient: Gradient {
                        GradientStop { position: 0; color: Theme.color.orange }
                        GradientStop { position: 1; color: Theme.color.accent }
                    }

                    Label {
                        anchors.centerIn: parent
                        textStyle: Theme.type.footnote
                        emphasized: true
                        color: "white"
                        text: panel.who ? panel.who.initials : ""
                    }
                }
                Label {
                    objectName: "personName"

                    anchors.left: picture.right
                    anchors.leftMargin: Theme.space.sm
                    anchors.right: arrow.left
                    anchors.rightMargin: Theme.space.xs
                    anchors.verticalCenter: parent.verticalCenter
                    textStyle: Theme.type.body
                    textFormat: Text.PlainText
                    elide: Text.ElideRight
                    text: panel.who ? panel.who.realName : ""
                }
                Glyph {
                    id: arrow
                    objectName: "personArrow"

                    anchors.right: parent.right
                    anchors.rightMargin: Theme.space.sm
                    anchors.verticalCenter: parent.verticalCenter
                    visible: panel.several
                    name: "chevronDown"
                    size: 16
                    weight: 2.4
                    color: Theme.color.secondaryLabel
                }
            }
        }

        // Everyone whose password will do, in the field's place.
        ListView {
            id: list
            objectName: "list"

            width: parent.width
            height: Math.min(count, 4) * Theme.space.touchTarget
            visible: panel.choosing
            clip: true
            boundsBehavior: Flickable.StopAtBounds
            model: panel.people
            Keys.onReturnPressed: panel.choose(currentIndex)
            Keys.onEnterPressed: panel.choose(currentIndex)
            Keys.onSpacePressed: panel.choose(currentIndex)

            delegate: Item {
                id: choice

                required property int index
                required property var modelData
                readonly property string text: modelData.realName

                objectName: "choice-" + index
                width: ListView.view.width
                height: Theme.space.touchTarget
                Accessible.role: Accessible.RadioButton
                Accessible.name: text

                Rectangle {
                    anchors.fill: parent
                    radius: Theme.radius.control
                    visible: choice.ListView.isCurrentItem || tap.pressed
                    color: Theme.color.highlight
                }
                Label {
                    anchors.left: parent.left
                    anchors.leftMargin: Theme.space.sm
                    anchors.right: tick.left
                    anchors.verticalCenter: parent.verticalCenter
                    textStyle: Theme.type.body
                    textFormat: Text.PlainText
                    elide: Text.ElideRight
                    text: choice.text
                }
                Glyph {
                    id: tick

                    anchors.right: parent.right
                    anchors.rightMargin: Theme.space.sm
                    anchors.verticalCenter: parent.verticalCenter
                    visible: choice.index === panel.person
                    name: "checkmark"
                    size: 16
                    weight: 2.6
                    color: Theme.color.accent
                }
                TapHandler {
                    id: tap

                    onTapped: panel.choose(choice.index)
                }
            }
        }

        Item {
            width: parent.width
            height: entry.height
            visible: !panel.choosing

            Item {
                id: entry
                objectName: "entry"

                width: parent.width
                height: Theme.space.touchTarget

                // Read-only while it is checked, not disabled: the keyboard,
                // and an on-screen one, stay.
                T.TextField {
                    id: field
                    objectName: "field"

                    anchors.fill: parent
                    leftPadding: Theme.space.md
                    rightPadding: Theme.space.md
                    focus: true
                    readOnly: panel.checking
                    opacity: panel.checking ? 0.5 : 1
                    color: Theme.color.label
                    selectionColor: Theme.color.selection
                    selectedTextColor: Theme.color.label
                    verticalAlignment: TextInput.AlignVCenter
                    font: Theme.type.body.font
                    echoMode: panel.answerVisible ? TextInput.Normal : TextInput.Password
                    passwordCharacter: "\u2022"
                    inputMethodHints: Qt.ImhSensitiveData | Qt.ImhNoPredictiveText | Qt.ImhNoAutoUppercase
                    Accessible.name: placeholder.text
                    Accessible.passwordEdit: !panel.answerVisible
                    Keys.onReturnPressed: panel.submit()
                    Keys.onEnterPressed: panel.submit()

                    background: Rectangle {
                        radius: Theme.radius.card
                        color: Theme.color.tertiaryFill
                        border.width: field.activeFocus ? 2 : 0
                        border.color: Theme.color.focusRing

                        // Templates draw no placeholder: this is it.
                        Label {
                            id: placeholder
                            objectName: "placeholder"

                            x: field.leftPadding
                            width: parent.width - field.leftPadding - field.rightPadding
                            anchors.verticalCenter: parent.verticalCenter
                            visible: field.text === "" && field.preeditText === ""
                            textStyle: Theme.type.body
                            textFormat: Text.PlainText
                            color: Theme.color.placeholder
                            elide: Text.ElideRight
                            text: panel.question !== "" ? panel.question : qsTr("Password")
                        }
                    }
                }
            }
        }

        Label {
            id: problemLabel
            objectName: "problem"

            width: parent.width
            visible: panel.problem !== "" && !panel.choosing
            textStyle: Theme.type.footnote
            horizontalAlignment: Text.AlignHCenter
            wrapMode: Text.Wrap
            maximumLineCount: 3
            elide: Text.ElideRight
            textFormat: Text.PlainText
            color: Theme.color.danger
            text: panel.problem
            Accessible.role: Accessible.AlertMessage
            Accessible.name: text
        }
    }

    component PanelButton: Item {
        id: button

        property alias text: label.text
        property alias emphasized: label.emphasized

        signal clicked

        width: panel.width / 2
        height: Theme.space.touchTarget
        Accessible.role: Accessible.Button
        Accessible.name: text
        Accessible.onPressAction: button.clicked()

        Rectangle {
            anchors.fill: parent
            visible: press.pressed
            color: Theme.color.highlight
            bottomLeftRadius: button.x === 0 ? Theme.radius.sheet : 0
            bottomRightRadius: button.x === 0 ? 0 : Theme.radius.sheet
        }
        Label {
            id: label

            anchors.centerIn: parent
            textStyle: Theme.type.body
            color: Theme.color.accent
            opacity: button.enabled ? 1 : 0.4
        }
        TapHandler {
            id: press

            onTapped: button.clicked()
        }
    }

    Item {
        id: buttons

        y: body.height
        width: panel.width
        height: Theme.space.touchTarget

        PanelButton {
            objectName: "cancel"
            text: qsTr("Cancel")
            onClicked: panel.cancel()
        }
        PanelButton {
            objectName: "allow"
            x: panel.width / 2
            visible: !panel.checking
            enabled: field.text !== "" && !panel.choosing
            text: qsTr("Allow")
            emphasized: true
            onClicked: panel.submit()
        }
        ActivityIndicator {
            objectName: "busy"
            x: panel.width * 3 / 4 - width / 2
            anchors.verticalCenter: parent.verticalCenter
            size: 20
            visible: panel.checking
            running: panel.checking
        }
        Rectangle {
            width: parent.width
            height: 1
            color: Theme.color.separator
        }
        Rectangle {
            x: Math.round(panel.width / 2)
            width: 1
            height: parent.height
            color: Theme.color.separator
        }
    }
}
