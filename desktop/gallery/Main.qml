// mFruit Gallery: every design token and component of the MFruit module on
// one scrolling page, in light and dark. Run it with `mfruit-gallery`; the
// options are in README.md.
pragma ComponentBehavior: Bound
import QtQuick
import MFruit
import "tokens.js" as Tokens

Window {
    id: window

    readonly property var args: Tokens.parseOptions(Qt.application.arguments)
    property bool showFps: args.fps
    // The sections, in the order of the page: the tokens, then the components.
    readonly property var sectionList: [
        { name: "Colours", group: "Tokens" },
        { name: "Type", group: "Tokens" },
        { name: "Spacing", group: "Tokens" },
        { name: "Radii", group: "Tokens" },
        { name: "Materials", group: "Tokens" },
        { name: "Motion", group: "Tokens" },
        { name: "App icons", group: "Components" },
        { name: "Toggles", group: "Components" },
        { name: "Sliders", group: "Components" },
        { name: "Segmented controls", group: "Components" },
        { name: "Lists", group: "Components" },
        { name: "Sheets", group: "Components" },
        { name: "Alerts", group: "Components" },
        { name: "Search fields", group: "Components" },
        { name: "Banners", group: "Components" },
        { name: "Control Centre", group: "Components" }
    ]
    readonly property var sectionNames: sectionList.map(section => section.name)
    property int currentSection: 0

    // A section's name in file names and on the command line: "app-icons".
    function slug(name) {
        return name.toLowerCase().replace(/ /g, "-");
    }

    // Scroll first, then mark the section: a short last section cannot reach
    // the top, and the scroll alone would mark the section above it.
    function scrollToSection(index) {
        flick.contentY = Math.min(sections.itemAt(index).y, Math.max(0, flick.contentHeight - flick.height));
        currentSection = index;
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
        if (args.accent !== "")
            Theme.accent = args.accent;
        Theme.reduceMotion = args.reduceMotion;
        Theme.highContrast = args.contrast;
        Theme.textScale = args.textScale;
        if (args.section !== "") {
            const wanted = slug(args.section);
            const index = sectionNames.findIndex(name => slug(name) === wanted);
            if (index < 0)
                console.warn("mfruit-gallery: no section " + args.section);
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
            id: sidebarTitle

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
                text: "mFruit OS design tokens and components"
                width: parent.width
                wrapMode: Text.Wrap
                leftPadding: Theme.space.xs
                bottomPadding: Theme.space.sm
            }
        }

        ListView {
            id: sectionsList

            anchors.top: sidebarTitle.bottom
            anchors.bottom: settings.top
            anchors.bottomMargin: Theme.space.md
            x: Theme.space.md
            width: parent.width - 2 * Theme.space.md
            clip: true
            boundsBehavior: Flickable.StopAtBounds
            model: window.sectionList
            currentIndex: window.currentSection
            highlightFollowsCurrentItem: false
            section.property: "group"
            section.delegate: Label {
                required property string section

                width: ListView.view.width
                height: Theme.type.footnote.lineHeight + Theme.space.md
                verticalAlignment: Text.AlignBottom
                leftPadding: Theme.space.sm
                bottomPadding: Theme.space.xxs
                textStyle: Theme.type.footnote
                emphasized: true
                color: Theme.color.secondaryLabel
                text: section
            }
            onCurrentIndexChanged: positionViewAtIndex(currentIndex, ListView.Contain)

            delegate: Rectangle {
                id: row

                required property int index
                required property var modelData
                readonly property bool selected: window.currentSection === index

                width: ListView.view.width
                height: Theme.space.touchTarget
                radius: Theme.radius.control
                color: selected ? Theme.color.accent : (rowArea.pressed ? Theme.color.highlight : "transparent")

                Label {
                    anchors.fill: parent
                    anchors.leftMargin: Theme.space.sm
                    textStyle: Theme.type.body
                    emphasized: row.selected
                    color: row.selected ? Theme.color.accentLabel : Theme.color.label
                    elide: Text.ElideRight
                    text: row.modelData.name
                }
                MouseArea {
                    id: rowArea

                    anchors.fill: parent
                    onClicked: window.scrollToSection(row.index)
                }
            }
        }

        Column {
            id: settings

            anchors.bottom: parent.bottom
            anchors.bottomMargin: Theme.space.xl
            x: Theme.space.md
            width: parent.width - 2 * Theme.space.md
            spacing: Theme.space.sm

            SegmentedControl {
                id: schemePicker

                width: parent.width
                model: ["Light", "Dark"]
                onActivated: index => Theme.colorScheme = index === 1 ? Qt.ColorScheme.Dark : Qt.ColorScheme.Light

                Binding on currentIndex {
                    value: Theme.dark ? 1 : 0
                }
            }
            Item {
                width: parent.width
                height: Theme.space.touchTarget

                Label {
                    anchors.verticalCenter: parent.verticalCenter
                    textStyle: Theme.type.body
                    text: "Reduce Motion"
                }
                Toggle {
                    anchors.right: parent.right
                    anchors.verticalCenter: parent.verticalCenter
                    onToggled: Theme.reduceMotion = checked

                    Binding on checked {
                        value: Theme.reduceMotion
                    }
                }
            }
            Item {
                width: parent.width
                height: Theme.space.touchTarget

                Label {
                    anchors.verticalCenter: parent.verticalCenter
                    textStyle: Theme.type.body
                    text: "Increase Contrast"
                }
                Toggle {
                    anchors.right: parent.right
                    anchors.verticalCenter: parent.verticalCenter
                    onToggled: Theme.highContrast = checked

                    Binding on checked {
                        value: Theme.highContrast
                    }
                }
            }
            Item {
                width: parent.width
                height: Theme.space.touchTarget

                Label {
                    anchors.verticalCenter: parent.verticalCenter
                    textStyle: Theme.type.body
                    text: "Frame rate"
                }
                Toggle {
                    anchors.right: parent.right
                    anchors.verticalCenter: parent.verticalCenter
                    onToggled: window.showFps = checked

                    Binding on checked {
                        value: window.showFps
                    }
                }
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

                model: [coloursPage, typePage, spacingPage, radiiPage, materialsPage, motionPage,
                        appIconsPage, togglesPage, slidersPage, segmentedPage, listsPage, sheetsPage,
                        alertsPage, searchPage, bannersPage, controlCentrePage]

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
    Component {
        id: appIconsPage

        AppIconsSection {}
    }
    Component {
        id: togglesPage

        TogglesSection {}
    }
    Component {
        id: slidersPage

        SlidersSection {}
    }
    Component {
        id: segmentedPage

        SegmentedSection {}
    }
    Component {
        id: listsPage

        ListsSection {}
    }
    Component {
        id: sheetsPage

        SheetsSection {}
    }
    Component {
        id: alertsPage

        AlertsSection {}
    }
    Component {
        id: searchPage

        SearchSection {}
    }
    Component {
        id: bannersPage

        BannersSection {}
    }
    Component {
        id: controlCentrePage

        ControlCentreSection {}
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

    // The limit: the bench's two runs and a margin, or for --shots five
    // seconds for each picture, and never under 90 s.
    Timer {
        interval: window.args.bench > 0 ? (2 * (window.args.bench + 2) + 30) * 1000
                                         : Math.max(90, 5 * 2 * window.sectionNames.length) * 1000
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
