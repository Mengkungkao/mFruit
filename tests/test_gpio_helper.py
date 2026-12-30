"""The helper of GPIO & Sensors (applications/gpio-sensors/helper): what drives
the pins with GPIO Zero, scans I2C, reads sensors, and writes the programs for
Thonny. No real pin and no real bus: GPIO Zero's mock pins, and the made-up
sensors of fakei2c.py. Every program it can write is run here, unchanged."""

import math
import os
import re
import signal
import struct
import subprocess
import sys
import threading
import time
from importlib.metadata import version
from pathlib import Path

import pytest

gpiozero = pytest.importorskip("gpiozero")
smbus2 = pytest.importorskip("smbus2")
pytest.importorskip("bme280")

import fakei2c  # noqa: E402
from gpiozero.pins.mock import MockFactory, MockPWMPin  # noqa: E402

# RPi.bme280 asks Python for the time in an old way.
pytestmark = pytest.mark.filterwarnings("ignore:datetime.datetime.utcnow:DeprecationWarning")

REPO = Path(__file__).resolve().parent.parent
# The session test has the installed one here.
HELPER = Path(os.environ.get("MFRUIT_GPIO_HELPER", REPO / "applications" / "gpio-sensors" / "helper"))
sys.path.insert(0, str(HELPER))

import programs  # noqa: E402
import sensors  # noqa: E402

CHIPS = {"BME280": (0x76, fakei2c.bme280), "BMP280": (0x77, fakei2c.bmp280), "SHT31": (0x44, fakei2c.Sht31),
         "AHT20": (0x38, fakei2c.Aht20), "BH1750": (0x23, fakei2c.Bh1750),
         "MPU6050": (0x68, fakei2c.Mpu6050)}
# What each says with the numbers of fakei2c.py.
READINGS = {"BME280": [25.08, None, 1006.53], "BMP280": [25.08, 1006.53], "SHT31": [25.0, 50.0],
            "AHT20": [25.0, 50.0], "BH1750": [28066.7],
            "MPU6050": [0.5, -0.25, 1.0, 10.0, -5.0, 0.0, 25.0]}


class Stop(Exception):
    """The person clicks Stop in Thonny."""


@pytest.fixture
def factory(monkeypatch):
    factory = MockFactory(pin_class=MockPWMPin)
    factory._res_lock = threading.RLock()
    monkeypatch.setattr(gpiozero.Device, "pin_factory", factory)
    yield factory
    factory.reset()


def run(program, monkeypatch, then=lambda: None, loops=2):
    """Runs a program as Thonny would, until it has waited `loops` times or
    pauses; `then` is called at the pause, with the program's names."""
    names = {"__name__": "__main__"}
    waits = []

    def sleep(seconds):
        waits.append(seconds)
        if waits.count(1) >= loops:
            raise Stop

    def pause():
        then(names)
        raise Stop

    monkeypatch.setattr(time, "sleep", sleep)
    monkeypatch.setattr(signal, "pause", pause)
    with pytest.raises(Stop):
        exec(compile(program, "program.py", "exec"), names)
    return names


# The sensors ------------------------------------------------------------------------

@pytest.mark.parametrize("name", CHIPS)
def test_sensor_reads_the_data_sheets_numbers(name, monkeypatch):
    address, chip = CHIPS[name]
    sensor = sensors.SENSORS[name]
    assert address in sensor.addresses
    monkeypatch.setattr(time, "sleep", lambda seconds: None)
    with fakei2c.Bus({address: chip()}).open(1) as bus:
        assert sensors.identify(bus, address) == name
        code = sensor.code()
        code.setup(bus, address)
        for _ in range(2):
            values = sensors.values(code.read(bus, address))
            assert len(values) == len(sensor.values)
            for value, expected in zip(values, READINGS[name]):
                if expected is None:
                    assert 0 < value < 100
                else:
                    assert value == pytest.approx(expected, abs=0.05)


def test_two_sensors_with_one_address_are_told_apart():
    assert sensors.at(0x76) == ["BME280", "BMP280"] == sensors.at(0x77)
    assert sensors.at(0x44) == ["SHT31"] and sensors.at(0x75) == []
    for chip, name in ((fakei2c.bme280, "BME280"), (fakei2c.bmp280, "BMP280")):
        with fakei2c.Bus({0x76: chip()}).open(1) as bus:
            assert sensors.identify(bus, 0x76) == name
    # Something else at the address of both.
    with fakei2c.Bus({0x76: fakei2c.Unknown()}).open(1) as bus:
        assert sensors.identify(bus, 0x76) is None


def test_no_two_sensors_claim_an_address_that_nothing_tells_apart():
    for address in range(0x80):
        names = sensors.at(address)
        assert len(names) < 2 or all(sensors.SENSORS[n].chip is not None for n in names), hex(address)


# The programs -----------------------------------------------------------------------

def test_every_program_is_short_plain_and_ends_with_a_line(factory):
    for file, text in every_program():
        assert re.fullmatch(r"[a-z][a-z0-9_]*\.py", file), file
        # A program with a library's name would be imported in its place.
        assert file[:-3] not in ("gpiozero", "smbus2", "bme280", "signal", "time", "struct"), file
        assert text.startswith("# ") and text.endswith("\n") and "\t" not in text, file
        assert max(map(len, text.splitlines())) <= 88 and '"""' not in text, file
        # RPi.GPIO does not work on a Raspberry Pi 5.
        assert "RPi" not in text and "gpiochip" not in text and "/dev/" not in text, file


def every_program():
    yield programs.output(17, True)
    yield programs.output(17, False)
    yield programs.blink(17, 0.5, 0.5)
    yield programs.pwm(18, 0.4)
    for pull in ("up", "down", "none"):
        yield programs.digital_input(4, pull)
    yield programs.scan(1)
    for name, (address, _) in CHIPS.items():
        yield programs.sensor(name, 1, address)


def test_programs_say_the_same_thing_twice():
    assert list(every_program()) == list(every_program())


@pytest.mark.parametrize("on", [True, False])
def test_led_program(on, factory, monkeypatch):
    file, text = programs.output(17, on)
    assert file == "led_gpio17.py"
    pin = factory.pin(17)
    run(text, monkeypatch, lambda names: check(pin.function == "output" and bool(pin.state) == on))


def check(condition):
    assert condition


def test_led_program_does_not_promise_that_the_led_goes_off():
    """Thonny's Stop button kills the program, and Raspberry Pi OS's kernel
    then leaves the pin as it was (persist_gpio_outputs)."""
    _, on = programs.output(17, True)
    assert on.startswith("# Turn on an LED on GPIO17. It can stay on after you stop the program.\n")
    _, off = programs.output(17, False)
    assert off.startswith("# Turn off an LED on GPIO17.\n")


def test_blink_program(factory, monkeypatch):
    file, text = programs.blink(17, 0.05, 0.05)
    assert file == "blink_gpio17.py" and "led.blink(on_time=0.05, off_time=0.05)" in text
    real = time.sleep

    def watch(names):
        states = set()
        deadline = time.monotonic() + 5
        while states != {False, True} and time.monotonic() < deadline:
            states.add(bool(factory.pin(17).state))
            real(0.01)
        assert states == {False, True}
        names["led"].close()

    run(text, monkeypatch, watch)


def test_pwm_program(factory, monkeypatch):
    file, text = programs.pwm(18, 0.4)
    assert file == "dim_gpio18.py"
    run(text, monkeypatch, lambda names: check(factory.pin(18).state == pytest.approx(0.4)))


@pytest.mark.parametrize("pull,at_rest", [("up", 1), ("down", 0), ("none", None)])
def test_input_program(pull, at_rest, factory, monkeypatch, capsys):
    file, text = programs.digital_input(4, pull)
    assert file == ("input_gpio4.py" if pull == "none" else "button_gpio4.py")

    def press(_):
        pin = factory.pin(4)
        assert pin.function == "input" and pin.pull == {"none": "floating"}.get(pull, pull)
        # A button connects the pin with the other side.
        first = pin.drive_low if pull == "up" else pin.drive_high
        second = pin.drive_high if pull == "up" else pin.drive_low
        first()
        second()

    run(text, monkeypatch, press)
    words = ("High", "Low") if pull == "none" else ("Pressed", "Released")
    assert capsys.readouterr().out.split() == list(words)


def test_scan_program(monkeypatch, capsys):
    file, text = programs.scan(1)
    assert file == "scan_i2c.py"
    chips = {0x50: fakei2c.Unknown(), **{address: chip() for address, chip in CHIPS.values()}}
    bus = fakei2c.Bus(chips)
    monkeypatch.setattr(smbus2, "SMBus", bus.open)
    exec(compile(text, file, "exec"), {})
    assert bus.opened == [1]
    assert re.findall(r"0x(\w\w)", capsys.readouterr().out) == [f"{a:02x}" for a in sorted(chips)]
    # Nothing was written to any of them.
    assert chips[0x50].written == []


@pytest.mark.parametrize("name", CHIPS)
def test_sensor_program(name, monkeypatch, capsys):
    address, chip = CHIPS[name]
    file, text = programs.sensor(name, 1, address)
    assert file == f"read_{name.lower()}.py" and f"address = 0x{address:02x}" in text
    bus = fakei2c.Bus({address: chip()})
    monkeypatch.setattr(smbus2, "SMBus", bus.open)
    run(text, monkeypatch, loops=3)
    lines = capsys.readouterr().out.splitlines()
    assert bus.opened == [1] and len(lines) == 3 and len(set(lines)) == 1
    numbers = [float(n) for n in re.findall(r"-?\d+(?:\.\d+)?", lines[0])]
    for number, expected in zip(numbers, READINGS[name], strict=True):
        assert expected is None or number == pytest.approx(expected, abs=0.6)
    for value in sensors.SENSORS[name].values:
        assert value.unit in lines[0]
    # It is the file that the app itself reads the sensor with.
    source = (HELPER / "sensors" / f"{name.lower()}.py").read_text()
    assert source.split('"""\n', 1)[1].strip() in text


def test_programs_compile_with_this_python(tmp_path):
    for file, text in every_program():
        (tmp_path / file).write_text(text)
    done = subprocess.run([sys.executable, "-W", "error", "-m", "compileall", "-q", str(tmp_path)],
                          capture_output=True, text=True)
    assert done.returncode == 0, done.stdout + done.stderr


# The pins ---------------------------------------------------------------------------

import i2c  # noqa: E402
import look  # noqa: E402
import motion  # noqa: E402
import pins  # noqa: E402
import rule  # noqa: E402

# `pinctrl get` on the Raspberry Pi 4B of the owner, 2026-12-29, and as it is
# on a Raspberry Pi 5.
PINCTRL = """\
 0: ip    pu | hi // ID_SDA/GPIO0 = input
 2: a0    pu | hi // GPIO2 = SDA1
 7: op -- pu | hi // GPIO7 = output
14: a5    pn | hi // GPIO14 = TXD1
17: ip    pd | lo // GPIO17 = input
18: op dh pd | hi // GPIO18 = output
22: no    pd | -- // GPIO22 = none
"""


class Lines:
    """Who has the pins, as the kernel says it."""

    def __init__(self, users=None):
        self.users = dict(users or {})

    def user(self, gpio):
        return self.users.get(gpio, "")


class Said(list):
    """What the helper says, and waiting for it."""

    def __call__(self, event, **more):
        self.append({"event": event, **more})

    def of(self, event):
        return [line for line in self if line["event"] == event]

    def wait(self, event, count=1, seconds=5):
        deadline = time.monotonic() + seconds
        while len(self.of(event)) < count:
            assert time.monotonic() < deadline, (event, count, list(self))
            time.sleep(0.01)
        return self.of(event)[count - 1]


@pytest.fixture
def pinctrl(tmp_path, monkeypatch):
    """A stand-in for pinctrl, which says what is in the file."""
    says = tmp_path / "pins.txt"
    says.write_text(PINCTRL)
    program = tmp_path / "pinctrl"
    program.write_text(f'#!/bin/sh\necho "$@" >> {tmp_path}/asked\ncat {says}\n')
    program.chmod(0o755)
    monkeypatch.setattr(look, "PINCTRL", str(program))
    return says


def test_reads_what_pinctrl_says(pinctrl, tmp_path):
    looking = look.Look(Said(), Lines({2: "kernel", 7: "spi0 CS1"}))
    pins_ = looking.read([0, 2, 7, 14, 17, 18, 22])
    assert (tmp_path / "asked").read_text() == "get 0,2,7,14,17,18,22\n"
    assert pins_[2] == {"level": 1, "mode": "other", "function": "SDA1", "user": "kernel"}
    assert pins_[7] == {"level": 1, "mode": "output", "function": "", "user": "spi0 CS1"}
    assert pins_[14] == {"level": 1, "mode": "other", "function": "TXD1", "user": ""}
    assert pins_[17] == {"level": 0, "mode": "input", "function": "", "user": ""}
    assert pins_[18]["level"] == 1 and pins_[18]["mode"] == "output"
    assert pins_[22] == {"level": None, "mode": "none", "function": "", "user": ""}


def test_watching_says_only_what_changed(pinctrl):
    said, lines = Said(), Lines()
    looking = look.Look(said, lines, every=0.02)
    looking.watch([2, 17])
    try:
        first = said.wait("pins")["pins"]
        assert set(first) == {2, 17}
        time.sleep(0.15)
        assert len(said.of("pins")) == 1
        pinctrl.write_text(PINCTRL.replace("ip    pd | lo // GPIO17", "ip    pd | hi // GPIO17"))
        assert said.wait("pins", 2)["pins"] == {17: {"level": 1, "mode": "input", "function": "", "user": ""}}
        lines.users[17] = "lg"
        assert said.wait("pins", 3)["pins"][17]["user"] == "lg"
        # An edge that GPIO Zero saw is told at once, and only if it is news.
        looking.edge(17, 0)
        assert said.wait("pins", 4)["pins"][17]["level"] == 0
    finally:
        looking.watch([])
    time.sleep(0.05)
    count = len(said)
    time.sleep(0.1)
    assert len(said) == count


def test_a_broken_pinctrl_is_told_once(tmp_path, monkeypatch):
    monkeypatch.setattr(look, "PINCTRL", str(tmp_path / "none"))
    said = Said()
    looking = look.Look(said, Lines(), every=0.02)
    looking.watch([17])
    try:
        said.wait("look-failed")
        time.sleep(0.1)
        assert len(said) == 1
    finally:
        looking.watch([])


@pytest.fixture
def bench(factory, pinctrl):
    """The pins, on GPIO Zero's mock pins, and what they said."""
    said, lines = Said(), Lines({2: "kernel"})
    # It looks once: what is said after that is from GPIO Zero's edges.
    bench = pins.Pins(said, look.Look(said, lines, every=60), factory)
    bench.lines = lines
    yield bench, said
    bench.close()


def test_output_and_blink(bench, factory):
    pins_, said = bench
    pin = factory.pin(17)
    pins_.output(17, True)
    assert pin.function == "output" and pin.state == 1
    line = said[-1]
    file, program = programs.output(17, True)
    assert line == {"event": "pin", "gpio": 17, "as": "output", "on": True, "file": file, "program": program}
    pins_.output(17, False)
    assert pin.state == 0 and said[-1]["on"] is False
    pins_.blink(17, 0.02, 0.02)
    assert said[-1]["as"] == "blink" and said[-1]["on_time"] == 0.02
    seen = set()
    deadline = time.monotonic() + 5
    while seen != {0, 1} and time.monotonic() < deadline:
        seen.add(int(pin.state))
    assert seen == {0, 1}
    # Back to a steady light: it does not go on blinking.
    pins_.output(17, True)
    time.sleep(0.1)
    assert pin.state == 1
    pins_.release(17)
    assert pin.function == "input" and said[-1] == {"event": "released", "gpio": 17}


def test_pwm(bench, factory):
    pins_, said = bench
    pins_.pwm(18, 0.4)
    assert factory.pin(18).state == pytest.approx(0.4) and said[-1]["value"] == 0.4
    pins_.pwm(18, 1.0)
    assert factory.pin(18).state == 1
    # An LED that was only on or off can be dimmed, and back.
    pins_.output(18, True)
    assert said[-1]["as"] == "output" and factory.pin(18).frequency is None
    pins_.pwm(18, 0.25)
    assert factory.pin(18).state == pytest.approx(0.25)


@pytest.mark.parametrize("pull", ["up", "down", "none"])
def test_input(pull, bench, factory):
    pins_, said = bench
    pins_.look.watch([17])
    said.wait("pins")
    pins_.input(17, pull)
    pin = factory.pin(17)
    assert pin.function == "input" and pin.pull == {"none": "floating"}.get(pull, pull)
    assert said.of("pin")[-1]["pull"] == pull
    # The level itself, not whether a button is pressed.
    pin.drive_high()
    pin.drive_low()
    pin.drive_high()
    assert said.of("pins")[-1]["pins"][17]["level"] == 1
    pin.drive_low()
    assert said.of("pins")[-1]["pins"][17]["level"] == 0


def test_a_pin_that_something_else_has_is_left_alone(bench, factory):
    pins_, said = bench
    # I2C has GPIO2, the serial port GPIO14, and a program took GPIO17 since.
    pins_.lines.users[17] = "lg"
    for gpio in (2, 14, 17):
        pins_.output(gpio, True)
        assert said[-1] == {"event": "refused", "gpio": gpio, "why": "busy"}
        assert factory.pin(gpio).function == "input"
    del pins_.lines.users[17]
    pins_.output(17, True)
    assert said[-1]["event"] == "pin"


def test_end_switches_everything_off(bench, factory):
    pins_, said = bench
    pins_.output(17, True)
    pins_.blink(18, 0.02, 0.02)
    pins_.close()
    assert factory.pin(17).function == factory.pin(18).function == "input"


class Chip:
    """lgpio's functions with a chip of the test's: which lines are claimed."""

    def __init__(self, module, monkeypatch):
        self.claimed, self.busy = {}, set()
        self.lgpio = module
        for name in ("gpiochip_open", "gpiochip_close", "gpio_claim_input", "gpio_claim_output", "gpio_claim_alert",
                     "gpio_free", "gpio_get_mode", "gpio_read", "gpio_write", "tx_pwm", "gpio_set_debounce_micros"):
            monkeypatch.setattr(module, name, getattr(self, name))

    def _claim(self, gpio, mode):
        if gpio in self.busy:
            raise self.lgpio.error("'GPIO busy'")
        self.claimed[gpio] = mode
        return 0

    def gpiochip_open(self, number):
        return 1

    def gpiochip_close(self, handle):
        self.claimed.clear()

    def gpio_claim_input(self, handle, gpio, flags=0):
        return self._claim(gpio, "input")

    def gpio_claim_output(self, handle, gpio, level=0, flags=0):
        return self._claim(gpio, "output")

    def gpio_claim_alert(self, handle, gpio, edges, flags=0, notify=None):
        return self._claim(gpio, "input")

    def gpio_free(self, handle, gpio):
        del self.claimed[gpio]
        return 0

    def gpio_get_mode(self, handle, gpio):
        return 2 if self.claimed.get(gpio) == "output" else 0

    def gpio_read(self, handle, gpio):
        return 0

    def gpio_write(self, handle, gpio, level):
        assert self.claimed[gpio] == "output"
        return 0

    def tx_pwm(self, handle, gpio, frequency, duty, *more):
        return 0

    def gpio_set_debounce_micros(self, handle, gpio, micros):
        return 0


@pytest.fixture
def chip(tmp_path, monkeypatch):
    """GPIO Zero's own code for lgpio, on a made-up chip."""
    monkeypatch.chdir(tmp_path)
    monkeypatch.setenv("LG_WD", str(tmp_path))
    lgpio = pytest.importorskip("lgpio")
    if version("gpiozero").startswith("1."):
        pytest.skip("GPIO Zero 1 keeps its pins in another way; the package needs 2")
    chip = Chip(lgpio, monkeypatch)
    # A Raspberry Pi 4 Model B, revision 1.5.
    monkeypatch.setattr("gpiozero.pins.local.get_pi_revision", lambda: 0xC03115)
    yield chip


def test_letting_go_of_a_pin_lets_another_program_have_it(chip, pinctrl):
    """GPIO Zero's close() keeps the pin claimed until the program ends, so a
    program in Thonny would hear "GPIO busy"."""
    said = Said()
    factory = pins.make_factory()
    kept = gpiozero.LED(5, pin_factory=factory)
    kept.close()
    assert 5 in chip.claimed, "GPIO Zero frees pins itself now: Factory.let_go can go"
    bench = pins.Pins(said, look.Look(said, Lines()), factory)
    bench.output(17, True)
    bench.pwm(18, 0.5)
    bench.input(22, "up")
    assert {17, 18, 22} <= set(chip.claimed)
    bench.release(17)
    assert 17 not in chip.claimed and {18, 22} <= set(chip.claimed)
    bench.release(18)
    bench.release(22)
    assert set(chip.claimed) == {5}
    # And it can have it again.
    bench.blink(17, 0.5, 0.5)
    assert said[-1]["event"] == "pin" and chip.claimed[17] == "output"
    bench.close()
    assert chip.claimed == {}


def test_a_pin_that_was_taken_a_moment_ago(chip, pinctrl):
    """The kernel said it was free, and the claim still fails."""
    said = Said()
    bench = pins.Pins(said, look.Look(said, Lines()), pins.make_factory())
    chip.busy.add(17)
    bench.output(17, True)
    assert said[-1] == {"event": "refused", "gpio": 17, "why": "busy"}
    chip.busy.clear()
    bench.output(17, True)
    assert said[-1]["event"] == "pin"
    bench.close()


def test_no_chip_number_and_no_rpi_gpio():
    for path in HELPER.rglob("*.py"):
        text = path.read_text()
        assert not re.search(r"gpiochip\d|import RPi|from RPi|/dev/i2c", text), path


# I2C --------------------------------------------------------------------------------

I2CDETECT = """\
     0  1  2  3  4  5  6  7  8  9  a  b  c  d  e  f
00:                         -- -- -- -- -- -- -- -- 
10: -- -- -- -- -- -- -- -- -- -- -- -- -- -- -- -- 
20: -- -- -- 23 -- -- -- -- -- -- -- -- -- -- -- -- 
30: -- -- -- -- -- -- -- -- -- -- -- -- -- -- -- -- 
40: -- -- -- -- -- -- -- -- -- -- -- -- -- -- -- -- 
50: -- -- -- -- -- -- -- -- -- -- -- -- -- -- -- -- 
60: -- -- -- -- -- -- -- -- UU -- -- -- -- -- -- -- 
70: -- -- -- -- -- 75 76 --                         
"""


def i2cdetect(tmp_path, monkeypatch, script):
    program = tmp_path / "i2cdetect"
    program.write_text("#!/bin/sh\n" + script)
    program.chmod(0o755)
    monkeypatch.setattr(i2c, "I2CDETECT", str(program))


def test_scan(tmp_path, monkeypatch):
    (tmp_path / "table").write_text(I2CDETECT)
    i2cdetect(tmp_path, monkeypatch, f'echo "$@" > {tmp_path}/asked; cat {tmp_path}/table')
    said = Said()
    i2c.scan(said, 1)
    assert (tmp_path / "asked").read_text() == "-y 1\n"
    [line] = said
    assert line["event"] == "found" and line["bus"] == 1
    assert line["devices"] == [
        {"address": 0x23, "sensors": ["BH1750"], "used": False, "values": 1, "turns": False},
        {"address": 0x68, "sensors": ["MPU6050"], "used": True, "values": 7, "turns": True},
        {"address": 0x75, "sensors": [], "used": False, "values": 0, "turns": False},
        {"address": 0x76, "sensors": ["BME280", "BMP280"], "used": False, "values": 3, "turns": False}]
    assert (line["file"], line["program"]) == programs.scan(1)


@pytest.mark.parametrize("script,why", [
    ('echo "Error: Could not open file \\`/dev/i2c-1\': Permission denied" >&2; exit 1', "denied"),
    ('echo "Error: Could not open file \\`/dev/i2c-1\' or \\`/dev/i2c/1\': No such file or directory" >&2; exit 1',
     "no-bus"),
    ("echo no >&2; exit 1", "error"), ("exec sleep 10", "stuck")])
def test_scan_that_fails(script, why, tmp_path, monkeypatch):
    i2cdetect(tmp_path, monkeypatch, script)
    monkeypatch.setattr(i2c, "SCAN_SECONDS", 0.5)
    said = Said()
    i2c.scan(said, 1)
    assert [line["event"] for line in said] == ["scan-failed"] and said[0]["why"] == why


def test_scan_without_i2c_tools(tmp_path, monkeypatch):
    monkeypatch.setattr(i2c, "I2CDETECT", str(tmp_path / "none"))
    said = Said()
    i2c.scan(said, 1)
    assert said[0]["why"] == "error"


def test_reads_a_sensor_that_is_pulled_out_and_put_back(monkeypatch):
    bus = fakei2c.Bus({0x76: fakei2c.bme280()})
    monkeypatch.setattr(smbus2, "SMBus", bus.open)
    said = Said()
    reader = i2c.Reader(said, every=0.02)
    reader.start(1, 0x76)
    try:
        assert said.wait("sensor") == {"event": "sensor", "address": 0x76, "sensor": "BME280", "calibrates": False,
                                       **dict(zip(("file", "program"), programs.sensor("BME280", 1, 0x76)))}
        reading = said.wait("reading")
        assert reading["address"] == 0x76
        assert reading["values"][0] == {"name": "Temperature", "value": "25.1", "unit": "°C"}
        assert [v["name"] for v in reading["values"]] == ["Temperature", "Humidity", "Pressure"]
        chip = bus.chips.pop(0x76)
        assert said.wait("sensor-failed") == {"event": "sensor-failed", "address": 0x76, "why": "gone"}
        time.sleep(0.1)
        assert len(said.of("sensor-failed")) == 1
        count = len(said.of("reading"))
        bus.chips[0x76] = chip
        said.wait("reading", count + 1)
        # Another one takes its place.
        bus.chips[0x44] = fakei2c.Sht31()
        known = len(said.of("sensor"))
        reader.start(1, 0x44)
        assert said.wait("sensor", known + 1)["sensor"] == "SHT31"
    finally:
        reader.stop()
    count = len(said)
    time.sleep(0.1)
    assert len(said) == count


def test_clearing_up_an_old_led_while_a_new_one_is_made(monkeypatch):
    """Python may clear up a closed device at any moment, also while GPIO Zero
    reserves a pin, and that device asks for the same lock. It would wait for
    itself for ever."""
    monkeypatch.setenv("GPIOZERO_PIN_FACTORY", "mock")
    factory = pins.make_factory()
    old = gpiozero.LED(4, pin_factory=factory)

    def both():
        with factory._res_lock:
            old.close()

    thread = threading.Thread(target=both, daemon=True)
    thread.start()
    thread.join(2)
    assert not thread.is_alive()
    # The one for real pins has it too.
    assert "return _patient(Factory())" in Path(pins.__file__).read_text()


# Turning ----------------------------------------------------------------------------

class Gyro(fakei2c.Mpu6050):
    """One that is held as the test says: acceleration in g, turning in degrees a
    second."""

    def __init__(self, accel=(0, 0, 1), gyro=(0, 0, 0)):
        super().__init__()
        self.accel, self.gyro = accel, gyro
        self.reads = 0

    def read(self, length):
        if self.at == 0x3B and not self.registers[0x6B] & 0x40:
            self.reads += 1
            numbers = [round(n * 16384) for n in self.accel] + [-3920] + [round(n * 131) for n in self.gyro]
            return list(struct.pack(">7h", *numbers))[:length]
        return super().read(length)


def angles(q):
    """Roll, pitch and heading in degrees."""
    w, x, y, z = q
    return [math.degrees(a) for a in (math.atan2(2 * (w * x + y * z), 1 - 2 * (x * x + y * y)),
                                      math.asin(max(-1, min(1, 2 * (w * y - z * x)))),
                                      math.atan2(2 * (w * z + x * y), 1 - 2 * (y * y + z * z)))]


def test_attitude_starts_as_the_sensor_lies():
    for accel, expected in (((0, 0, 1), (0, 0, 0)), ((0, 1, 0), (90, 0, 0)), ((-0.5, 0, math.sqrt(0.75)), (0, 30, 0)),
                            ((0, 0.5, math.sqrt(0.75)), (30, 0, 0))):
        attitude = motion.Attitude()
        assert angles(attitude.add(accel, (0, 0, 0), 0)) == pytest.approx(expected, abs=0.1)
    # Upside down has no one way to turn, and is still upside down.
    w, x, y, z = motion.Attitude().add((0, 0, -1), (0, 0, 0), 0)
    assert 1 - 2 * (x * x + y * y) == pytest.approx(-1)


def test_attitude_turns_with_the_gyro():
    attitude = motion.Attitude()
    attitude.add((0, 0, 1), (0, 0, 0), 0)
    for _ in range(100):
        q = attitude.add((0, 0, 1), (0, 0, 90), 0.01)
    assert angles(q) == pytest.approx((0, 0, 90), abs=0.5)
    assert sum(n * n for n in q) == pytest.approx(1)


def test_attitude_finds_down_again():
    """A gyro that is a little off does not tip it over: gravity says where
    down is."""
    attitude = motion.Attitude()
    for _ in range(3000):
        q = attitude.add((0, 0, 1), (2, 0, 0), 0.01)
    assert abs(angles(q)[0]) < 2
    # Shaken, or falling, gravity cannot be told: only the gyro counts.
    attitude = motion.Attitude()
    attitude.add((0, 0, 1), (0, 0, 0), 0)
    for _ in range(100):
        q = attitude.add((3, 0, 0), (0, 0, 0), 0.01)
    assert angles(q) == pytest.approx((0, 0, 0), abs=0.1)
    attitude.add((0, 0, 0), (0, 0, 0), 0.01)


@pytest.fixture
def turning(monkeypatch):
    chip = Gyro()
    bus = fakei2c.Bus({0x68: chip})
    monkeypatch.setattr(smbus2, "SMBus", bus.open)
    said = Said()
    reader = i2c.Reader(said, every=0.02, fast=0.002, still=0.05)
    reader.start(1, 0x68)
    said.wait("reading")
    yield reader, chip, said, bus
    reader.stop()


def numbers(reading):
    return [float(value["value"]) for value in reading["values"]]


def test_says_how_a_gyro_is_held(turning):
    reader, chip, said, _ = turning
    q = said.wait("motion")["q"]
    assert len(q) == 4 and angles(q) == pytest.approx((0, 0, 0), abs=1)
    chip.accel = (0, 1, 0)
    reader.start(1, 0x68)
    said.clear()
    assert angles(said.wait("motion", 3)["q"])[0] == pytest.approx(90, abs=1)
    # More often than its numbers, so that it moves smoothly.
    said.wait("reading", 3)
    assert len(said.of("motion")) > len(said.of("reading"))


def test_a_sensor_that_does_not_turn_says_no_motion(monkeypatch):
    monkeypatch.setattr(smbus2, "SMBus", fakei2c.Bus({0x44: fakei2c.Sht31()}).open)
    said = Said()
    reader = i2c.Reader(said, every=0.02)
    reader.start(1, 0x44)
    try:
        said.wait("reading", 2)
        assert said.of("sensor")[0]["calibrates"] is False
        reader.calibrate()
        said.wait("reading", 5)
        assert not said.of("motion") and not said.of("calibrated") and not said.of("calibration-failed")
    finally:
        reader.stop()


def test_calibrates_a_gyro(turning, monkeypatch, capsys):
    reader, chip, said, bus = turning
    assert said.of("sensor")[0]["calibrates"] is True
    chip.accel, chip.gyro = (0.05, -0.03, 1.04), (2, -1, 3)
    said.clear()
    assert numbers(said.wait("reading", 2))[3:6] == pytest.approx([2, -1, 3], abs=0.1)
    reader.calibrate()
    said.wait("calibrated")
    count = len(said.of("reading"))
    assert numbers(said.wait("reading", count + 2))[:6] == pytest.approx([0, 0, 1, 0, 0, 0], abs=0.02)
    # The program does the same, and is told again.
    sensor = said.of("sensor")[-1]
    assert "offsets = (0.05, -0.03, 0.04, 2.0, -1.0, 3.0, 0)" in sensor["program"]
    # It holds when it is read again, and for this sensor only.
    said.clear()
    reader.start(1, 0x68)
    assert said.wait("sensor")["program"] == sensor["program"]
    assert numbers(said.wait("reading"))[2] == pytest.approx(1, abs=0.02)
    reader.stop()
    run(sensor["program"], monkeypatch, loops=2)
    line = capsys.readouterr().out.splitlines()[0]
    found = [float(n) for n in re.findall(r"-?\d+(?:\.\d+)?", line)]
    assert found == pytest.approx([0, 0, 1, 0, 0, 0, 25], abs=0.1)


@pytest.mark.parametrize("accel, gyro, why", [
    ((0, 1, 0), (0, 0, 0), "tilted"), ((0, 0, -1), (0, 0, 0), "tilted"), ((0, 0, 1), None, "moved")])
def test_a_calibration_that_cannot_be_right(accel, gyro, why, turning):
    reader, chip, said, _ = turning
    chip.accel = accel
    if gyro is None:
        # Someone turns it.
        read = chip.read

        def turned(length):
            chip.gyro = (40 * (-1) ** chip.reads, 0, 0)
            return read(length)
        chip.read = turned
    reader.calibrate()
    assert said.wait("calibration-failed") == {"event": "calibration-failed", "address": 0x68, "why": why}
    assert not said.of("calibrated") and "offsets" not in said.of("sensor")[-1]["program"]


def test_a_gyro_pulled_out_while_it_is_calibrated(turning):
    reader, chip, said, bus = turning
    reader.calibrate()
    del bus.chips[0x68]
    said.wait("sensor-failed")
    assert said.wait("calibration-failed")["why"] == "gone"
    bus.chips[0x68] = Gyro()
    said.wait("reading", len(said.of("reading")) + 2)
    assert not said.of("calibrated")
    # Nobody reads: nothing to calibrate.
    reader.stop()
    reader.calibrate()


# A pin that goes with a sensor -------------------------------------------------------

@pytest.fixture
def ruled(bench, monkeypatch):
    """A rule for the light that a BH1750 sees, whose numbers are easy."""
    pins_, said = bench
    light = {"lx": 100.0}
    code = sensors.SENSORS["BH1750"].code()
    bus = fakei2c.Bus({0x23: fakei2c.Bh1750()})
    monkeypatch.setattr(code, "read", lambda _, address: bus.chip(address) and light["lx"])
    monkeypatch.setattr(smbus2, "SMBus", bus.open)
    reader = i2c.Reader(said, every=0.01)
    made = rule.Rule(said, pins_, reader)
    reader.start(1, 0x23)
    said.wait("reading")
    yield made, reader, light, said, bus, pins_
    reader.stop()


def switches(said):
    return [line["on"] for line in said.of("rule")]


def test_a_pin_goes_on_above_a_number(ruled, factory):
    made, reader, light, said, bus, _ = ruled
    made.begin(value=0, above=True, limit=200, gpio=17)
    first = said.wait("rule")
    assert {k: first[k] for k in ("value", "above", "limit", "back", "gpio", "on")} == {
        "value": 0, "above": True, "limit": 200, "back": 195, "gpio": 17, "on": False}
    assert first["file"] == "bh1750_gpio17.py"
    pin = factory.pin(17)
    assert not pin.state
    light["lx"] = 201
    said.wait("rule", 2)
    assert pin.state
    # A little less is not off yet: it does not flicker.
    light["lx"] = 197
    said.wait("reading", len(said.of("reading")) + 5)
    assert pin.state
    light["lx"] = 194
    said.wait("rule", 3)
    assert not pin.state and switches(said) == [False, True, False]
    light["lx"] = 198
    said.wait("reading", len(said.of("reading")) + 5)
    assert not pin.state


def test_a_pin_goes_on_below_a_number(ruled, factory):
    made, reader, light, said, bus, _ = ruled
    made.begin(value=0, above=False, limit=50, gpio=17)
    assert said.wait("rule")["back"] == 55
    light["lx"] = 49
    said.wait("rule", 2)
    light["lx"] = 53
    said.wait("reading", len(said.of("reading")) + 5)
    assert factory.pin(17).state
    light["lx"] = 56
    said.wait("rule", 3)
    assert not factory.pin(17).state


def test_the_pin_goes_off_without_its_sensor(ruled, factory):
    """Nobody knows how warm it is then: a heater must not stay on."""
    made, reader, light, said, bus, _ = ruled
    light["lx"] = 500
    made.begin(value=0, above=True, limit=200, gpio=17)
    said.wait("rule", 2)
    pin = factory.pin(17)
    assert pin.state
    chip = bus.chips.pop(0x23)
    said.wait("rule", 3)
    assert not pin.state
    bus.chips[0x23] = chip
    said.wait("rule", 4)
    assert pin.state
    # Stopped by the person: off, and on again when it goes on.
    reader.stop()
    assert not pin.state and switches(said)[-1] is False
    reader.start(1, 0x23)
    said.wait("rule", 6)
    assert pin.state
    made.end()
    assert said.of("rule-ended") == [{"event": "rule-ended", "why": "asked"}]
    assert said.of("released")[-1]["gpio"] == 17
    made.end()
    assert len(said.of("rule-ended")) == 1
    count = len(said.of("rule"))
    said.wait("reading", len(said.of("reading")) + 5)
    assert len(said.of("rule")) == count


def test_a_rule_that_cannot_have_its_pin(ruled):
    made, reader, light, said, bus, pins_ = ruled
    made.begin(value=0, above=True, limit=200, gpio=2)
    assert said.wait("rule-ended")["why"] == "busy"
    assert not said.of("rule")
    with pytest.raises(ValueError):
        made.begin(value=3, above=True, limit=200, gpio=17)
    reader.stop()
    made.begin(value=0, above=True, limit=200, gpio=17)
    assert said.wait("rule-ended", 2)["why"] == "error"


def test_a_pin_that_the_person_takes_back(ruled, factory):
    made, reader, light, said, bus, _ = ruled
    light["lx"] = 500
    made.begin(value=0, above=True, limit=200, gpio=17)
    said.wait("rule", 2)
    made.taken(4)
    assert not said.of("rule-ended")
    made.taken(17)
    assert said.of("rule-ended") == [{"event": "rule-ended", "why": "pin"}]
    # Whoever took it says what becomes of it.
    assert not said.of("released") and factory.pin(17).state


def test_a_second_rule_takes_the_place_of_the_first(ruled, factory):
    made, reader, light, said, bus, _ = ruled
    light["lx"] = 500
    made.begin(value=0, above=True, limit=200, gpio=17)
    said.wait("rule", 2)
    made.begin(value=0, above=True, limit=200, gpio=18)
    said.wait("rule", 4)
    assert said.of("released")[-1]["gpio"] == 17 and factory.pin(18).state


@pytest.mark.parametrize("above, light, on", [(True, [100, 201, 197, 194], [0, 1, 1, 0]),
                                              (False, [300, 199, 203, 206], [0, 1, 1, 0])])
def test_the_rules_program_does_the_same(above, light, on, factory, monkeypatch, capsys):
    file, text = programs.sensor("BH1750", 1, 0x23, rule=programs.When(0, above, 200, 195 if above else 205, 17))
    assert file == "bh1750_gpio17.py"
    assert text.startswith("# Turn GPIO17 on with the BH1750 sensor") and text.endswith("\n")
    chip = fakei2c.Bh1750()
    monkeypatch.setattr(smbus2, "SMBus", fakei2c.Bus({0x23: chip}).open)
    numbers_, states = iter(light), []
    text = text.replace("light = read(bus, address)", "light = next(numbers)")
    names = {"__name__": "__main__", "numbers": numbers_}

    def sleep(seconds):
        if seconds == 1:
            states.append(int(factory.pin(17).state))
            if len(states) == len(light):
                raise Stop

    monkeypatch.setattr(time, "sleep", sleep)
    with pytest.raises(Stop):
        exec(compile(text, file, "exec"), names)
    assert states == on


def test_the_helper_ends_a_rule_when_its_pin_is_used(helper):
    """No sensor here: that the words arrive, and that a rule needs one."""
    helper.hear("ready")
    helper.tell(do="rule", value=0, above=True, limit=30, gpio=17)
    assert helper.hear("rule-ended")["why"] == "error"
    helper.tell(do="rule")
    helper.tell(do="output", gpio=17, on=True)
    assert helper.hear("pin")["on"] is True


@pytest.mark.parametrize("address", [0x75, 0x76])
def test_what_is_no_sensor_is_not_read(address, monkeypatch):
    chip = fakei2c.Unknown()
    monkeypatch.setattr(smbus2, "SMBus", fakei2c.Bus({address: chip}).open)
    said = Said()
    reader = i2c.Reader(said, every=0.02)
    reader.start(1, address)
    try:
        assert said.wait("sensor-failed") == {"event": "sensor-failed", "address": address, "why": "unknown"}
        time.sleep(0.05)
        assert len(said) == 1
        # At most the register with the chip's number was asked for.
        assert all(data == [0xD0] for data in chip.written)
    finally:
        reader.stop()


# The program ------------------------------------------------------------------------

@pytest.fixture
def helper(tmp_path, pinctrl):
    """The helper itself, as the app starts it, on mock pins."""
    import json

    (tmp_path / "table").write_text(I2CDETECT)
    (tmp_path / "i2cdetect").write_text(f"#!/bin/sh\ncat {tmp_path}/table\n")
    (tmp_path / "i2cdetect").chmod(0o755)
    process = subprocess.Popen(
        [sys.executable, "-I", str(HELPER / "helper.py")], stdin=subprocess.PIPE, stdout=subprocess.PIPE,
        stderr=subprocess.PIPE, text=True, bufsize=1,
        env={**os.environ, "GPIOZERO_PIN_FACTORY": "mock", "MFRUIT_GPIO_TOOLS": str(tmp_path),
             "XDG_RUNTIME_DIR": str(tmp_path)})

    class Talk:
        def tell(self, **line):
            process.stdin.write(json.dumps(line) + "\n")

        def hear(self, event):
            for line in process.stdout:
                line = json.loads(line)
                if line["event"] == event:
                    return line
            raise AssertionError(f"it ended without saying {event}: {process.stderr.read()}")

    talk = Talk()
    talk.process = process
    yield talk
    process.kill()
    process.wait()
    for pipe in (process.stdin, process.stdout, process.stderr):
        pipe.close()


def test_helper_talks_in_lines(helper):
    helper.hear("ready")
    helper.tell(do="watch", gpios=[2, 14, 17])
    assert helper.hear("pins")["pins"]["2"]["function"] == "SDA1"
    helper.tell(do="output", gpio=17, on=True)
    assert helper.hear("pin")["on"] is True
    helper.tell(do="blink", gpio=17, on_time=0.5, off_time=0.5)
    assert helper.hear("pin")["as"] == "blink"
    helper.tell(do="pwm", gpio=17, value=0.5)
    assert helper.hear("pin")["value"] == 0.5
    helper.tell(do="input", gpio=17, pull="up")
    assert helper.hear("pin")["pull"] == "up"
    helper.tell(do="output", gpio=14, on=True)
    assert helper.hear("refused")["why"] == "busy"
    # Nonsense does not end it.
    helper.process.stdin.write("nonsense\n")
    helper.tell(do="nothing")
    helper.tell(do="output")
    helper.tell(do="pwm", gpio=17, value=7)
    helper.tell(do="release", gpio=17)
    helper.hear("released")
    helper.tell(do="scan", bus=1)
    assert len(helper.hear("found")["devices"]) == 4
    # With no sensor there is nothing to calibrate, and it goes on.
    helper.tell(do="calibrate")
    helper.tell(do="release", gpio=17)
    helper.hear("released")


def test_helper_ends_with_the_app(helper):
    helper.hear("ready")
    helper.tell(do="blink", gpio=17, on_time=0.1, off_time=0.1)
    helper.hear("pin")
    # However the app ends, its end of the pipe closes.
    helper.process.stdin.close()
    assert helper.process.wait(5) == 0
    assert "Traceback" not in helper.process.stderr.read()


def test_helper_ends_on_a_signal(helper):
    helper.hear("ready")
    helper.tell(do="output", gpio=17, on=True)
    helper.hear("pin")
    helper.process.terminate()
    assert helper.process.wait(5) == 0
