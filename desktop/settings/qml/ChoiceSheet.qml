// A sheet with one setting's choices, the one in use with a checkmark:
//
//     ChoiceSheet { id: sheet; onChosen: value => display.choose(screen, "scale", value) }
//     ... sheet.show("Scale", display.choices(screen, "scale"))
//
// A choice has value, text, detail (small, under it, or "") and current, and
// for an app its icon, by name. A
// tap or Enter on one closes the sheet and emits chosen; on the one in use
// it only closes.
pragma ComponentBehavior: Bound
import QtQuick
import MFruit

Sheet {
    id: sheet

    property var choices: []

    signal chosen(string value)

    function show(title, choices) {
        sheet.title = title;
        sheet.choices = choices;
        const current = Math.max(0, choices.findIndex(choice => choice.current));
        list.currentIndex = current;
        list.positionViewAtIndex(current, ListView.Contain);
        open();
        list.forceActiveFocus();
    }

    function choose(choice) {
        if (choice.current) {
            reject();
        } else {
            close();
            chosen(choice.value);
        }
    }

    cancelText: "Cancel"

    ListView {
        id: list
        objectName: "choiceList"

        anchors.fill: parent
        clip: true
        boundsBehavior: Flickable.StopAtBounds
        model: sheet.choices
        keyNavigationEnabled: true

        delegate: ListRow {
            id: row

            required property var modelData

            width: ListView.view.width
            text: modelData.text
            subtitle: modelData.detail
            iconSource: Icons.url(modelData.icon ?? "")
            // One without a picture of its own.
            glyph: modelData.icon !== undefined && iconSource.toString() === "" ? "grid" : ""
            accessory: ListRow.Checkmark
            checked: modelData.current
            focus: ListView.isCurrentItem
            Accessible.role: Accessible.RadioButton
            Accessible.checkable: true
            Accessible.checked: checked
            onClicked: sheet.choose(row.modelData)
            Keys.onReturnPressed: sheet.choose(row.modelData)
            Keys.onEnterPressed: sheet.choose(row.modelData)
        }
    }
}
