"""SHT31, from Sensirion: temperature and humidity. SHT30 and SHT35 answer the
same way."""
from time import sleep

from smbus2 import SMBus, i2c_msg


def setup(bus, address):
    pass


def read(bus, address):
    # Measure once, then read two bytes and a checksum for each value.
    bus.write_i2c_block_data(address, 0x24, [0x00])
    sleep(0.02)
    answer = i2c_msg.read(address, 6)
    bus.i2c_rdwr(answer)
    data = list(answer)
    temperature = -45 + 175 * (data[0] << 8 | data[1]) / 65535
    humidity = 100 * (data[3] << 8 | data[4]) / 65535
    return temperature, humidity
