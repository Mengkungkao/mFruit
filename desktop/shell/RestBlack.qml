// The black of Rest (RestCover), which fades in as the screens go to rest
// and out once somebody is back. The way back is short however long the way
// there was: each way has a time of its own.
import QtQuick
import MFruit

Rectangle {
    id: root

    required property bool dark
    // How long it takes to fade to black, in milliseconds.
    required property int fadeTime

    color: "#000000"
    opacity: 0

    // Not a Behavior, whose one duration would change with "dark" too: it
    // starts with the time of the other way.
    states: State {
        name: "dark"
        when: root.dark

        PropertyChanges {
            root.opacity: 1
        }
    }
    transitions: [
        Transition {
            to: "dark"

            NumberAnimation {
                property: "opacity"
                duration: root.fadeTime
                easing.type: Easing.InOutQuad
            }
        },
        Transition {
            from: "dark"

            NumberAnimation {
                property: "opacity"
                duration: Theme.motion.medium
                easing.type: Easing.InOutQuad
            }
        }
    ]
}
