// What the tests of the window share: a window's view with a bench of its own.
import QtQuick
import QtTest
import MFruit
import MFruit.Gpio

TestCase {
    id: test

    property GpioView view: null
    property Component viewComponent: Component {
        GpioView {
            anchors.fill: parent
            focus: true
        }
    }
    readonly property var free: ({ level: 0, mode: "input", function: "", user: "" })

    when: windowShown

    function initTestCase() {
        if (mockBoard === null)
            skip("needs dbus-daemon");
    }

    function init() {
        Theme.reduceMotion = true;
        mockBoard.reset();
        mockCore.reset();
        testBench.setLook(false, "orange");
    }

    // On the page that is shown first: both have a program, for one.
    function lookFor(name) {
        return findChild(findChild(view, view.page + "Page"), name) ?? findChild(view, name);
    }

    function find(name) {
        const found = lookFor(name);
        verify(found !== null, "no " + name);
        return found;
    }

    function shown(name) {
        const found = lookFor(name);
        return found !== null && found.visible;
    }

    // Everything is where it is going to be, also what came up just now.
    function settle() {
        waitForPolish(view.Window.window);
    }

    function click(name) {
        const item = find(name);
        tryCompare(item, "visible", true);
        settle();
        mouseClick(item);
    }

    // A choice of a SegmentedControl.
    function choose(name, index) {
        const control = find(name);
        settle();
        mouseClick(control, (index + 0.5) * control.segmentWidth, control.height / 2);
    }

    function told() {
        return testBench.helper.told().filter(line => !line.startsWith("watch"));
    }

    function say(event) {
        testBench.helper.say(JSON.stringify(event));
    }

    // One pin is not as it was.
    function look(gpio, changes) {
        const pins = {};
        pins[gpio] = Object.assign({}, free, changes);
        say({ event: "pins", pins: pins });
    }

    function open(parent, page = "pins", obedient = true) {
        view = createTemporaryObject(viewComponent, parent, { bench: testBench.make(obedient), page: page });
        verify(view !== null);
        return view;
    }

    function start(parent, page = "pins") {
        open(parent, page);
        tryCompare(view.bench, "state", Bench.Ready);
        for (const gpio of [4, 17, 18])
            look(gpio, {});
        look(2, { level: 1, mode: "other", function: "SDA1", user: "kernel" });
        look(3, { level: 1, mode: "other", function: "SCL1", user: "kernel" });
        look(14, { level: 1, mode: "other", function: "TXD1" });
        look(0, { level: 1 });
        told();
        waitForRendering(view);
        return view;
    }
}
