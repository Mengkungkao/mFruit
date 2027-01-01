// How a screen's desktop comes in: black, but drawn, until every surface has
// drawn and the icons have their pictures; then all of it fades in while the
// dock rises into place, starting together and ending together, or under
// Reduce Motion only fades. If something never gets ready, it comes in anyway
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
            compare(entrance.cover, 1);
            verify(!entrance.done);
            entrance.ready = true;
            tryCompare(entrance, "done", true);
            compare(entrance.place, 1);
            compare(entrance.cover, 0);
        }

        // The black over everything, and the dock's rise: whenever one has
        // moved, both have, and by as much.
        function test_startsAndEndsTogether() {
            const entrance = make({ patience: 60000 });
            const seen = [];
            entrance.started = true;
            entrance.ready = true;
            // Between frames, when everything that follows the clock has.
            while (!entrance.done && seen.length < 1000) {
                seen.push([entrance.place, entrance.cover]);
                wait(15);
            }
            seen.push([entrance.place, entrance.cover]);
            verify(seen.filter(([place]) => place > 0.05 && place < 0.95).length > 5, seen.length);
            for (const [place, cover] of seen)
                fuzzyCompare(cover, 1 - place, 0.0001);
            compare(seen[seen.length - 1], [1, 0]);
        }

        // Long enough to be seen, short enough not to be waited for.
        function test_takesTheTimeItSays() {
            const entrance = make({ patience: 60000 });
            verify(entrance.duration >= 300 && entrance.duration <= 500, entrance.duration);
            let first = 0;
            let last = 0;
            entrance.placeChanged.connect(() => {
                last = Date.now();
                if (first === 0)
                    first = last;
            });
            entrance.started = true;
            entrance.ready = true;
            tryCompare(entrance, "done", true);
            verify(Math.abs(last - first - entrance.duration) < 200, last - first);
        }

        function test_movesInOverTime() {
            const entrance = make({ patience: 60000 });
            const places = [];
            const shown = [];
            entrance.placeChanged.connect(() => places.push(entrance.place));
            entrance.coverChanged.connect(() => shown.push(1 - entrance.cover));
            entrance.started = true;
            entrance.ready = true;
            tryCompare(entrance, "done", true);
            // Neither jumps: both pass through values between, always
            // forward.
            for (const values of [places, shown]) {
                verify(values.some(value => value > 0.05 && value < 0.95), values.join(" "));
                for (let i = 1; i < values.length; i++)
                    verify(values[i] >= values[i - 1], values.join(" "));
            }
        }

        function test_comesInAnywayAfterAWhile() {
            const entrance = make({ patience: 50 });
            entrance.started = true;
            compare(entrance.began, false);
            tryCompare(entrance, "began", true);
            tryCompare(entrance, "done", true);
            compare(entrance.cover, 0);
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
            compare(entrance.cover, 0);
        }

        function test_onlyFadesUnderReduceMotion() {
            Theme.reduceMotion = true;
            const entrance = make({ patience: 60000 });
            compare(entrance.place, 1);
            compare(entrance.cover, 1);
            const covers = [];
            entrance.coverChanged.connect(() => covers.push(entrance.cover));
            entrance.started = true;
            entrance.ready = true;
            tryCompare(entrance, "done", true);
            compare(entrance.place, 1);
            verify(covers.some(value => value > 0.05 && value < 0.95), covers.join(" "));
        }
    }
}
