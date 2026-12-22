// mfruit-shell, for now a placeholder: the desktop's background on every
// screen (ShellWindow, a layer-shell surface under every app). The status
// bar, the dock and the home screen take its place in later work.
pragma ComponentBehavior: Bound
import QtQuick
import MFruit

QtObject {
    id: shell

    // One background per screen, made and removed as screens come and go.
    property Instantiator backgrounds: Instantiator {
        model: Application.screens

        delegate: ShellWindow {
            id: background

            required property var modelData

            screen: modelData
            scope: "mfruit-shell-background"
            title: "mfruit-shell"
            visible: true

            Component.onCompleted: console.info("mfruit-shell: background on " + modelData.name)

            Rectangle {
                anchors.fill: parent
                gradient: Gradient {
                    GradientStop { position: 0; color: Theme.color.secondaryBackground }
                    GradientStop {
                        position: 1
                        color: Qt.tint(Theme.color.secondaryBackground,
                                       Qt.rgba(Theme.color.accent.r, Theme.color.accent.g, Theme.color.accent.b, 0.35))
                    }
                }
            }

            Column {
                anchors.centerIn: parent
                spacing: Theme.space.xs

                Text {
                    anchors.horizontalCenter: parent.horizontalCenter
                    font.family: Theme.type.largeTitle.font.family
                    font.pixelSize: Math.round(Math.min(background.width, background.height) * 0.1)
                    font.weight: Font.Bold
                    color: Theme.color.label
                    text: Qt.formatTime(shell.now, Qt.locale().timeFormat(Locale.ShortFormat).replace(/[:.]ss?/, ""))
                }
                Label {
                    anchors.horizontalCenter: parent.horizontalCenter
                    textStyle: Theme.type.title3
                    color: Theme.color.secondaryLabel
                    text: shell.now.toLocaleDateString(Qt.locale(), "dddd d MMMM")
                }
            }

            Label {
                anchors.horizontalCenter: parent.horizontalCenter
                anchors.bottom: parent.bottom
                anchors.bottomMargin: Theme.space.xl
                textStyle: Theme.type.footnote
                color: Theme.color.secondaryLabel
                text: qsTr("mFruit OS \u2014 Super+Escape for Log Out")
            }
        }
    }

    // The time, kept to the minute by a timer that wakes once a minute.
    property date now: new Date()

    property Timer tick: Timer {
        interval: (60 - shell.now.getSeconds()) * 1000 - shell.now.getMilliseconds() + 50
        running: true
        repeat: true
        onTriggered: shell.now = new Date()
    }
}
