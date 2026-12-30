"""The I2C bus: what is on it, with i2cdetect from i2c-tools, and reading a
sensor on it with smbus2."""

import re
import subprocess
import threading
import time

import motion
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
                names = sensors.at(address)
                known = [sensors.SENSORS[name] for name in names]
                # What can be shown of it is known before it is read.
                devices.append({"address": address, "sensors": names, "used": cell == "UU",
                                "values": max((len(sensor.values) for sensor in known), default=0),
                                "turns": any(sensor.motion for sensor in known)})
    file, program = programs.scan(bus)
    say("found", bus=bus, devices=devices, file=file, program=program)


class Reader:
    """Reads one sensor again and again, and goes on when it was away. One that
    turns is read `fast`, for how it is held, and says its numbers now and then."""

    def __init__(self, say, every=1, fast=1 / 30, still=2):
        self._say = say
        self._every = every
        self._fast = fast
        # For how long a sensor lies still to be calibrated.
        self._still = still
        self._stop = None
        self._thread = None
        self._calibrate = None
        # What to take off, by bus and address, for as long as the app is open.
        self._offsets = {}
        # The sensor that is read, once it is known, and where.
        self.name = None
        self._where = None
        # Called with every reading, and when there are none any more.
        self.heard = lambda reading: None
        self.lost = lambda: None

    def start(self, bus, address):
        self.stop()
        self._stop = threading.Event()
        self._calibrate = threading.Event()
        self._thread = threading.Thread(target=self._run, args=(bus, address, self._stop, self._calibrate), daemon=True)
        self._thread.start()

    def stop(self):
        if self._stop is not None:
            self._stop.set()
            self._thread.join(5)
            self._stop = None
            self.lost()
            self.name = None

    def program(self, when=None):
        """The program that reads it, and drives a pin with it."""
        return programs.sensor(self.name, *self._where, self._offsets.get(self._where), when)

    def calibrate(self):
        """The sensor that is read lies still and flat now."""
        if self._stop is not None:
            self._calibrate.set()

    def _run(self, number, address, stop, calibrate):
        name, ready, gone = None, False, False
        samples = None

        def say(event, **more):
            if not stop.is_set():
                self._say(event, address=address, **more)

        def introduce():
            self._where, self.name = (number, address), name
            file, program = self.program()
            say("sensor", sensor=name, calibrates=sensors.SENSORS[name].motion, file=file, program=program)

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
                            introduce()
                        sensor = sensors.SENSORS[name]
                        code = sensor.code()
                        if not ready:
                            code.setup(bus, address)
                            ready = True
                            attitude, before, told = motion.Attitude(), time.monotonic(), None
                        reading = sensors.values(code.read(bus, address))
                        now = time.monotonic()
                        gone = False
                        if sensor.motion:
                            if calibrate.is_set():
                                calibrate.clear()
                                samples, until = [], now + self._still
                            if samples is not None:
                                samples.append(reading[:6])
                                if now >= until and len(samples) >= 10:
                                    offsets, why = motion.calibrate(samples)
                                    samples = None
                                    if why:
                                        say("calibration-failed", why=why)
                                    else:
                                        self._offsets[number, address] = offsets
                                        attitude = motion.Attitude()
                                        introduce()
                                        say("calibrated")
                            offsets = self._offsets.get((number, address), ())
                            reading[:len(offsets)] = [value - off for value, off in zip(reading, offsets)]
                            q = attitude.add(reading[:3], reading[3:6], now - before)
                            before = now
                            say("motion", q=[round(n, 4) for n in q])
                        if not sensor.motion or told is None or now - told >= min(self._every, 0.2):
                            told = now
                            say("reading", sensor=name, values=[
                                {"name": value.name, "value": value.text(number_), "unit": value.unit}
                                for value, number_ in zip(sensor.values, reading)])
                            if not stop.is_set():
                                self.heard(reading)
                        stop.wait(self._fast if sensor.motion else self._every)
            except OSError:
                # Pulled out. It has forgotten its settings when it is back.
                ready = False
                if not gone:
                    say("sensor-failed", why="gone")
                    if not stop.is_set():
                        self.lost()
                if samples is not None or calibrate.is_set():
                    calibrate.clear()
                    samples = None
                    say("calibration-failed", why="gone")
                gone = True
                stop.wait(self._every)
