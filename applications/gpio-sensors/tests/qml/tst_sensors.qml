// Scanning I2C and reading a sensor.
import QtQuick
import MFruit
import MFruit.Gpio

Item {
    id: root

    width: 860
    height: 720

    GpioTest {
        name: "Sensors"

        readonly property var devices: [
            { address: 0x76, sensors: ["BME280", "BMP280"], used: false, values: 3, turns: false },
            { address: 0x32, sensors: [], used: false },
            { address: 0x68, sensors: [], used: true }
        ]

        function found(devices) {
            say({ event: "found", bus: 1, devices: devices, file: "scan_i2c.py", program: "# scans\n" });
        }

        function test_the_tabs() {
            start(root);
            verify(find("pinsPage").visible);
            choose("tabs", 1);
            compare(view.page, "sensors");
            verify(find("sensorsPage").visible);
            verify(!find("pinsPage").visible);
            choose("tabs", 0);
            compare(view.page, "pins");
        }

        function test_i2c_that_is_off() {
            mockBoard.setI2c("");
            start(root, "sensors");
            verify(shown("i2cOff"));
            verify(!shown("scanButton"));
            click("settingsButton");
            tryVerify(() => mockCore.launched().length === 1);
            compare(mockCore.launched()[0], "org.mfruitos.Settings.desktop");
            // Turned on there, and back here.
            mockBoard.setI2c("/dev/i2c-1");
            view.bench.refresh();
            tryVerify(() => shown("scanButton"));
            verify(!shown("i2cOff"));
        }

        function test_a_scan() {
            start(root, "sensors");
            // Nothing is sent before someone asks.
            compare(told(), []);
            keyClick(Qt.Key_Return);
            compare(told(), ["scan 1"]);
            verify(shown("scanning"));
            compare(find("scanButton").enabled, false);
            found(devices);
            verify(!shown("scanning"));
            const sensor = find("device0x76");
            compare(sensor.text, "BME280 or BMP280");
            compare(sensor.value, "0x76");
            compare(sensor.enabled, true);
            compare(find("device0x32").text, "Unknown device");
            compare(find("device0x32").enabled, false);
            compare(find("device0x68").text, "Used by the system");
            compare(find("device0x68").enabled, false);
            compare(find("programFile").text, "scan_i2c.py");
        }

        // What a person does to see a device in one of the ways.
        function see(device, way) {
            click("device" + device);
            click("way-" + way);
        }

        // An address is chosen, then how to see it; only then is it read.
        function test_choosing_reads_nothing_yet() {
            start(root, "sensors");
            click("scanButton");
            found(devices.concat([{ address: 0x69, sensors: ["MPU6050"], used: false, values: 7, turns: true }]));
            told();
            const ways = () => ["numbers", "graph", "space", "xy", "control", "code"].filter(way => shown("way-" + way));
            click("device0x76");
            verify(shown("ways") && !shown("devices") && !shown("reading"));
            compare(find("deviceTitle").text, "BME280 or BMP280");
            compare(ways(), ["numbers", "graph", "xy", "control", "code"]);
            click("backButton");
            verify(shown("devices") && !shown("ways"));
            click("device0x69");
            compare(ways(), ["numbers", "graph", "space", "xy", "control", "code"]);
            compare(told(), []);
            click("way-numbers");
            compare(told(), ["sensor 105 1"]);
            verify(shown("reading") && !shown("ways"));
            // Another way to see it does not read it anew.
            choose("views", 1);
            verify(shown("graphs"));
            choose("views", 3);
            verify(shown("xy"));
            compare(told(), []);
            // Back at the list, it is left alone.
            click("backButton");
            compare(told(), ["sensor"]);
            verify(shown("devices"));
        }

        function test_numbers() {
            read(0x68, "MPU6050", true, "numbers");
            compare(find("value6").text, "–");
            turned([1, 0, 0, 0], "0.10");
            turned([1, 0, 0, 0], "0.30");
            compare(find("value0").text, "0.30 g");
            compare(find("extent0").text, "0.10 to 0.30");
        }

        function test_xy() {
            read(0x68, "MPU6050", true, "xy");
            turned([1, 0, 0, 0], "0.10");
            wait(20);
            turned([1, 0, 0, 0], "0.40");
            compare(find("xyAcross").value, "Accel X");
            compare(find("xyUp").value, "Accel Y");
            const xy = find("xy");
            compare(xy.lines.length, 1);
            compare(xy.lines[0].length, 2);
            // The same unit has the same scale: a circle is round.
            fuzzyCompare(xy.acrossRange.y - xy.acrossRange.x, xy.upRange.y - xy.upRange.x, 1e-9);
            verify(xy.lines[0][1].x > xy.lines[0][0].x);
            show("xyUpMore");
            click("xyUpMore");
            compare(find("xyUp").value, "Accel Z");
        }

        // Something answers, but no sensor that it can read.
        function test_no_sensor_among_the_devices() {
            start(root, "sensors");
            click("scanButton");
            found([devices[1], devices[2]]);
            const footer = find("devices").footer;
            verify(footer.startsWith("No sensor that the app can read answers."), footer);
            verify(footer.includes("SDA to pin 3, SCL to pin 5"), footer);
            found(devices);
            compare(find("devices").footer, "Tap a sensor to choose how to see it.");
        }

        function test_nothing_answers() {
            start(root, "sensors");
            click("scanButton");
            found([]);
            verify(find("scanMessage").visible);
            verify(find("scanMessage").text.includes("SDA to pin 3, SCL to pin 5"));
        }

        function test_a_scan_that_fails_data() {
            return [
                { why: "stuck", words: "wires" },
                { why: "denied", words: "account" },
                { why: "no-bus", words: "Settings" },
                { why: "error", words: "could not" }
            ].map(row => Object.assign({ tag: row.why }, row));
        }
        function test_a_scan_that_fails(data) {
            start(root, "sensors");
            click("scanButton");
            say({ event: "scan-failed", bus: 1, why: data.why });
            verify(find("scanMessage").visible);
            verify(find("scanMessage").text.includes(data.words), find("scanMessage").text);
            compare(find("scanButton").enabled, true);
        }

        function test_reads_a_sensor() {
            start(root, "sensors");
            click("scanButton");
            found(devices);
            told();
            verify(!shown("reading"));
            see("0x76", "graph");
            compare(told(), ["sensor 118 1"]);
            verify(shown("reading"));
            say({ event: "sensor", address: 0x76, sensor: "BME280", file: "read_bme280.py", program: "# reads\n" });
            say({ event: "reading", address: 0x76, sensor: "BME280",
                  values: [{ name: "Temperature", value: "21.5", unit: "°C" },
                           { name: "Humidity", value: "40.2", unit: "%" }] });
            compare(find("deviceTitle").text, "BME280");
            compare(find("value0").text, "21.5 °C");
            compare(find("value1").text, "40.2 %");
            say({ event: "sensor-failed", address: 0x76, why: "gone" });
            verify(find("sensorMessage").visible);
            verify(find("sensorMessage").text.includes("does not answer"));
            // Its graph stays; there is no number now.
            compare(find("value0").text, "–");
            verify(shown("stopButton"));
            choose("views", 4);
            compare(find("programFile").text, "read_bme280.py");
        }

        function read(address, sensor, calibrates, way = "graph") {
            start(root, "sensors");
            click("scanButton");
            found([{ address: address, sensors: [sensor], used: false,
                     values: calibrates ? 7 : 2, turns: calibrates }]);
            see("0x" + address.toString(16), way);
            say({ event: "sensor", address: address, sensor: sensor, calibrates: calibrates,
                  file: "a.py", program: "# reads\n" });
            told();
        }

        function turned(q, accelX = "0.00") {
            say({ event: "motion", address: 0x68, q: q });
            say({ event: "reading", address: 0x68, sensor: "MPU6050",
                  values: [{ name: "Accel X", value: accelX, unit: "g" }, { name: "Accel Y", value: "0.50", unit: "g" },
                           { name: "Accel Z", value: "1.00", unit: "g" }, { name: "Temperature", value: "25.0", unit: "°C" }] });
        }

        function test_stop_start_and_restart() {
            read(0x44, "SHT31", false);
            const warm = value => say({ event: "reading", address: 0x44, sensor: "SHT31",
                                        values: [{ name: "Temperature", value: value, unit: "°C" }] });
            warm("21.5");
            verify(!shown("calibrateButton"));
            compare(find("stopButton").text, "Stop");
            click("stopButton");
            compare(told(), ["sensor"]);
            compare(find("stopButton").text, "Start");
            compare(find("value0").text, "21.5 °C");
            verify(find("sensorMessage").text.includes("Stopped"));
            click("stopButton");
            compare(told(), ["sensor 68 1"]);
            compare(find("stopButton").text, "Stop");
            verify(!shown("sensorMessage"));
            warm("22.0");
            compare(view.bench.i2c.history.size, 2);
            click("restartButton");
            compare(told(), ["sensor 68 1"]);
            compare(view.bench.i2c.history.size, 0);
        }

        // Another reading must not take the button from under the mouse.
        function test_readings_leave_the_page_alone() {
            read(0x68, "MPU6050", true);
            turned([1, 0, 0, 0]);
            const graph = find("graph0");
            turned([1, 0, 0, 0], "0.20");
            compare(find("graph0"), graph);
        }

        function test_calibrate() {
            read(0x68, "MPU6050", true);
            click("calibrateButton");
            compare(told(), ["calibrate"]);
            verify(find("calibrationMessage").text.includes("still"));
            compare(find("calibrateButton").enabled, false);
            say({ event: "calibrated", address: 0x68 });
            verify(find("calibrationMessage").text.startsWith("Calibrated"));
            compare(find("calibrateButton").enabled, true);
            click("calibrateButton");
            say({ event: "calibration-failed", address: 0x68, why: "tilted" });
            verify(find("calibrationMessage").text.includes("flat"));
            click("calibrateButton");
            say({ event: "calibration-failed", address: 0x68, why: "moved" });
            verify(find("calibrationMessage").text.includes("moved"));
            click("stopButton");
            compare(find("calibrateButton").enabled, false);
            verify(!shown("calibrationMessage"));
        }

        function test_graphs() {
            read(0x68, "MPU6050", true);
            turned([1, 0, 0, 0]);
            verify(!find("graph0").drawn);
            wait(20);
            turned([1, 0, 0, 0], "0.20");
            // X, Y and Z in one, and the temperature in its own.
            compare(find("graph0").name, "Accel");
            compare(find("value0").text, "X 0.20");
            compare(find("value2").text, "Z 1.00");
            compare(find("graph1").name, "Temperature");
            compare(find("value3").text, "25.0 °C");
            compare(findChild(view, "graph2"), null);
            verify(find("graph0").drawn);
        }

        // However it is held, nothing of it is cut off or lies on the numbers.
        function test_the_board_fits() {
            read(0x68, "MPU6050", true, "space");
            turned([1, 0, 0, 0]);
            settle();
            const board = find("board");
            verify(board.y + board.height <= find("angles").y);
            // Flat, the three names are apart.
            const names = [[1.67, 0, 0], [0, 1.47, 0], [0, 0, 1.02]].map(p => board.place(Qt.vector3d(...p)));
            verify(Math.abs(names[1].x - names[2].x) > 14);
            for (let i = 0; i < 400; ++i) {
                const q = [Math.sin(i), Math.sin(2.3 * i + 1), Math.sin(3.7 * i + 2), Math.sin(5.1 * i + 3)];
                const size = Math.hypot(...q);
                turned(q.map(n => n / size));
                for (const p of [[1.67, 0, 0], [0, 1.47, 0], [0, 0, 1.02], [1, 0.76, 0.09], [-1, 0.76, 0.09]]) {
                    const at = board.place(Qt.vector3d(...p));
                    verify(at.y > 6 && at.y < board.height - 6 && at.x > 6 && at.x < board.width - 6, q + ": " + at);
                }
            }
        }

        // What is further down the page comes into the window first.
        function show(name) {
            settle();
            const flick = find("sensorsFlick");
            const y = find(name).mapToItem(flick.contentItem, 0, 0).y;
            flick.contentY = Math.max(0, Math.min(y - 300, flick.contentHeight - flick.height));
        }

        function test_controls_a_pin() {
            read(0x44, "SHT31", false, "control");
            compare(view.bench.watching, true);
            const said = (warm, wet) => say({ event: "reading", address: 0x44, sensor: "SHT31",
                values: [{ name: "Temperature", value: warm, unit: "°C" }, { name: "Humidity", value: wet, unit: "%" }] });
            said("21.3", "48");
            verify(shown("controlCard"));
            compare(find("controlValue").value, "Temperature");
            // Where it is now, in half degrees, is where to start from.
            compare(find("controlLimit").value, "21.5 °C");
            compare(find("controlPin").value, "GPIO4 · pin 7");
            show("controlLimit");
            click("controlLimitMore");
            compare(find("controlLimit").value, "22.0 °C");
            click("controlLimitLess");
            click("controlLimitLess");
            compare(find("controlLimit").value, "21.0 °C");
            click("controlPinMore");
            compare(find("controlPin").value, "GPIO17 · pin 11");
            choose("controlSide", 1);
            // Another reading leaves the choices as they are.
            said("25.0", "48");
            compare(find("controlLimit").value, "21.0 °C");
            told();
            click("controlSwitch");
            compare(told(), ["rule false 17 21 0"]);
            say({ event: "rule", value: 0, above: false, limit: 21, back: 21.5, gpio: 17, on: false,
                  file: "sht31_gpio17.py", program: "# rules\n" });
            compare(find("controlSwitch").checked, true);
            compare(find("controlSwitch").text, "GPIO17 is off");
            compare(find("controlLimit").enabled, false);
            choose("views", 4);
            compare(find("programFile").text, "sht31_gpio17.py");
            choose("views", 3);
            compare(find("controlLimit").value, "21.0 °C");
            say({ event: "rule", value: 0, above: false, limit: 21, back: 21.5, gpio: 17, on: true,
                  file: "sht31_gpio17.py", program: "# rules\n" });
            compare(find("controlSwitch").text, "GPIO17 is on");
            click("controlSwitch");
            compare(told(), ["rule"]);
            say({ event: "rule-ended", why: "asked" });
            compare(find("controlSwitch").checked, false);
            compare(find("controlLimit").enabled, true);
            // Another value has a number of its own.
            click("controlValueMore");
            compare(find("controlValue").value, "Humidity");
            compare(find("controlLimit").value, "50 %");
        }

        function test_a_pin_it_cannot_control() {
            read(0x44, "SHT31", false, "control");
            say({ event: "reading", address: 0x44, sensor: "SHT31", values: [{ name: "Temperature", value: "21.3", unit: "°C" }] });
            // One value needs no choice.
            verify(!shown("controlValue"));
            show("controlSwitch");
            click("controlSwitch");
            compare(told(), ["rule true 4 21.5 0"]);
            say({ event: "rule-ended", why: "busy" });
            compare(find("controlSwitch").checked, false);
            verify(find("controlCard").footer.includes("Another program"), find("controlCard").footer);
            view.bench.i2c.pause();
            compare(find("controlSwitch").enabled, false);
        }

        function test_no_calibration_while_a_pin_goes_with_it() {
            read(0x68, "MPU6050", true);
            turned([1, 0, 0, 0]);
            compare(find("calibrateButton").enabled, true);
            say({ event: "rule", value: 0, above: true, limit: 1, back: 0.95, gpio: 17, on: false, file: "a", program: "#\n" });
            compare(find("calibrateButton").enabled, false);
        }

        // Dragged, one looks from elsewhere; the sensor is as it was.
        function test_looking_around() {
            read(0x68, "MPU6050", true, "space");
            turned([1, 0, 0, 0]);
            settle();
            const board = find("board");
            const angles = find("angles").text;
            const [aside, above] = [board.aside, board.above];
            const front = board.place(Qt.vector3d(0, -1, 0));
            mouseDrag(board, board.width / 2, board.height / 2, 80, 60, Qt.LeftButton, Qt.NoModifier, 20);
            // What is in front goes with the finger.
            verify(board.aside < aside && board.above > above);
            verify(board.place(Qt.vector3d(0, -1, 0)).x > front.x);
            compare(find("angles").text, angles);
            // Not below the floor, and not over the top.
            for (let i = 0; i < 6; ++i)
                mouseDrag(board, board.width / 2, 20, 0, 180, Qt.LeftButton, Qt.NoModifier, 20);
            verify(board.above < Math.PI / 2);
            for (let i = 0; i < 12; ++i)
                mouseDrag(board, board.width / 2, 200, 0, -180, Qt.LeftButton, Qt.NoModifier, 20);
            verify(board.above > 0);
            mouseWheel(board, board.width / 2, board.height / 2, 0, 240);
            verify(board.zoom > 1.1);
            for (let i = 0; i < 30; ++i)
                mouseWheel(board, board.width / 2, board.height / 2, 0, 240);
            verify(board.zoom <= 3);
            click("resetView");
            fuzzyCompare(board.aside, aside, 1e-6);
            fuzzyCompare(board.above, above, 1e-6);
            compare(board.zoom, 1);
            find("space").forceActiveFocus();
            keyClick(Qt.Key_Left);
            verify(board.aside !== aside);
            keyClick(Qt.Key_Plus);
            verify(board.zoom > 1);
        }

        // The one side of it that is up, as it is turned.
        function test_the_board_turns_with_the_sensor() {
            read(0x68, "MPU6050", true, "space");
            turned([1, 0, 0, 0]);
            verify(shown("board"));
            const board = find("board");
            compare(find("angles").text, "Roll 0°   Pitch 0°   Heading 0°");
            verify(board.sees(Qt.vector3d(0, 0, 1)));
            verify(!board.sees(Qt.vector3d(0, 0, -1)));
            // X to the right, Y away, Z up.
            const middle = board.place(Qt.vector3d(0, 0, 0));
            verify(board.place(Qt.vector3d(1, 0, 0)).x > middle.x + 20);
            verify(board.place(Qt.vector3d(0, 1, 0)).y < middle.y);
            verify(board.place(Qt.vector3d(0, 0, 1)).y < middle.y - 20);
            // Upside down.
            turned([0, 1, 0, 0]);
            verify(!board.sees(Qt.vector3d(0, 0, 1)));
            verify(find("angles").text.startsWith("Roll 180°"));
            // Turned to the left by a quarter: X points away.
            turned([Math.SQRT1_2, 0, 0, Math.SQRT1_2]);
            compare(find("angles").text, "Roll 0°   Pitch 0°   Heading 90°");
            verify(board.place(Qt.vector3d(1, 0, 0)).y < middle.y - 20);
            click("stopButton");
            verify(shown("board"));
        }

        function test_what_is_no_sensor() {
            start(root, "sensors");
            click("scanButton");
            found(devices);
            see("0x76", "numbers");
            say({ event: "sensor-failed", address: 0x76, why: "unknown" });
            verify(find("sensorMessage").text.includes("not a BME280 or BMP280"), find("sensorMessage").text);
            verify(!shown("stopButton") && !shown("views"));
        }

        function test_its_program_in_thonny() {
            start(root, "sensors");
            click("scanButton");
            found(devices);
            see("0x76", "code");
            say({ event: "sensor", address: 0x76, sensor: "BME280", file: "read_bme280.py", program: "# reads\n" });
            told();
            click("thonnyButton");
            compare(told(), ["sensor"]);
            tryVerify(() => mockCore.launched().length === 1);
            verify(mockCore.launched()[0].endsWith("/read_bme280.py"));
            verify(find("sensorMessage").text.includes("Thonny"));
            // And back to reading it here.
            compare(find("stopButton").text, "Start");
            click("stopButton");
            compare(told(), ["sensor 118 1"]);
            verify(!shown("sensorMessage"));
        }
    }
}
