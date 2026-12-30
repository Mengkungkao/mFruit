// What is in the sheet about one app or service: what it is, how long it has
// run, what it takes, its processes, and Quit and Force Quit for the person's
// own apps.
pragma ComponentBehavior: Bound
import QtQuick
import MFruit

FocusScope {
    id: details

    required property Chosen chosen

    signal quitClicked()
    signal forceQuitClicked()

    Item {
        id: head

        x: Theme.space.lg
        y: Theme.space.xs
        width: parent.width - 2 * x
        height: Math.max(64, about.implicitHeight + Theme.space.xs)

        AppIcon {
            id: icon

            objectName: "detailsIcon"
            anchors.verticalCenter: parent.verticalCenter
            size: 56
            source: details.chosen.icon === "" ? "" : Icons.url(details.chosen.icon)
            shaped: true
            glyph: source.toString() === "" ? details.chosen.glyph : ""
            name: glyph === "" ? details.chosen.name : ""
            color: Theme.color.gray
            enabled: false
        }
        Column {
            id: about

            anchors.left: icon.right
            anchors.leftMargin: Theme.space.sm
            anchors.right: parent.right
            anchors.verticalCenter: parent.verticalCenter

            Label {
                objectName: "detailsWho"
                width: parent.width
                textStyle: Theme.type.headline
                elide: Text.ElideRight
                text: "Opened by " + (details.chosen.who === "You" ? "you" : details.chosen.who === "System" ? "the system"
                                                                                                            : details.chosen.who)
            }
            Label {
                objectName: "detailsRunning"
                width: parent.width
                textStyle: Theme.type.footnote
                color: Theme.color.secondaryLabel
                elide: Text.ElideRight
                text: "Running for " + details.chosen.runningText.toLowerCase()
            }
            Label {
                objectName: "detailsAbout"
                width: parent.width
                visible: text !== ""
                textStyle: Theme.type.footnote
                color: Theme.color.secondaryLabel
                elide: Text.ElideRight
                text: details.chosen.about
            }
        }
    }

    Rectangle {
        id: card

        anchors.top: head.bottom
        anchors.topMargin: Theme.space.xs
        anchors.bottom: foot.top
        anchors.bottomMargin: Theme.space.sm
        x: Theme.space.lg
        width: parent.width - 2 * x
        radius: Theme.radius.card
        color: Theme.color.quaternaryFill

        Item {
            id: total

            width: parent.width
            height: 36 * Theme.textScale

            Label {
                x: Theme.space.sm
                anchors.verticalCenter: parent.verticalCenter
                textStyle: Theme.type.footnote
                emphasized: true
                text: details.chosen.processes.count === 1 ? "1 process" : details.chosen.processes.count + " processes"
            }
            Label {
                objectName: "detailsCpu"
                anchors.right: detailsMemory.left
                anchors.verticalCenter: parent.verticalCenter
                width: 72 * Theme.textScale
                horizontalAlignment: Text.AlignRight
                textStyle: Theme.type.footnote
                emphasized: true
                text: details.chosen.cpuText
            }
            Label {
                id: detailsMemory

                objectName: "detailsMemory"
                anchors.right: parent.right
                anchors.rightMargin: Theme.space.sm
                anchors.verticalCenter: parent.verticalCenter
                width: 80 * Theme.textScale
                horizontalAlignment: Text.AlignRight
                textStyle: Theme.type.footnote
                emphasized: true
                text: details.chosen.memoryText
            }
            Rectangle {
                y: parent.height - 1
                width: parent.width
                height: 1
                color: Theme.color.separator
            }
        }

        ListView {
            objectName: "detailsProcesses"
            anchors.top: total.bottom
            anchors.bottom: parent.bottom
            width: parent.width
            clip: true
            boundsBehavior: Flickable.StopAtBounds
            topMargin: Theme.space.xxs
            bottomMargin: Theme.space.xxs
            model: details.chosen.processes

            delegate: Item {
                id: line

                required property string name
                required property int pid
                required property string cpuText
                required property string memoryText

                width: ListView.view.width
                height: 28 * Theme.textScale

                Label {
                    x: Theme.space.sm
                    width: cpu.x - x - Theme.space.xs
                    anchors.verticalCenter: parent.verticalCenter
                    textStyle: Theme.type.footnote
                    elide: Text.ElideRight
                    text: line.name + "  \u00b7  " + line.pid
                }
                Label {
                    id: cpu

                    anchors.right: memory.left
                    anchors.verticalCenter: parent.verticalCenter
                    width: 72 * Theme.textScale
                    horizontalAlignment: Text.AlignRight
                    textStyle: Theme.type.footnote
                    color: Theme.color.secondaryLabel
                    text: line.cpuText
                }
                Label {
                    id: memory

                    anchors.right: parent.right
                    anchors.rightMargin: Theme.space.sm
                    anchors.verticalCenter: parent.verticalCenter
                    width: 80 * Theme.textScale
                    horizontalAlignment: Text.AlignRight
                    textStyle: Theme.type.footnote
                    color: Theme.color.secondaryLabel
                    text: line.memoryText
                }
            }
        }
    }

    Column {
        id: foot

        x: Theme.space.lg
        anchors.bottom: parent.bottom
        anchors.bottomMargin: Theme.space.lg
        width: parent.width - 2 * x
        spacing: Theme.space.sm

        Label {
            objectName: "detailsNote"
            width: parent.width
            visible: text !== ""
            horizontalAlignment: Text.AlignHCenter
            wrapMode: Text.Wrap
            textStyle: Theme.type.footnote
            color: Theme.color.secondaryLabel
            text: details.chosen.whyNot !== "" ? details.chosen.whyNot
                  : details.chosen.asked && details.chosen.hasWindow
                    ? details.chosen.name + " was asked to quit. It may have a question for you in its window."
                    : details.chosen.asked ? details.chosen.name + " was told to quit." : ""
        }
        Row {
            anchors.horizontalCenter: parent.horizontalCenter
            visible: details.chosen.canQuit
            spacing: Theme.space.sm

            PillButton {
                objectName: "quit"
                text: "Quit"
                focus: true
                onClicked: details.quitClicked()
            }
            PillButton {
                objectName: "forceQuit"
                text: "Force Quit\u2026"
                danger: true
                onClicked: details.forceQuitClicked()
            }
        }
    }
}
