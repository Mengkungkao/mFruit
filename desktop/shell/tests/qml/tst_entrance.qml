// How a screen's status bar, dock and home screen come in: out of sight,
// but drawn, until every surface has drawn and the icons have their
// pictures; then in together, fading and sliding into place, or under Reduce
// Motion only fading. If something never gets ready, they come in anyway
// after a while.
import QtQuick
import QtTest
import MFruit
import "../.."

Item {
    width: 100
    height: 100

    Component {
        id: entranceComponent

        Entrance {
        }
    }

    TestCase {
        name: "Entrance"
        when: windowShown

        function init() {
            Theme.reduceMotion = false;
        }

        function cleanupTestCase() {
            Theme.reduceMotion = false;
        }

        function make(properties) {
            const one = createTemporaryObject(entranceComponent, this, properties);
            verify(one);
            return one;
        }

        function test_waitsUntilEverythingIsReady() {
            const entrance = make({ patience: 60000 });
            entrance.started = true;
            wait(200);
            compare(entrance.place, 0);
            verify(!entrance.done);
            // Not seen, but not nothing: at nothing Qt Quick would skip it,
            // and draw it for the first time as it starts to move.
            verify(entrance.opacity > 0.001 && entrance.opacity < 0.005, entrance.opacity);
            entrance.ready = true;
            tryCompare(entrance, "done", true);
            compare(entrance.place, 1);
            compare(entrance.opacity, 1);
        }

        function test_movesInOverTime() {
            const entrance = make({ patience: 60000 });
            const places = [];
            const opacities = [];
            entrance.placeChanged.connect(() => places.push(entrance.place));
            entrance.opacityChanged.connect(() => opacities.push(entrance.opacity));
            entrance.started = true;
            entrance.ready = true;
            tryCompare(entrance, "done", true);
            // Neither jumps: both pass through values between, always
            // forward.
            for (const values of [places, opacities]) {
                verify(values.some(value => value > 0.05 && value < 0.95), values.join(" "));
                for (let i = 1; i < values.length; i++)
                    verify(values[i] >= values[i - 1], values.join(" "));
            }
        }

        function test_comesInAnywayAfterAWhile() {
            const entrance = make({ patience: 50 });
            entrance.started = true;
            tryCompare(entrance, "done", true);
            compare(entrance.opacity, 1);
        }

        function test_staysOnceIn() {
            const entrance = make({ patience: 60000 });
            entrance.started = true;
            entrance.ready = true;
            tryCompare(entrance, "done", true);
            // An app comes to the dock and its picture is still loading.
            entrance.ready = false;
            entrance.ready = true;
            wait(150);
            compare(entrance.done, true);
            compare(entrance.place, 1);
            compare(entrance.opacity, 1);
        }

        function test_onlyFadesUnderReduceMotion() {
            Theme.reduceMotion = true;
            const entrance = make({ patience: 60000 });
            compare(entrance.place, 1);
            verify(entrance.opacity < 0.005);
            const opacities = [];
            entrance.opacityChanged.connect(() => opacities.push(entrance.opacity));
            entrance.started = true;
            entrance.ready = true;
            tryCompare(entrance, "done", true);
            compare(entrance.place, 1);
            verify(opacities.some(value => value > 0.05 && value < 0.95), opacities.join(" "));
        }
    }
}
