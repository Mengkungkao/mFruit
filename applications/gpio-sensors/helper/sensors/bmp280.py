"""BMP280, from Bosch: temperature and air pressure. The formulas are those of
its data sheet, section 8.1, in floating point."""
from struct import unpack
from time import sleep

from smbus2 import SMBus


def setup(bus, address):
    # Measure all the time.
    bus.write_byte_data(address, 0xF4, 0x27)
    sleep(0.1)


def read(bus, address):
    # The numbers this sensor was trimmed with in the factory.
    trim = bytes(bus.read_i2c_block_data(address, 0x88, 24))
    t1, t2, t3, p1, p2, p3, p4, p5, p6, p7, p8, p9 = unpack("<HhhHhhhhhhhh", trim)
    data = bus.read_i2c_block_data(address, 0xF7, 6)
    raw_pressure = data[0] << 12 | data[1] << 4 | data[2] >> 4
    raw_temperature = data[3] << 12 | data[4] << 4 | data[5] >> 4

    fine = (raw_temperature / 16384 - t1 / 1024) * t2
    fine += (raw_temperature / 131072 - t1 / 8192) ** 2 * t3
    temperature = fine / 5120

    a = fine / 2 - 64000
    b = (a * a * p6 / 32768 + a * p5 * 2) / 4 + p4 * 65536
    a = (1 + (p3 * a * a / 524288 + p2 * a) / 524288 / 32768) * p1
    pressure = (1048576 - raw_pressure - b / 4096) * 6250 / a
    a = p9 * pressure * pressure / 2147483648
    b = pressure * p8 / 32768
    pressure += (a + b + p7) / 16
    return temperature, pressure / 100
