// A folder on the home screen: a see-through squircle with its first apps
// inside, large enough to tell what they are: up to four, two by two, and one
// alone larger still. The rest show when it opens. Its name is HomeCell's to
// write.
pragma ComponentBehavior: Bound
import QtQuick
import MFruit
import MFruit.Shell

Item {
    id: root

    // The side of the squircle, in pixels: the size of an app's icon.
    property int size: 60
    // The folder's apps: {desktopId, name, iconName}.
    property var apps: []
    // How many of them show, and how large.
    readonly property int shown: Math.min(4, apps.length)
    readonly property int appSize: Math.round(size * (shown === 1 ? 0.64 : 0.375))
    // Whether its apps' icons have their pictures.
    readonly property bool loaded: {
        for (let i = 0; i < icons.count; i++) {
            const icon = icons.itemAt(i) as AppIcon;
            if (icon && icon.source.toString() !== "" && !icon.showsPicture)
                return false;
        }
        return true;
    }

    implicitWidth: size
    implicitHeight: size

    Item {
        id: icon

        x: (root.width - root.size) / 2
        width: root.size
        height: root.size

        Squircle {
            anchors.fill: parent
            color: Theme.color.secondaryFill
            borderColor: Theme.color.separator
            borderWidth: 1
        }

        Grid {
            anchors.centerIn: parent
            columns: root.shown === 1 ? 1 : 2
            spacing: Math.round(root.size * 0.06)

            Repeater {
                id: icons

                model: root.apps.slice(0, root.shown)

                delegate: AppIcon {
                    required property int index
                    required property var modelData

                    objectName: "app " + index
                    size: root.appSize
                    enabled: false
                    source: Icons.url(modelData.iconName)
                    name: modelData.name ?? ""
                }
            }
        }
    }
}
