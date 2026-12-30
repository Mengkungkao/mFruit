"""An I2C bus made up for tests: smbus2.SMBus with sensors on it that answer as
the real ones do, with the numbers from their data sheets. An address with
nothing at it answers as an empty bus does: OSError 121, Remote I/O error."""

import struct


class Registers:
    """A chip with registers, such as a BME280."""

    def __init__(self, registers):
        self.registers = dict(registers)
        self.at = 0

    def write(self, data):
        if data:
            self.at = data[0]
            for i, byte in enumerate(data[1:]):
                self.registers[self.at + i] = byte

    def read(self, length):
        return [self.registers.get(self.at + i, 0) for i in range(length)]


def _bosch(chip):
    # The example of the BMP280 data sheet: 25.08 °C, 1006.53 hPa.
    trim = struct.pack("<HhhHhhhhhhhh", 27504, 26435, -1000, 36477, -10685, 3024, 2855, 140, -7, 15500, -14600, 6000)
    registers = {0x88 + i: byte for i, byte in enumerate(trim)}
    registers[0xD0] = chip
    data = (415148 << 4).to_bytes(3, "big") + (519888 << 4).to_bytes(3, "big") + (27000).to_bytes(2, "big")
    registers.update({0xF7 + i: byte for i, byte in enumerate(data)})
    return registers


def bmp280():
    return Registers(_bosch(0x58))


def bme280():
    # Its humidity sensor's trimming, of the usual size.
    registers = _bosch(0x60)
    registers[0xA1] = 75
    registers.update({0xE1 + i: byte for i, byte in enumerate(struct.pack("<h", 362))})
    registers.update({0xE3: 0, 0xE4: 313 >> 4, 0xE5: (50 & 0x0F) << 4 | 313 & 0x0F, 0xE6: 50 >> 4, 0xE7: 30})
    return Registers(registers)


class Sht31:
    """25.0 °C and 50 %. It does not answer a read before it has measured."""

    measured = False

    def write(self, data):
        if data == [0x24, 0x00]:
            self.measured = True

    def read(self, length):
        if not self.measured:
            raise OSError(121, "Remote I/O error")
        self.measured = False
        return [0x66, 0x66, 0x93, 0x80, 0x00, 0xA2][:length]


class Aht20:
    """25.0 °C and 50 %, once it is calibrated and has measured."""

    def __init__(self):
        self.calibrated = self.measured = False

    def write(self, data):
        if data == [0xBE, 0x08, 0x00]:
            self.calibrated = True
        if data == [0xAC, 0x33, 0x00]:
            self.measured = self.calibrated

    def read(self, length):
        status = 0x18 if self.calibrated else 0x10
        return [status, *([0x80, 0x00, 0x06, 0x00, 0x00] if self.measured else [0] * 5), 0][:length]


class Bh1750:
    """The example of its data sheet: 0x8390 is 28067 lx."""

    measured = False

    def write(self, data):
        if data == [0x20]:
            self.measured = True

    def read(self, length):
        return ([0x83, 0x90] if self.measured else [0, 0])[:length]


class Mpu6050(Registers):
    """Held at an angle and turning. Asleep until it is woken: all zeros."""

    def __init__(self):
        super().__init__({0x75: 0x68, 0x6B: 0x40})

    def read(self, length):
        if self.at == 0x3B and not self.registers[0x6B] & 0x40:
            return list(struct.pack(">7h", 8192, -4096, 16384, -3920, 1310, -655, 0))[:length]
        return super().read(length)


class Unknown:
    """Something that is no sensor, and notes what is written to it."""

    def __init__(self):
        self.written = []

    def write(self, data):
        self.written.append(data)

    def read(self, length):
        return [0] * length


class Bus:
    """What is wired to the bus: {address: chip}. Give it to smbus2 with
    monkeypatch.setattr(smbus2, "SMBus", bus.open)."""

    def __init__(self, chips=None):
        self.chips = dict(chips or {})
        self.opened = []

    def open(self, number=None, force=False):
        self.opened.append(number)
        return SMBus(self)

    def chip(self, address):
        if address not in self.chips:
            raise OSError(121, "Remote I/O error")
        return self.chips[address]


class SMBus:
    """The methods of smbus2.SMBus that anything here uses."""

    def __init__(self, bus):
        self.bus = bus

    def __enter__(self):
        return self

    def __exit__(self, *_):
        self.close()

    def close(self):
        pass

    def write_quick(self, address):
        self.bus.chip(address)

    def read_byte(self, address):
        return self.bus.chip(address).read(1)[0]

    def write_byte(self, address, value):
        self.bus.chip(address).write([value])

    def read_byte_data(self, address, register):
        return self.read_i2c_block_data(address, register, 1)[0]

    def read_word_data(self, address, register):
        low, high = self.read_i2c_block_data(address, register, 2)
        return low | high << 8

    def write_byte_data(self, address, register, value):
        self.bus.chip(address).write([register, value])

    def read_i2c_block_data(self, address, register, length):
        chip = self.bus.chip(address)
        chip.write([register])
        return chip.read(length)

    def write_i2c_block_data(self, address, register, data):
        self.bus.chip(address).write([register, *data])

    def i2c_rdwr(self, *messages):
        for message in messages:
            chip = self.bus.chip(message.addr)
            if message.flags & 1:
                for i, byte in enumerate(chip.read(message.len)):
                    message.buf[i] = bytes([byte])
            else:
                chip.write(list(message))
