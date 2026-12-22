// The desktop's background on one screen: the wallpaper, under every app and
// under the status bar and the dock. The home screen will draw here.
import QtQuick
import MFruit

ShellWindow {
    id: root

    // Where the dock begins, from the bottom, to keep the hint above it.
    property int dockHeight: 0

    scope: "mfruit-shell-background"
    title: "mfruit-shell"
    layer: ShellWindow.BackgroundLayer
    edges: ShellWindow.TopEdge | ShellWindow.BottomEdge | ShellWindow.LeftEdge | ShellWindow.RightEdge
    exclusiveZone: -1
    color: Theme.color.background

    Wallpaper {
        anchors.fill: parent
    }

    Label {
        anchors.horizontalCenter: parent.horizontalCenter
        anchors.bottom: parent.bottom
        anchors.bottomMargin: root.dockHeight + Theme.space.lg
        textStyle: Theme.type.footnote
        color: Theme.color.secondaryLabel
        text: qsTr("mFruit OS \u2014 Super+Escape for Log Out")
    }
}
