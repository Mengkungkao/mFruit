// Under the apps of the Updates page: the updates that are of no app in the
// list, such as mFruit OS's own and Debian's, and the packages that come along
// or have to go.
pragma ComponentBehavior: Bound
import QtQuick
import MFruit

Item {
    id: footer

    required property Store store
    readonly property SoftwareUpdates all: store.updates
    readonly property var others: store.otherUpdates
    // As many as fit at a glance; the rest after Show All.
    readonly property int glance: 8
    property bool showAll: false
    readonly property bool cut: !showAll && others.length > glance + 1

    // What is not updated here, and why.
    readonly property string note: {
        const notes = [];
        if (all.heldBack === 1)
            notes.push("1 more update waits for something that is not available yet.");
        else if (all.heldBack > 1)
            notes.push(all.heldBack + " more updates wait for something that is not available yet.");
        if (store.hasPiApps)
            notes.push("Apps from Pi-Apps are not updated here.");
        return notes.join(" ");
    }

    implicitHeight: column.height + (column.height > 0 ? Theme.space.lg : 0)

    Column {
        id: column

        x: Theme.space.xs
        y: Theme.space.lg
        width: parent.width - 2 * x
        spacing: Theme.space.md

        Label {
            width: parent.width
            visible: footer.others.length > 0
            textStyle: Theme.type.title3
            text: "mFruit OS and the System"
            elide: Text.ElideRight
            Accessible.role: Accessible.Heading
        }
        GroupedList {
            objectName: "otherUpdates"

            width: parent.width
            visible: footer.others.length > 0

            Repeater {
                model: footer.cut ? footer.others.slice(0, footer.glance) : footer.others

                InfoRow {
                    required property var modelData

                    objectName: "update-" + modelData.name
                    text: modelData.name
                    value: modelData.added ? "New" : ""
                    subtitle: modelData.summary === "" ? modelData.version : modelData.version + " \u00B7 "
                                                                             + modelData.summary
                }
            }
            ListRow {
                objectName: "showAllUpdates"

                visible: footer.cut
                text: "Show All " + footer.others.length
                accessory: ListRow.Chevron
                onClicked: footer.showAll = true
                Keys.onReturnPressed: click()
                Keys.onEnterPressed: click()
            }
        }
        GroupedList {
            objectName: "removals"

            width: parent.width
            visible: footer.all.removals.length > 0
            header: footer.all.installing ? "Being Removed" : "To Be Removed"
            footer: "These do not fit with the updates."

            Repeater {
                model: footer.all.removals

                InfoRow {
                    required property string modelData

                    objectName: "removal-" + modelData
                    text: modelData
                }
            }
        }
        Label {
            objectName: "updatesFootnote"

            width: parent.width
            visible: text !== ""
            textStyle: Theme.type.footnote
            color: Theme.color.secondaryLabel
            wrapMode: Text.Wrap
            text: footer.note
        }
    }
}
