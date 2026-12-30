"""BME280, from Bosch: temperature, humidity and air pressure. With the library
python3-bme280, which Raspberry Pi's weather station uses too."""
from time import sleep

import bme280
from smbus2 import SMBus


def setup(bus, address):
    bme280.load_calibration_params(bus, address)


def read(bus, address):
    data = bme280.sample(bus, address)
    return data.temperature, data.humidity, data.pressure
