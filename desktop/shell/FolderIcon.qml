// A folder on the home screen: a see-through squircle with its first nine
// apps small inside, three by three. Its name is HomeCell's to write.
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
            columns: 3
            spacing: Math.round(root.size * 0.06)

            Repeater {
                id: icons

                model: root.apps.slice(0, 9)

                delegate: AppIcon {
                    required property var modelData

                    size: Math.round(root.size * 0.22)
                    enabled: false
                    source: Icons.url(modelData.iconName)
                    name: modelData.name ?? ""
                }
            }
        }
    }
}
