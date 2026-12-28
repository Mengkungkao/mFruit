"""The I2C bus: what is on it, with i2cdetect from i2c-tools, and reading a
sensor on it with smbus2."""

import re
import subprocess
import threading

import programs
import sensors

I2CDETECT = "/usr/sbin/i2cdetect"
# A bus whose wires are held low answers very slowly.
SCAN_SECONDS = 20


def scan(say, bus):
    """Says which addresses answer. i2cdetect sends a device nothing but its
    address."""
    try:
        done = subprocess.run([I2CDETECT, "-y", str(bus)], capture_output=True, text=True, timeout=SCAN_SECONDS)
    except subprocess.TimeoutExpired:
        say("scan-failed", bus=bus, why="stuck")
        return
    except OSError as error:
        say("scan-failed", bus=bus, why="error", detail=str(error))
        return
    if done.returncode != 0:
        why = ("denied" if "Permission denied" in done.stderr
               else "no-bus" if "No such file" in done.stderr else "error")
        say("scan-failed", bus=bus, why=why, detail=done.stderr.strip())
        return
    devices = []
    for row in re.finditer(r"^([0-7]0): (.*)$", done.stdout, re.M):
        for column in range(16):
            cell = row[2][3 * column:3 * column + 2].strip()
            if cell not in ("", "--"):
                address = int(row[1], 16) + column
                # "UU": a driver of the kernel has it.
                devices.append({"address": address, "sensors": sensors.at(address), "used": cell == "UU"})
    file, program = programs.scan(bus)
    say("found", bus=bus, devices=devices, file=file, program=program)


class Reader:
    """Reads one sensor again and again, and goes on when it was away."""

    def __init__(self, say, every=1):
        self._say = say
        self._every = every
        self._stop = None
        self._thread = None

    def start(self, bus, address):
        self.stop()
        self._stop = threading.Event()
        self._thread = threading.Thread(target=self._run, args=(bus, address, self._stop), daemon=True)
        self._thread.start()

    def stop(self):
        if self._stop is not None:
            self._stop.set()
            self._thread.join(5)
            self._stop = None

    def _run(self, number, address, stop):
        name, ready, gone = None, False, False

        def say(event, **more):
            if not stop.is_set():
                self._say(event, address=address, **more)

        while not stop.is_set():
            try:
                import smbus2

                with smbus2.SMBus(number) as bus:
                    while not stop.is_set():
                        if name is None:
                            name = sensors.identify(bus, address)
                            if name is None:
                                say("sensor-failed", why="unknown")
                                return
                            file, program = programs.sensor(name, number, address)
                            say("sensor", sensor=name, file=file, program=program)
                        sensor = sensors.SENSORS[name]
                        code = sensor.code()
                        if not ready:
                            code.setup(bus, address)
                            ready = True
                        reading = sensors.values(code.read(bus, address))
                        gone = False
                        say("reading", sensor=name, values=[
                            {"name": value.name, "value": value.text(number_), "unit": value.unit}
                            for value, number_ in zip(sensor.values, reading)])
                        stop.wait(self._every)
            except OSError:
                # Pulled out. It has forgotten its settings when it is back.
                ready = False
                if not gone:
                    say("sensor-failed", why="gone")
                gone = True
                stop.wait(self._every)
