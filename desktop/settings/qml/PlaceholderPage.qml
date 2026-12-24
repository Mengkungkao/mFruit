// A page whose settings do not work yet: it lists them, so search can open
// the page at one of them, and says they come later.
pragma ComponentBehavior: Bound
import QtQuick
import MFruit

DetailPage {
    id: page

    GroupedList {
        width: parent.width
        header: "On this page"
        footer: "These settings are not ready yet: they come with a later version of mFruit OS."

        Repeater {
            model: page.info.items ?? []

            ListRow {
                required property var modelData

                objectName: "item-" + modelData.id
                text: modelData.title
                value: "Not yet"
                focusPolicy: Qt.NoFocus
                hoverEnabled: false
            }
        }
    }
}
