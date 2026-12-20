// mFruit Gallery: every design token of the MFruit module on one scrolling
// page, in light and dark. Run it with `mfruit-gallery`; the options are in
// README.md.
pragma ComponentBehavior: Bound
import QtQuick
import MFruit
import "tokens.js" as Tokens

Window {
    id: window

    readonly property var args: Tokens.parseOptions(Qt.application.arguments)
    property bool showFps: args.fps
    readonly property var sectionNames: ["Colours", "Type", "Spacing", "Radii", "Materials", "Motion"]
    property int currentSection: 0

    function scrollToSection(index) {
        currentSection = index;
        flick.contentY = Math.min(sections.itemAt(index).y, Math.max(0, flick.contentHeight - flick.height));
    }

    width: 1280
    height: 800
    minimumWidth: 900
    minimumHeight: 600
    visible: true
    title: "mFruit Gallery"
    color: Theme.color.groupedBackground

    // Run by a script (--tokens, --shots, --bench): it has to end, also
    // when something failed, so the script does not wait for ever.
    readonly property bool automated: args.tokens || args.shots !== "" || args.bench > 0

    function setUp() {
        if (args.scheme === "light")
            Theme.colorScheme = Qt.ColorScheme.Light;
        else if (args.scheme === "dark")
            Theme.colorScheme = Qt.ColorScheme.Dark;
        Theme.reduceMotion = args.reduceMotion;
        if (args.section !== "") {
            const index = sectionNames.findIndex(name => name.toLowerCase() === args.section.toLowerCase());
            if (index >= 0)
                Qt.callLater(scrollToSection, index);
        }
        if (args.tokens) {
            console.info("TOKENS " + JSON.stringify(tokenDump.dump()));
            // Later: an exit before the event loop runs is lost.
            Qt.callLater(Qt.exit, 0);
        }
    }

    Component.onCompleted: {
        Qt.application.name = "mfruit-gallery";
        try {
            setUp();
        } catch (error) {
            console.error("mfruit-gallery: " + error);
            if (automated)
                Qt.callLater(Qt.exit, 1);
        }
    }

    onFrameSwapped: stats.frame()

    FrameStats {
        id: stats
    }

    TokenDump {
        id: tokenDump
    }

    // The window's colour is not in pictures taken with grabToImage.
    Rectangle {
        anchors.fill: parent
        color: Theme.color.groupedBackground
    }

    // The sidebar, as in a settings app: the sections, and the switches.
    Rectangle {
        id: sidebar

        width: 248
        height: parent.height
        color: Theme.color.secondaryBackground

        Column {
            x: Theme.space.md
            y: Theme.space.xl
            width: parent.width - 2 * Theme.space.md
            spacing: Theme.space.xxs

            Label {
                textStyle: Theme.type.largeTitle
                text: "Gallery"
                leftPadding: Theme.space.xs
            }
            Label {
                textStyle: Theme.type.footnote
                color: Theme.color.secondaryLabel
                text: "mFruit OS design tokens"
                leftPadding: Theme.space.xs
                bottomPadding: Theme.space.md
            }

            Repeater {
                model: window.sectionNames

                Rectangle {
                    id: row

                    required property int index
                    required property string modelData
                    readonly property bool selected: window.currentSection === index

                    width: parent.width
                    height: Theme.space.touchTarget
                    radius: Theme.radius.control
                    color: selected ? Theme.color.accent : (rowArea.pressed ? Theme.color.highlight : "transparent")

                    Label {
                        anchors.fill: parent
                        anchors.leftMargin: Theme.space.sm
                        textStyle: Theme.type.body
                        emphasized: row.selected
                        color: row.selected ? Theme.color.accentLabel : Theme.color.label
                        text: row.modelData
                    }
                    MouseArea {
                        id: rowArea

                        anchors.fill: parent
                        onClicked: window.scrollToSection(row.index)
                    }
                }
            }
        }

        Column {
            anchors.bottom: parent.bottom
            anchors.bottomMargin: Theme.space.xl
            x: Theme.space.md
            width: parent.width - 2 * Theme.space.md
            spacing: Theme.space.sm

            SchemePicker {
                width: parent.width
            }
            SettingRow {
                width: parent.width
                text: "Reduce Motion"
                checked: Theme.reduceMotion
                onToggled: Theme.reduceMotion = !Theme.reduceMotion
            }
            SettingRow {
                width: parent.width
                text: "Frame rate"
                checked: window.showFps
                onToggled: window.showFps = !window.showFps
            }
        }

        Rectangle {
            anchors.right: parent.right
            width: 1
            height: parent.height
            color: Theme.color.separator
        }
    }

    Flickable {
        id: flick

        anchors.left: sidebar.right
        anchors.right: parent.right
        height: parent.height
        contentHeight: sections.height + 2 * Theme.space.xxl
        clip: true
        boundsBehavior: Flickable.StopAtBounds
        maximumFlickVelocity: 4000

        onContentYChanged: {
            if (bench.running)
                return;
            for (let i = sections.count - 1; i >= 0; i--) {
                if (sections.itemAt(i).y <= contentY + height / 3) {
                    window.currentSection = i;
                    break;
                }
            }
        }

        Column {
            id: sections

            readonly property int count: sectionRepeater.count

            function itemAt(index) {
                return sectionRepeater.itemAt(index);
            }

            x: Theme.space.xxl
            y: Theme.space.xxl
            width: flick.width - 2 * Theme.space.xxl
            spacing: Theme.space.xxxl

            Repeater {
                id: sectionRepeater

                model: [coloursPage, typePage, spacingPage, radiiPage, materialsPage, motionPage]

                Loader {
                    id: loader

                    required property var modelData
                    // Only the sections near the screen are drawn. The
                    // Loader itself stays visible: a Column leaves out
                    // invisible items, and the sections below would move up.
                    readonly property bool onScreen: y + height > flick.contentY - flick.height
                                                     && y < flick.contentY + 2 * flick.height

                    width: sections.width
                    sourceComponent: modelData

                    Binding {
                        target: loader.item
                        property: "visible"
                        value: loader.onScreen
                    }
                }
            }
        }
    }

    Component {
        id: coloursPage

        ColoursSection {}
    }
    Component {
        id: typePage

        TypeSection {}
    }
    Component {
        id: spacingPage

        SpacingSection {}
    }
    Component {
        id: radiiPage

        RadiiSection {}
    }
    Component {
        id: materialsPage

        MaterialsSection {}
    }
    Component {
        id: motionPage

        MotionSection {
            active: visible && !shots.running
        }
    }

    // The frame rate, top right, when asked for.
    Rectangle {
        anchors.right: parent.right
        anchors.top: parent.top
        anchors.margins: Theme.space.md
        width: fpsLabel.implicitWidth + 2 * Theme.space.sm
        height: 28
        radius: Theme.radius.pill
        color: Theme.color.tertiaryFill
        visible: window.showFps || bench.running

        Label {
            id: fpsLabel

            anchors.centerIn: parent
            textStyle: Theme.type.footnote
            emphasized: true
            text: stats.fps > 0 ? stats.fps.toFixed(0) + " fps" : "idle"
        }
    }

    Timer {
        interval: window.args.bench > 0 ? (2 * (window.args.bench + 2) + 30) * 1000 : 90000
        running: window.automated
        onTriggered: {
            console.error("mfruit-gallery: gave up after " + interval / 1000 + " s");
            Qt.exit(2);
        }
    }

    // --bench SECONDS: scroll the whole page up and down, first in light and
    // then in dark, and print the frame rate of each.
    Bench {
        id: bench

        flick: flick
        stats: stats
        seconds: window.args.bench
    }

    // --shots DIR: save a picture of every section in light and in dark.
    Shots {
        id: shots

        window: window
        directory: window.args.shots
    }
}
