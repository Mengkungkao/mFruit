// The dock at the bottom of one screen: the pinned apps, then the other apps
// that have windows open, with a dot under each app that runs. A tap starts
// an app, or brings its window forward. It keeps maximised apps above it
// (its exclusive zone) and sits on the top layer, over them.
//
// The window is only as wide as the dock, so it takes no taps meant for the
// apps beside it.
pragma ComponentBehavior: Bound
import QtQuick
import MFruit
import MFruit.Shell

ShellWindow {
    id: root

    readonly property int screenWidth: Screen.width
    readonly property int screenHeight: Screen.height
    // Icons grow with the screen, from 32 to 56 pixels.
    readonly property int iconSize: Math.max(32, Math.min(56, Math.round(screenHeight * 0.07)))
    readonly property int padding: Math.round(iconSize * 0.22)
    readonly property int gap: Theme.space.xs
    // The whole dock, from the screen's bottom edge: what apps keep clear of.
    readonly property int dockHeight: pill.height + gap

    scope: "mfruit-shell-dock"
    title: "mfruit-shell dock"
    layer: ShellWindow.TopLayer
    edges: ShellWindow.BottomEdge
    exclusiveZone: dockHeight
    width: pill.width
    height: dockHeight

    Wallpaper {
        id: wallpaper

        width: root.screenWidth
        height: root.screenHeight
        visible: false
    }

    Loader {
        id: blur

        // Once the window draws, and not with the software renderer. The
        // Loader asks: GraphicsInfo is attached to items, not windows.
        active: GraphicsInfo.api !== GraphicsInfo.Unknown && GraphicsInfo.api !== GraphicsInfo.Software
        sourceComponent: BlurredBackdrop {
            source: wallpaper
        }
    }

    MaterialRect {
        id: pill

        // At least one icon wide: an empty dock (none of its apps is
        // installed, none has a window) is still a dock.
        width: Math.max(apps.width, root.iconSize) + 2 * root.padding
        height: root.iconSize + 2 * root.padding
        radius: Math.round(height * 0.32)
        material: Theme.material.thin
        backdrop: blur.item ? (blur.item as BlurredBackdrop).texture : null
        // Where the dock is on the screen: in the middle, at the bottom.
        backdropOffset: Qt.point((root.screenWidth - root.width) / 2, root.screenHeight - root.height)

        Row {
            id: apps

            x: root.padding
            y: root.padding
            spacing: root.padding

            Repeater {
                model: DockApps

                delegate: Row {
                    id: item

                    required property int index
                    required property string name
                    required property string iconName
                    required property bool running
                    required property bool active
                    required property bool launching
                    required property bool firstUnpinned

                    spacing: root.padding

                    // A divider between the pinned apps and the others.
                    Rectangle {
                        width: 1
                        height: Math.round(root.iconSize * 0.7)
                        anchors.verticalCenter: parent.verticalCenter
                        color: Theme.color.separator
                        visible: item.firstUnpinned && item.index > 0
                    }

                    AppIcon {
                        id: icon

                        size: root.iconSize
                        source: Icons.url(item.iconName)
                        color: Theme.color.gray
                        gradientColor: Qt.darker(Theme.color.gray, 1.2)

                        Accessible.name: item.name
                        Accessible.description: item.running ? qsTr("Running") : ""

                        onClicked: DockApps.activate(item.index)

                        // The dot of an app that runs: the app with focus in
                        // the accent colour. It pulses while the app starts.
                        Rectangle {
                            width: 4
                            height: 4
                            radius: 2
                            x: (icon.width - width) / 2
                            y: root.iconSize + (root.padding - height) / 2
                            color: item.active ? Theme.color.accent : Theme.color.label
                            visible: item.running || item.launching

                            SequentialAnimation on opacity {
                                running: item.launching
                                loops: Animation.Infinite
                                alwaysRunToEnd: true

                                NumberAnimation { to: 0.2; duration: 500; easing.type: Easing.InOutSine }
                                NumberAnimation { to: 1; duration: 500; easing.type: Easing.InOutSine }
                            }
                        }
                    }
                }
            }
        }
    }

    Component.onCompleted: console.info("mfruit-shell: dock on " + Screen.name)
}
