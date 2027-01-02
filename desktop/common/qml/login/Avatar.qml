// A person's round picture, or their initials when they have none: on the
// login screen, the lock screen and in Settings.
//
//     Avatar { width: 72; initials: "AL"; picture: Person.picture }
import QtQuick
import MFruit

Rectangle {
    id: avatar

    property string initials: ""
    // Round already (Settings makes it so), a PNG with clear corners.
    property url picture
    readonly property bool pictured: image.status === Image.Ready

    height: width
    radius: width / 2
    // Qt draws no gradient either on a rectangle whose colour is clear.
    color: pictured ? "transparent" : Theme.color.accent
    gradient: pictured ? null : colours

    Gradient {
        id: colours

        GradientStop { position: 0; color: Theme.color.orange }
        GradientStop { position: 1; color: Theme.color.accent }
    }

    Text {
        anchors.centerIn: parent
        visible: !avatar.pictured
        font.family: "Inter Display"
        font.pixelSize: Math.max(1, Math.round(avatar.width * 0.39))
        font.weight: Font.DemiBold
        color: "white"
        text: avatar.initials
    }

    Image {
        id: image

        anchors.fill: parent
        source: avatar.picture
        // Whatever its size says, no more is kept.
        sourceSize: Qt.size(256, 256)
        smooth: true
        mipmap: true
    }
}
