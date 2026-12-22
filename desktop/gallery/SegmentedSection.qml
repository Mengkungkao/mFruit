// SegmentedControl: two, three and four segments, and disabled.
import QtQuick
import MFruit

Column {
    spacing: Theme.space.xl

    SectionHeader {
        width: parent.width
        title: "Segmented controls"
        subtitle: "SegmentedControl: one choice of a few, on a thumb that springs to it. Tap, or the left and right arrow keys."
    }

    Flow {
        width: parent.width
        spacing: Theme.space.xl

        Caption {
            text: "Two segments"

            SegmentedControl {
                width: 200
                model: ["List", "Grid"]
            }
        }
        Caption {
            text: "Three: " + ["day", "week", "month"][three.currentIndex] + " chosen"

            SegmentedControl {
                id: three

                width: 300
                model: ["Day", "Week", "Month"]
                currentIndex: 1
            }
        }
        Caption {
            text: "Four"

            SegmentedControl {
                width: 400
                model: ["All", "Apps", "Files", "Settings"]
                currentIndex: 3
            }
        }
        Caption {
            text: "Disabled"

            SegmentedControl {
                width: 200
                model: ["On", "Off"]
                enabled: false
            }
        }
    }
}
