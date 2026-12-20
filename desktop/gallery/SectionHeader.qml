// The title of a Gallery section and a line about it.
import QtQuick
import MFruit

Column {
    property alias title: titleLabel.text
    property alias subtitle: subtitleLabel.text

    spacing: Theme.space.xxs

    Label {
        id: titleLabel

        textStyle: Theme.type.title1
    }
    Label {
        id: subtitleLabel

        width: parent.width
        textStyle: Theme.type.subheadline
        color: Theme.color.secondaryLabel
        wrapMode: Text.WordWrap
    }
}
