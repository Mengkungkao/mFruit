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
            { address: 0x76, sensors: ["BME280", "BMP280"], used: false },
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

        // Something answers, but no sensor that it can read.
        function test_no_sensor_among_the_devices() {
            start(root, "sensors");
            click("scanButton");
            found([devices[1], devices[2]]);
            const footer = find("devices").footer;
            verify(footer.startsWith("No sensor that the app can read answers."), footer);
            verify(footer.includes("SDA to pin 3, SCL to pin 5"), footer);
            found(devices);
            compare(find("devices").footer, "Tap a sensor to read it.");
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
            click("device0x76");
            compare(told(), ["sensor 118 1"]);
            verify(shown("reading"));
            verify(!shown("programCard"));
            say({ event: "sensor", address: 0x76, sensor: "BME280", file: "read_bme280.py", program: "# reads\n" });
            say({ event: "reading", address: 0x76, sensor: "BME280",
                  values: [{ name: "Temperature", value: "21.5", unit: "°C" },
                           { name: "Humidity", value: "40.2", unit: "%" }] });
            compare(find("sensorTitle").text, "BME280");
            compare(find("value0").text, "21.5 °C");
            compare(find("value1").text, "40.2 %");
            compare(find("programFile").text, "read_bme280.py");
            say({ event: "sensor-failed", address: 0x76, why: "gone" });
            verify(find("sensorMessage").visible);
            verify(find("sensorMessage").text.includes("does not answer"));
            compare(findChild(view, "value0"), null);
        }

        function test_what_is_no_sensor() {
            start(root, "sensors");
            click("scanButton");
            found(devices);
            click("device0x76");
            say({ event: "sensor-failed", address: 0x76, why: "unknown" });
            verify(find("sensorMessage").text.includes("not a BME280 or BMP280"), find("sensorMessage").text);
        }

        function test_its_program_in_thonny() {
            start(root, "sensors");
            click("scanButton");
            found(devices);
            click("device0x76");
            say({ event: "sensor", address: 0x76, sensor: "BME280", file: "read_bme280.py", program: "# reads\n" });
            told();
            click("thonnyButton");
            compare(told(), ["sensor"]);
            tryVerify(() => mockCore.launched().length === 1);
            verify(mockCore.launched()[0].endsWith("/read_bme280.py"));
            verify(find("sensorMessage").text.includes("Thonny"));
            // And back to reading it here.
            click("device0x76");
            compare(told(), ["sensor 118 1"]);
            verify(!shown("sensorMessage"));
        }
    }
}
