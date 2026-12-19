#!/usr/bin/env python3
"""Run the mfruitos-pi-dev examples, unchanged, against stand-ins for the
hardware, and check what they do.

    python3 run-examples.py <examples folder> [example ...]

The examples are the files the package installs, run as they are with the
libraries the system has. Only the hardware is simulated:

  blink_led.py          GPIO Zero's mock pins: GPIO17 is on, off, on, off,
                        a second each.
  button.py             GPIO Zero's mock pins: GPIO2 is released, pressed,
                        released, and the program prints that.
  i2c_sensor_bme280.py  a BME280 at 0x77 on bus 1, with the calibration and
                        readings of the Bosch datasheet's worked example: the
                        program prints 25.08 degrees C and 1006.53 hPa.
  camera_snapshot.py    Picamera2 replaced by a stand-in made from the
                        installed Picamera2 class (unittest.mock autospec), so
                        a method or argument it does not have fails. The
                        stand-in writes demo.jpg.

Each example runs in its own process, in a new temporary folder. A stand-in
for time.sleep ends the example's endless loop: the calls from the example
count, calls from inside the libraries do not. Prints PASS or FAIL lines and
exits 1 if any check fails. The conversion test runs it on mFruit OS;
tests/test_pi_dev.py runs it where GPIO Zero and the other libraries are
installed.
"""

import contextlib
import io
import logging
import os
import runpy
import subprocess
import sys
import tempfile

EXAMPLES = ("blink_led.py", "button.py", "i2c_sensor_bme280.py", "camera_snapshot.py")


class Stop(BaseException):
    """Ends an example's loop. Not an Exception, so no example catches it."""


def fake_sleep(example, on_sleep):
    """A time.sleep that calls on_sleep(seconds) for the example's own calls
    and returns at once for the libraries' calls."""

    def sleep(seconds):
        if os.path.realpath(sys._getframe(1).f_code.co_filename) == example:
            on_sleep(seconds)

    return sleep


def run(example, on_sleep):
    """Run the example as __main__ until on_sleep raises Stop. Returns what
    it printed."""
    import time

    real_sleep = time.sleep
    time.sleep = fake_sleep(example, on_sleep)
    out = io.StringIO()
    try:
        with contextlib.redirect_stdout(out):
            runpy.run_path(example, run_name="__main__")
    except Stop:
        pass
    finally:
        time.sleep = real_sleep
    return out.getvalue()


def check(results, condition, what):
    results.append(("PASS: " if condition else "FAIL: ") + what)


def blink_led(example):
    from gpiozero import Device
    from gpiozero.pins.mock import MockFactory

    Device.pin_factory = MockFactory()
    pin = Device.pin_factory.pin(17)
    seen = []

    def on_sleep(seconds):
        seen.append((seconds, bool(pin.state)))
        if len(seen) == 4:
            raise Stop

    run(example, on_sleep)
    results = []
    check(results, seen == [(1, True), (1, False), (1, True), (1, False)],
          f"blink_led.py: GPIO17 on, off, on, off, a second each (saw {seen})")
    return results


def button(example):
    from gpiozero import Device
    from gpiozero.pins.mock import MockFactory

    Device.pin_factory = MockFactory()
    pin = Device.pin_factory.pin(2)
    steps = [pin.drive_low, pin.drive_high]
    waits = []

    def on_sleep(seconds):
        waits.append(seconds)
        if not steps:
            raise Stop
        steps.pop(0)()

    printed = run(example, on_sleep).splitlines()
    results = []
    check(results, printed == ["Released", "Pressed", "Released"],
          f"button.py: prints Released, Pressed, Released as GPIO2 goes to ground and back (printed {printed})")
    check(results, waits == [1, 1, 1], f"button.py: reads once a second (waited {waits})")
    return results


# The Bosch BMP280 datasheet's worked example (section 3.12), which the
# BME280 shares for temperature and pressure: T = 25.08 degrees C and
# p = 100653.27 Pa with the double-precision formulas.
CALIBRATION = {
    0x88: (27504, "H"), 0x8A: (26435, "h"), 0x8C: (-1000, "h"),
    0x8E: (36477, "H"), 0x90: (-10685, "h"), 0x92: (3024, "h"),
    0x94: (2855, "h"), 0x96: (140, "h"), 0x98: (-7, "h"),
    0x9A: (15500, "h"), 0x9C: (-14600, "h"), 0x9E: (6000, "h"),
}
ADC_T, ADC_P = 519888, 415148
# Humidity trimming values and a reading in the usual range of a BME280.
H1, H2, H3, H4, H5, H6, ADC_H = 75, 362, 0, 313, 50, 30, 27000


def bme280_registers():
    import struct

    regs = {}
    for reg, (value, fmt) in CALIBRATION.items():
        regs[reg], regs[reg + 1] = struct.pack("<" + fmt, value)
    regs[0xA1] = H1
    regs[0xE1], regs[0xE2] = struct.pack("<h", H2)
    regs[0xE3] = H3
    regs[0xE4] = H4 >> 4
    regs[0xE5] = (H5 & 0x0F) << 4 | H4 & 0x0F
    regs[0xE6] = H5 >> 4
    regs[0xE7] = H6 & 0xFF
    regs[0xD0] = 0x60
    block = list(((ADC_P << 4).to_bytes(3, "big")) + ((ADC_T << 4).to_bytes(3, "big"))
                 + ADC_H.to_bytes(2, "big"))
    for i, byte in enumerate(block):
        regs[0xF7 + i] = byte
    return regs


class FakeBus:
    """smbus2.SMBus with one BME280 at 0x77. Any other address answers as
    an empty bus does: OSError 121, Remote I/O error."""

    opened = []

    def __init__(self, bus=None, force=False):
        FakeBus.opened.append(bus)
        self.regs = bme280_registers()
        self.writes = []

    def _device(self, address):
        if address != 0x77:
            raise OSError(121, "Remote I/O error")

    def read_byte_data(self, address, register, force=None):
        self._device(address)
        return self.regs.get(register, 0)

    def read_word_data(self, address, register, force=None):
        self._device(address)
        return self.regs.get(register, 0) | self.regs.get(register + 1, 0) << 8

    def read_i2c_block_data(self, address, register, length, force=None):
        self._device(address)
        return [self.regs.get(register + i, 0) for i in range(length)]

    def write_byte_data(self, address, register, value, force=None):
        self._device(address)
        self.writes.append((register, value))

    def close(self):
        pass


def i2c_sensor_bme280(example):
    import smbus2

    smbus2.SMBus = FakeBus
    loops = []

    def on_sleep(seconds):
        loops.append(seconds)
        if len(loops) == 2:
            raise Stop

    printed = run(example, on_sleep).splitlines()
    results = []
    check(results, FakeBus.opened == [1], f"i2c_sensor_bme280.py: opens I2C bus 1 (opened {FakeBus.opened})")
    check(results, len(printed) == 2 and loops == [1, 1],
          f"i2c_sensor_bme280.py: one reading a second (printed {printed}, waited {loops})")
    for line in printed:
        try:
            humidity, pressure, temperature = (float(x) for x in line.split())
        except ValueError:
            check(results, False, f"i2c_sensor_bme280.py: prints three numbers (printed {line!r})")
            continue
        check(results, abs(temperature - 25.08) < 0.005 and abs(pressure - 1006.5327) < 0.005
              and 0 < humidity < 100,
              f"i2c_sensor_bme280.py: humidity, pressure and temperature of the datasheet example (printed {line!r})")
    return results


def camera_snapshot(example):
    from unittest import mock

    import numpy
    import picamera2

    results = []
    try:
        cameras = picamera2.Picamera2.global_camera_info()
        check(results, True, f"camera_snapshot.py: libcamera starts and lists {len(cameras)} cameras")
    except Exception as error:  # libcamera's own error, whatever its type
        check(results, False, f"camera_snapshot.py: libcamera starts ({error!r})")

    # Reading every attribute of the class logs an error for each of its
    # deprecated logging levels: keep those out of the output.
    logging.disable(logging.CRITICAL)
    try:
        camera = mock.create_autospec(picamera2.Picamera2)
    finally:
        logging.disable(logging.NOTSET)
    instance = camera.return_value
    instance.capture_array.return_value = numpy.zeros((2, 3, 4), dtype=numpy.uint8)

    def capture_file(name, *args, **kwargs):
        with open(name, "wb") as jpeg:
            jpeg.write(b"\xff\xd8\xff\xd9")

    instance.capture_file.side_effect = capture_file
    picamera2.Picamera2 = camera

    def on_sleep(seconds):
        raise Stop

    try:
        printed = run(example, on_sleep)
    except (AttributeError, TypeError) as error:
        check(results, False, f"camera_snapshot.py: uses only what the installed Picamera2 has ({error})")
        return results
    calls = [name for name, _, _ in instance.method_calls]
    check(results, calls == ["create_still_configuration", "configure", "start",
                             "capture_array", "capture_file", "stop"],
          f"camera_snapshot.py: configures, starts, captures and stops the camera (called {calls})")
    check(results, instance.capture_file.call_args == mock.call("demo.jpg") and os.path.isfile("demo.jpg"),
          "camera_snapshot.py: saves demo.jpg in the current folder")
    check(results, "[[[" in printed, "camera_snapshot.py: prints the picture as an array")
    return results


CHECKS = {
    "blink_led.py": blink_led,
    "button.py": button,
    "i2c_sensor_bme280.py": i2c_sensor_bme280,
    "camera_snapshot.py": camera_snapshot,
}


def one(name, example):
    try:
        results = CHECKS[name](os.path.realpath(example))
    except Exception as error:
        results = [f"FAIL: {name}: {error!r}"]
    print("\n".join(results))
    return 1 if any(line.startswith("FAIL") for line in results) else 0


def main(argv):
    if len(argv) == 4 and argv[1] == "--one":
        return one(argv[2], argv[3])
    if len(argv) < 2:
        print(__doc__.split("\n\n")[1], file=sys.stderr)
        return 2
    folder = argv[1]
    names = argv[2:] or EXAMPLES
    status = 0
    for name in names:
        with tempfile.TemporaryDirectory() as work:
            done = subprocess.run([sys.executable, os.path.abspath(__file__), "--one", name,
                                   os.path.abspath(os.path.join(folder, name))],
                                  cwd=work, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True)
        print(done.stdout, end="")
        if done.returncode != 0:
            status = 1
            if "FAIL" not in done.stdout:
                print(f"FAIL: {name}: exit status {done.returncode}")
    return status


if __name__ == "__main__":
    sys.exit(main(sys.argv))
