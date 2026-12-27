// A row that only tells something: a ListRow that nothing happens to when it
// is tapped. The keyboard still goes to it, so that it scrolls into view and
// screen readers read it.
//
//     InfoRow { text: "Memory"; value: "4 GB" }
import QtQuick
import MFruit

ListRow {
    down: false
    Accessible.role: Accessible.StaticText
    Accessible.name: value === "" ? text : text + ": " + value
}
