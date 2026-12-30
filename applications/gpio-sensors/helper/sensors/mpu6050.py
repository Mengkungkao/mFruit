"""MPU-6050, from TDK InvenSense: acceleration, turning and its own temperature."""
from struct import unpack
from time import sleep

from smbus2 import SMBus


def setup(bus, address):
    # Wake it up, and measure up to 2 g and 250 degrees a second.
    bus.write_byte_data(address, 0x6B, 0x01)
    bus.write_i2c_block_data(address, 0x1B, [0x00, 0x00])
    sleep(0.1)


def read(bus, address):
    # Seven numbers of 16 bits, all measured at the same moment.
    data = bytes(bus.read_i2c_block_data(address, 0x3B, 14))
    ax, ay, az, t, gx, gy, gz = unpack(">7h", data)
    # At rest, the acceleration is 1 g straight up.
    return (ax / 16384, ay / 16384, az / 16384,
            gx / 131, gy / 131, gz / 131, t / 340 + 36.53)
