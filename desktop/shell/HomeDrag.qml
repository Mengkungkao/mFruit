// An app dragged from the home screen, in front of the dock. The home screen
// is under the dock, so there the icon would be behind it: where it reaches
// the dock, this draws it instead, on the overlay layer over one whole screen,
// as large and at the same place as the home screen does.
//
// The window is there while an app is dragged, so that it is ready when the
// app comes to the dock. It takes no input: the press began on the home
// screen, which the compositor sends all the moves.
import QtQuick
import MFruit
import MFruit.Shell

ShellWindow {
    id: root

    required property HomeScreen home
    property bool drawn: false

    scope: "mfruit-shell-home-drag"
    title: "mfruit-shell home drag"
    layer: ShellWindow.OverlayLayer
    edges: ShellWindow.TopEdge | ShellWindow.BottomEdge | ShellWindow.LeftEdge | ShellWindow.RightEdge
    exclusiveZone: -1
    visible: home !== null && home.carriedApp !== null

    onVisibleChanged: {
        if (!visible)
            drawn = false;
    }
    onFrameSwapped: {
        if (visible)
            drawn = true;
    }

    Binding {
        target: root.home
        property: "carriedDrawn"
        value: root.drawn
        when: root.home !== null
    }

    Item {
        readonly property HomeCell app: root.home ? root.home.carriedApp : null

        x: root.home ? root.home.carriedAt.x : 0
        y: (root.home ? root.home.carriedAt.y : 0) + Theme.space.xxs
        width: root.home ? root.home.stepX : 0
        height: icon.height
        transformOrigin: Item.Top
        scale: 1.1
        visible: app !== null && root.home.carriedInFront

        AppIcon {
            id: icon

            width: parent.width
            enabled: false
            size: root.home ? root.home.iconSize : 48
            source: parent.app ? Icons.url(parent.app.iconName) : ""
            name: parent.app ? parent.app.name : ""
        }

        HomeLabel {
            y: icon.size + Theme.space.xxs
            width: parent.width
            backing: root.home ? root.home.backing : HomeLabel.Gradient
            text: parent.app ? parent.app.name : ""
        }
    }

    InputRegion {
        window: root
        active: false
    }
}
