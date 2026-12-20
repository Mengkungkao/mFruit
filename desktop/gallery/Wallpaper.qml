// A sample wallpaper for the materials: soft shapes in the mFruit OS colours.
import QtQuick

Rectangle {
    gradient: Gradient {
        orientation: Gradient.Horizontal

        GradientStop {
            position: 0
            color: "#ffb02e"
        }
        GradientStop {
            position: 0.5
            color: "#f08a24"
        }
        GradientStop {
            position: 1
            color: "#c2410c"
        }
    }

    Rectangle {
        x: parent.width * 0.08
        y: -parent.height * 0.25
        width: parent.height * 0.9
        height: width
        radius: width / 2
        color: "#fff4dc"
    }
    Rectangle {
        x: parent.width * 0.42
        y: parent.height * 0.35
        width: parent.height * 0.8
        height: width
        radius: width / 2
        color: "#2f9e8f"
    }
    Rectangle {
        x: parent.width * 0.7
        y: -parent.height * 0.1
        width: parent.height * 0.6
        height: width
        radius: width / 2
        color: "#7c3aed"
    }
    Rectangle {
        x: parent.width * 0.25
        y: parent.height * 0.6
        width: parent.width * 0.2
        height: parent.height * 0.25
        radius: height / 2
        rotation: -20
        color: "#fde047"
    }
}
