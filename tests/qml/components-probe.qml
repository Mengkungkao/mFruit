// Drives every component of the MFruit module through its API and prints
// what it saw as one line of JSON, for tests/test_theme.py:
//
//     PROBE {"squircle":{...},"toggle":{...},...}
//
// Most steps run with Reduce Motion on, so a spring lands at once and the
// positions can be compared exactly; the toggle and the sheet also run once
// with it off, to see them move through the frames in between.
import QtQuick
import MFruit

Window {
    id: probe

    property var results: ({})
    property int step: 0
    property var steps: []
    // Counts of the signals the components emitted.
    property var signalCounts: ({})

    function count(name) {
        signalCounts[name] = (signalCounts[name] || 0) + 1;
    }

    function find(item, name) {
        if (!item)
            return null;
        if (item.objectName === name)
            return item;
        for (let i = 0; i < item.children.length; i++) {
            const found = find(item.children[i], name);
            if (found)
                return found;
        }
        return null;
    }

    function countItems(item) {
        let n = 1;
        for (let i = 0; i < item.children.length; i++)
            n += countItems(item.children[i]);
        return n;
    }

    function record(key, value) {
        results[key] = value;
    }

    function next() {
        if (step >= steps.length) {
            results.signals = signalCounts;
            console.info("PROBE " + JSON.stringify(results));
            Qt.callLater(Qt.exit, 0);
            return;
        }
        const current = steps[step];
        step++;
        const wait = current();
        wait > 0 ? pause.restart() : Qt.callLater(next);
        pause.interval = Math.max(1, wait || 1);
    }

    width: 800
    height: 700
    visible: true

    Component.onCompleted: {
        Theme.reduceMotion = true;
        steps = [
            // Squircle: the outline, and a radius too large for the size.
            () => {
                record("squircle", {
                    radius: square.radius,
                    points: square.points.map(p => [p.x, p.y]),
                    pill: pill.points.map(p => [p.x, p.y]),
                    shared: square.points === twin.points,
                    other: square.points !== pill.points
                });
                record("glyphs", {
                    names: glyph.names,
                    drawn: glyph.names.filter(n => glyph.paths[n].stroke !== "" || glyph.paths[n].fill !== "")
                });
                // From one that is not there to one that is, and from none.
                glyph.name = "nosuch";
                glyph.name = "wifi1";
                glyph.name = "";
                glyph.name = "wifi2";
                glyph.name = "nosuch";
                return 0;
            },
            // Toggle with Reduce Motion: the knob lands at once.
            () => {
                toggle.toggle();
                return 50;
            },
            () => {
                const knob = find(toggle, "knob");
                record("toggle", { checked: toggle.checked, knobX: knob.x, width: toggle.width });
                Theme.reduceMotion = false;
                knobWatch.watching = true;
                toggle.toggle();
                return 800;
            },
            () => {
                knobWatch.watching = false;
                Theme.reduceMotion = true;
                const knob = find(toggle, "knob");
                results.toggle.between = knobWatch.between;
                results.toggle.backX = knob.x;
                results.toggle.backChecked = toggle.checked;
                return 0;
            },
            // Slider: steps, clamping, the fill.
            () => {
                slider.increase();
                const afterIncrease = slider.value;
                slider.value = 150;
                const high = slider.value;
                slider.value = -5;
                const low = slider.value;
                slider.value = 50;
                vertical.value = 0.25;
                record("slider", { afterIncrease: afterIncrease, high: high, low: low });
                return 50;
            },
            () => {
                const groove = find(slider, "groove");
                const fill = find(slider, "fill");
                const vGroove = find(vertical, "groove");
                const vFill = find(vertical, "fill");
                Object.assign(results.slider, {
                    fillWidth: fill.width, grooveWidth: groove.width,
                    vFillHeight: vFill.height, vFillY: vFill.y, vGrooveHeight: vGroove.height
                });
                return 0;
            },
            // SegmentedControl: select, the thumb, and what does not activate.
            () => {
                segmented.select(2);
                segmented.select(2);
                segmented.select(5);
                return 50;
            },
            () => {
                const thumb = find(segmented, "thumb");
                const afterSelect = { index: segmented.currentIndex, thumbX: thumb.x, segmentWidth: segmented.segmentWidth };
                segmented.currentIndex = 0;
                record("segmented", { afterSelect: afterSelect, indexFromCode: segmented.currentIndex });
                return 0;
            },
            // GroupedList and ListRow.
            () => {
                const rows = [rowA, rowB, rowC];
                rowToggle.toggle();
                record("list", {
                    listWidth: list.width,
                    rowWidths: rows.map(r => r.width),
                    first: rows.map(r => r.first),
                    last: rows.map(r => r.last),
                    separators: rows.map(r => find(r, "separator").visible),
                    rowToggleCheckable: rowToggle.checkable,
                    rowToggleChecked: rowToggle.checked,
                    innerToggleChecked: find(rowToggle, "toggle").checked,
                    checkmarkShown: find(rowCheck, "checkmark").visible,
                    checkmarkHidden: find(rowUnchecked, "checkmark").visible,
                    chevronRowCheckable: rowA.checkable
                });
                return 0;
            },
            // SearchField: the placeholder and the clear button.
            () => {
                const empty = { placeholder: find(field, "placeholder").visible, clear: find(field, "clearButton").visible };
                field.text = "abc";
                const typed = { placeholder: find(field, "placeholder").visible, clear: find(field, "clearButton").visible };
                field.clear();
                record("search", { empty: empty, typed: typed, cleared: field.text });
                return 0;
            },
            // Alert: open, the layout, choose by role.
            () => {
                alert.open();
                record("alert", {
                    opened: alert.opened, visible: alert.visible,
                    sideBySide: alert.panel.sideBySide, cancelIndex: alert.cancelIndex, defaultIndex: alert.defaultIndex,
                    threeSideBySide: alertThree.sideBySide,
                    threeHeightOver: alertThree.implicitHeight - 3 * alertThree.buttonHeight,
                    oneHeightOver: alertOne.implicitHeight - alertOne.buttonHeight
                });
                // The keyboard along its buttons, and round again.
                results.alert.steps = [1, 1, 1, -1].map(step => { alert.move(step); return alert.current; });
                alert.choose(alert.cancelIndex);
                results.alert.afterChoose = alert.opened;
                return 450;
            },
            () => {
                results.alert.visibleAfterFade = alert.visible;
                return 0;
            },
            // Sheet with Reduce Motion: in place at once, fades out.
            () => {
                sheet.open();
                return 50;
            },
            () => {
                record("sheet", { y: sheet.panel.y, height: sheet.panel.height, parentHeight: sheetHost.height, visible: sheet.visible });
                sheet.reject();
                return 450;
            },
            () => {
                results.sheet.visibleAfterReject = sheet.visible;
                results.sheet.opacityAfterReject = sheet.panel.opacity;
                // And with motion: it slides.
                Theme.reduceMotion = false;
                sheetWatch.watching = true;
                sheet.open();
                return 1500;
            },
            () => {
                sheetWatch.watching = false;
                results.sheet.slideBetween = sheetWatch.between;
                results.sheet.slideEnd = sheet.panel.y;
                Theme.reduceMotion = true;
                sheet.close();
                return 50;
            },
            // NotificationBanner: shown, then away after its timeout; with
            // no timeout, it stays.
            () => {
                banner.show();
                keptBanner.show();
                return 50;
            },
            () => {
                record("banner", { shown: banner.shown, cardX: banner.card.x });
                return 400;
            },
            () => {
                results.banner.shownAfterTimeout = banner.shown;
                results.banner.keptAfterTimeout = keptBanner.shown;
                keptBanner.dismiss();
                const last = probe.find(actionsBanner, "action1");
                results.banner.buttonsBottom = last.mapToItem(actionsBanner.card, 0, last.height).y;
                results.banner.buttonsCardHeight = actionsBanner.card.height;
                return 400;
            },
            // And without Reduce Motion: it slides.
            () => {
                Theme.reduceMotion = false;
                return 1000;
            },
            () => {
                results.banner.slideFrom = keptBanner.card.x;
                bannerWatch.watching = true;
                keptBanner.show();
                return 1500;
            },
            () => {
                bannerWatch.watching = false;
                results.banner.slideBetween = bannerWatch.between;
                results.banner.slideLeast = bannerWatch.least;
                results.banner.slideEnd = keptBanner.card.x;
                Theme.reduceMotion = true;
                return 0;
            },
            // ControlCentreTile: the level and the switch.
            () => {
                level.setValue(1.5);
                level.setValue(1);
                const full = { value: level.value, height: find(level, "level").height, tileHeight: level.height };
                level.setValue(0.5);
                button.toggle();
                const area = find(level, "glyphArea");
                // What a screen reader can do with them.
                level.Accessible.increaseAction();
                const louder = level.value;
                level.Accessible.decreaseAction();
                level.Accessible.toggleAction();
                const pressed = [wide.checked];
                wide.Accessible.toggleAction();
                pressed.push(wide.checked);
                wide.Accessible.pressAction();
                pressed.push(wide.checked);
                const reader = { louder: louder, after: level.value, pressed: pressed,
                                 checkable: [button.Accessible.checkable, level.Accessible.checkable] };
                level.glyphTapped();
                record("tile", {
                    reader: reader, full: full, half: find(level, "level").height, checked: button.checked,
                    sizes: [button.width, button.height, wide.width, wide.height, level.width, level.height],
                    glyphArea: [area.x, area.y, area.width, area.height], dragging: level.dragging
                });
                return 0;
            },
            // ActivityIndicator: a step at a time, and none when it is hidden.
            () => {
                ringWatch.angles = [];
                spinner.visible = true;
                return 700;
            },
            () => {
                spinner.visible = false;
                const angles = ringWatch.angles;
                ringWatch.angles = [];
                record("spinner", { angles: angles });
                return 300;
            },
            () => {
                results.spinner.hidden = ringWatch.angles;
                return 0;
            },
            // AppIcon: the badge and the label.
            () => {
                record("appIcon", {
                    badgeHidden: find(plainIcon, "badge") === null,
                    badgeShown: find(badgedIcon, "badge").visible,
                    plainItems: countItems(plainIcon),
                    plainHeight: plainIcon.implicitHeight,
                    labelledHeight: badgedIcon.implicitHeight
                });
                return 0;
            }
        ];
        Qt.callLater(next);
    }

    Timer {
        id: pause

        onTriggered: probe.next()
    }

    Squircle {
        id: square

        width: 120
        height: 120
    }
    Squircle {
        id: twin

        width: 120
        height: 120
    }
    Squircle {
        id: pill

        width: 44
        height: 44
        radius: Theme.radius.pill
    }
    Glyph {
        id: glyph
    }

    Toggle {
        id: toggle

        y: 130
        onToggled: probe.count("toggle")
    }
    QtObject {
        id: knobWatch

        property bool watching: false
        property int between: 0
        readonly property real x: probe.find(toggle, "knob").x

        onXChanged: {
            if (watching && x > 2.5 && x < 21.5)
                between++;
        }
    }

    Slider {
        id: slider

        y: 170
        width: 300
        from: 0
        to: 100
        stepSize: 10
        value: 35
        onMoved: probe.count("sliderMoved")
    }
    Slider {
        id: vertical

        x: 320
        y: 170
        height: 200
        orientation: Qt.Vertical
    }

    SegmentedControl {
        id: segmented

        y: 220
        width: 300
        model: ["One", "Two", "Three"]
        onActivated: probe.count("segmented")
    }

    GroupedList {
        id: list

        x: 400
        width: 360
        footer: "A note."

        ListRow {
            id: rowA

            text: "Chevron"
            accessory: ListRow.Chevron
        }
        ListRow {
            id: rowB

            text: "Middle"
        }
        ListRow {
            id: rowC

            text: "Last"
        }
    }
    GroupedList {
        x: 400
        y: 200
        width: 360

        ListRow {
            id: rowToggle

            text: "Toggle"
            accessory: ListRow.Toggle
            onToggled: probe.count("rowToggled")
        }
        ListRow {
            id: rowCheck

            text: "Checked"
            accessory: ListRow.Checkmark
            checked: true
        }
        ListRow {
            id: rowUnchecked

            text: "Unchecked"
            accessory: ListRow.Checkmark
        }
    }

    SearchField {
        id: field

        y: 270
    }

    Item {
        id: alertHost

        y: 320
        width: 360
        height: 300

        Alert {
            id: alert

            buttons: [{ text: "Cancel", role: "cancel" }, { text: "Delete", role: "destructive" }]
            onClicked: index => probe.count("alert" + index)
        }
    }
    AlertPanel {
        id: alertThree

        visible: false
        buttons: ["A", "B", "C"]
    }
    AlertPanel {
        id: alertOne

        visible: false
        buttons: ["OK"]
    }

    Item {
        id: sheetHost

        x: 400
        y: 320
        width: 360
        height: 360

        Sheet {
            id: sheet

            detent: 0.5
            onAccepted: probe.count("sheetAccepted")
            onRejected: probe.count("sheetRejected")
        }
    }
    QtObject {
        id: sheetWatch

        property bool watching: false
        property int between: 0
        readonly property real y: sheet.panel.y

        onYChanged: {
            if (watching && y > 180.5 && y < 359.5)
                between++;
        }
    }

    NotificationBanner {
        id: banner

        y: 630
        width: 300
        shown: false
        timeout: 150
        title: "Hello"
        onDismissed: probe.count("bannerDismissed")
    }

    NotificationBanner {
        id: keptBanner

        y: 630
        x: 320
        width: 300
        shown: false
        title: "Kept"
        onDismissed: probe.count("keptBannerDismissed")
    }

    QtObject {
        id: bannerWatch

        property bool watching: false
        property int between: 0
        property real least: 0
        readonly property real x: keptBanner.card.x

        onXChanged: {
            if (!watching)
                return;
            least = Math.min(least, x);
            if (x > 0.5 && x < keptBanner.slideDistance - 0.5)
                between++;
        }
    }

    NotificationBanner {
        id: actionsBanner

        y: 760
        width: 300
        title: "Invite"
        actions: [{ key: "yes", label: "Accept" }, { key: "no", label: "Decline" }]
    }

    ControlCentreTile {
        id: button

        x: 320
        y: 380
        glyph: "moon"
        onToggled: probe.count("tileToggled")
    }
    ControlCentreTile {
        id: wide

        x: 320
        y: 460
        kind: ControlCentreTile.Wide
        glyph: "wifi"
        title: "Wi-Fi"
    }
    ControlCentreTile {
        id: level

        x: 200
        y: 380
        kind: ControlCentreTile.Slider
        glyph: "sun"
        onMoved: probe.count("tileMoved")
        onGlyphTapped: probe.count("tileGlyphTapped")
    }

    ActivityIndicator {
        id: spinner

        x: 10
        y: 250
        visible: false
    }
    QtObject {
        id: ringWatch

        property var angles: []
        readonly property real angle: probe.find(spinner, "ring").rotation

        onAngleChanged: angles.push(angle)
    }

    AppIcon {
        id: plainIcon

        x: 10
        y: 300
    }
    AppIcon {
        id: badgedIcon

        x: 100
        y: 300
        label: "Mail"
        badge: 4
    }
}
