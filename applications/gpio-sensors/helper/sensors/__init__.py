"""The I2C sensors that GPIO & Sensors can read.

Each is a file here with two functions, setup(bus, address), called once, and
read(bus, address), which gives its values in the order below. The app reads a
sensor with that file, and the program it writes for Thonny is that file with a
loop under it (programs.py): keep it short, and readable for a beginner.

To add a sensor, add its file and its line here. Two sensors may have one
address only if a chip number tells them apart.
"""

import importlib
from dataclasses import dataclass


@dataclass(frozen=True)
class Value:
    name: str
    unit: str
    decimals: int

    def text(self, number):
        return f"{number:.{self.decimals}f}"


@dataclass(frozen=True)
class Sensor:
    name: str
    addresses: tuple
    values: tuple
    # The register that says which chip it is, and what it says there.
    chip: tuple | None = None
    # Its first six values are acceleration in g and turning in degrees a second,
    # on X, Y and Z: how it is held can be told, and it can be calibrated.
    motion: bool = False

    def code(self):
        return importlib.import_module(f"{__name__}.{self.name.lower()}")


TEMPERATURE = Value("Temperature", "°C", 1)
HUMIDITY = Value("Humidity", "%", 0)
PRESSURE = Value("Pressure", "hPa", 1)

SENSORS = {sensor.name: sensor for sensor in (
    Sensor("BME280", (0x76, 0x77), (TEMPERATURE, HUMIDITY, PRESSURE), chip=(0xD0, 0x60)),
    Sensor("BMP280", (0x76, 0x77), (TEMPERATURE, PRESSURE), chip=(0xD0, 0x58)),
    Sensor("SHT31", (0x44, 0x45), (TEMPERATURE, HUMIDITY)),
    Sensor("AHT20", (0x38,), (TEMPERATURE, HUMIDITY)),
    Sensor("BH1750", (0x23, 0x5C), (Value("Light", "lx", 0),)),
    # Clock chips have this address too.
    Sensor("MPU6050", (0x68, 0x69), (
        Value("Accel X", "g", 2), Value("Accel Y", "g", 2), Value("Accel Z", "g", 2),
        Value("Gyro X", "°/s", 1), Value("Gyro Y", "°/s", 1), Value("Gyro Z", "°/s", 1),
        TEMPERATURE), chip=(0x75, 0x68), motion=True),
)}


def at(address):
    """The sensors that have this address, by their names. Other devices may
    have it too."""
    return [sensor.name for sensor in SENSORS.values() if address in sensor.addresses]


def identify(bus, address):
    """Which of them it is; None when it says that it is none of them. It
    reads one register, and only where sensors have one that tells."""
    for name in at(address):
        chip = SENSORS[name].chip
        if chip is None or bus.read_byte_data(address, chip[0]) == chip[1]:
            return name
    return None


def values(reading):
    """What a sensor's read() gave, as a list."""
    return list(reading) if isinstance(reading, tuple) else [reading]
