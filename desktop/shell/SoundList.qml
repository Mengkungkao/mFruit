// The outputs or the microphones to choose from, with a tick on the one in
// use, for Control Centre and the status bar's Sound menu. The names are
// those of Settings' Sound page: devices is Volume.outputs or Volume.inputs.
// A tap on another one asks for it (chosen); the tick follows the source.
pragma ComponentBehavior: Bound
import QtQuick
import MFruit

Column {
    id: list

    required property var devices
    // What the rows are called: "output" gives "output-JBL Flip 5".
    required property string kind
    // The text when there is nothing to choose.
    property string noneText: ""
    readonly property alias count: rows.count

    signal chosen(string device)

    // The row of the one in use, or null.
    function currentRow(): Item {
        for (let i = 0; i < rows.count; ++i) {
            const row = rows.itemAt(i) as ListRow;
            if (row !== null && row.checked)
                return row;
        }
        return null;
    }

    Repeater {
        id: rows

        model: list.devices

        ListRow {
            id: row

            required property string device
            required property string name
            required property string detail
            required property bool current

            function choose() {
                if (!current)
                    list.chosen(device);
            }

            objectName: list.kind + "-" + name
            width: list.width
            text: name
            subtitle: detail
            accessory: ListRow.Checkmark
            checked: current
            Accessible.role: Accessible.RadioButton
            Accessible.checkable: true
            Accessible.checked: checked
            onClicked: choose()
            Keys.onReturnPressed: choose()
            Keys.onEnterPressed: choose()
        }
    }
    Label {
        objectName: "none"
        width: list.width
        height: Theme.space.touchTarget
        leftPadding: Theme.space.md
        verticalAlignment: Text.AlignVCenter
        visible: rows.count === 0
        textStyle: Theme.type.subheadline
        color: Theme.color.secondaryLabel
        text: list.noneText
    }
}
