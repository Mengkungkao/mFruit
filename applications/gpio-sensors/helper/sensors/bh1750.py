"""BH1750, from Rohm: how light it is, in lux."""
from time import sleep

from smbus2 import SMBus, i2c_msg


def setup(bus, address):
    pass


def read(bus, address):
    # Measure once, in steps of 1 lux, which takes up to 0.18 seconds.
    bus.write_byte(address, 0x20)
    sleep(0.18)
    answer = i2c_msg.read(address, 2)
    bus.i2c_rdwr(answer)
    data = list(answer)
    return (data[0] << 8 | data[1]) / 1.2
