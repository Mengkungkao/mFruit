// Sound: where it plays and how loud, and which microphone records.
//
// It is all the sound server's (Sound), which keeps what is chosen here.
pragma ComponentBehavior: Bound
import QtQuick
import MFruit

DetailPage {
    id: page

    required property Sound sound
    // For tests.
    readonly property alias messageAlert: messageAlert

    // One of the outputs or inputs: a checkmark on the one in use.
    component DeviceChoice: ListRow {
        id: choice

        required property var model

        signal chosen(string device)

        text: model.name
        subtitle: model.detail
        accessory: ListRow.Checkmark
        checked: model.current
        Accessible.role: Accessible.RadioButton
        Accessible.checkable: true
        Accessible.checked: checked
        onClicked: chosen(model.device)
        Keys.onReturnPressed: chosen(model.device)
        Keys.onEnterPressed: chosen(model.device)
    }

    Connections {
        target: page.sound

        function onFailed(message: string) {
            messageAlert.message = message;
            messageAlert.open();
        }
    }

    GroupedList {
        objectName: "item-output"

        width: parent.width
        header: "Output"
        footer: page.sound.available ? ""
                : "The sound service is not running, so Settings cannot change the sound."

        Repeater {
            model: page.sound.outputs

            DeviceChoice {
                objectName: "output-" + model.name
                onChosen: device => page.sound.chooseOutput(device)
            }
        }
        ListRow {
            objectName: "noOutput"

            visible: page.sound.outputs.count === 0
            text: "No Speakers or Headphones"
            focusPolicy: Qt.NoFocus
            hoverEnabled: false
            enabled: false
        }
    }

    GroupedList {
        objectName: "item-volume"

        width: parent.width
        header: "Volume"

        SliderRow {
            sliderName: "volumeSlider"
            text: "Volume"
            // The keyboard starts here: the arrow keys change the volume.
            focus: true
            enabled: page.sound.hasOutput
            level: page.sound.volume
            onBack: page.back()
            onMoved: value => {
                // As in Control Centre: louder or quieter, but heard.
                if (page.sound.muted)
                    page.sound.setMuted(false);
                page.sound.setVolume(value);
            }
        }
        ListRow {
            objectName: "mute"

            text: "Mute"
            accessory: ListRow.Toggle
            enabled: page.sound.hasOutput
            onToggled: page.sound.setMuted(checked)

            // The server's word, after a tap as well.
            Binding on checked {
                value: page.sound.muted
            }
        }
    }

    GroupedList {
        objectName: "item-input"

        width: parent.width
        header: "Input"

        Repeater {
            model: page.sound.inputs

            DeviceChoice {
                objectName: "input-" + model.name
                onChosen: device => page.sound.chooseInput(device)
            }
        }
        ListRow {
            objectName: "noInput"

            visible: page.sound.inputs.count === 0
            text: "No Microphone"
            focusPolicy: Qt.NoFocus
            hoverEnabled: false
            enabled: false
        }
        SliderRow {
            sliderName: "inputSlider"
            visible: page.sound.hasInput
            text: "Input Volume"
            level: page.sound.inputVolume
            onBack: page.back()
            onMoved: value => page.sound.setInputVolume(value)
        }
        ListRow {
            objectName: "inputMute"

            visible: page.sound.hasInput
            text: "Mute"
            accessory: ListRow.Toggle
            Accessible.name: "Mute the Microphone"
            onToggled: page.sound.setInputMuted(checked)

            Binding on checked {
                value: page.sound.inputMuted
            }
        }
    }

    overlay: Alert {
        id: messageAlert
        objectName: "messageAlert"

        title: "Sound"
        buttons: [{ text: "OK", role: "default" }]
        onClicked: page.forceActiveFocus()
        Keys.onEscapePressed: choose(0)
    }
}
