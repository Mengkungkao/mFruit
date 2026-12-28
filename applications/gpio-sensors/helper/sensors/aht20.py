"""AHT20, from Aosong: temperature and humidity."""
from time import sleep

from smbus2 import SMBus, i2c_msg


def setup(bus, address):
    # Calibrate it, if it is not yet.
    if not bus.read_byte(address) & 0x08:
        bus.write_i2c_block_data(address, 0xBE, [0x08, 0x00])
        sleep(0.01)


def read(bus, address):
    # Measure once, then read a status byte and two values of 20 bits.
    bus.write_i2c_block_data(address, 0xAC, [0x33, 0x00])
    sleep(0.08)
    answer = i2c_msg.read(address, 6)
    bus.i2c_rdwr(answer)
    data = list(answer)
    humidity = (data[1] << 12 | data[2] << 4 | data[3] >> 4) / 1048576 * 100
    temperature = ((data[3] & 0x0F) << 16 | data[4] << 8 | data[5]) / 1048576 * 200 - 50
    return temperature, humidity
