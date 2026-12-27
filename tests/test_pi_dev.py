"""Tests for packages/mfruitos-pi-dev: what the metapackage depends on, and
that its examples are Raspberry Pi's tutorial code, unchanged.

The conversion test (tests/conversion/pi-dev.sh) installs the built package
on mFruit OS and runs the examples there with tests/conversion/run-examples.py.
The tests here run that script too, where GPIO Zero and the other libraries
are installed; the build container does not have them, so there they skip.
"""

import importlib.util
import re
import shutil
import subprocess
import sys
from pathlib import Path

import pytest

REPO = Path(__file__).resolve().parent.parent
PKG = REPO / "packages" / "mfruitos-pi-dev"
EXAMPLES = PKG / "examples"
RUN_EXAMPLES = REPO / "tests" / "conversion" / "run-examples.py"

# The code as Raspberry Pi publishes it, copied from the sources that
# debian/copyright names. The examples must stay exactly this.
TUTORIAL_CODE = {
    # Raspberry Pi documentation, "Use GPIO from Python", "LED control".
    "blink_led.py": """\
from gpiozero import LED
from time import sleep

led = LED(17)

while True:
    led.on()
    sleep(1)
    led.off()
    sleep(1)
""",
    # Raspberry Pi documentation, "Use GPIO from Python", "Read button state".
    "button.py": """\
from gpiozero import Button
from time import sleep

button = Button(2)

while True:
    if button.is_pressed:
        print("Pressed")
    else:
        print("Released")
    sleep(1)
""",
    # Raspberry Pi Foundation, "Build your own weather station", step 3.
    "i2c_sensor_bme280.py": """\
import bme280
import smbus2
from time import sleep

port = 1
address = 0x77 # Adafruit BME280 address. Other BME280s may be different
bus = smbus2.SMBus(port)

bme280.load_calibration_params(bus,address)

while True:
    bme280_data = bme280.sample(bus,address)
    humidity  = bme280_data.humidity
    pressure  = bme280_data.pressure
    ambient_temperature = bme280_data.temperature
    print(humidity, pressure, ambient_temperature)
    sleep(1)
""",
    # raspberrypi/picamera2-examples, examples/capture_headless.py, without
    # its first line, "#!//usr/bin/python3".
    "camera_snapshot.py": """\
from picamera2 import Picamera2

picam2 = Picamera2()
config = picam2.create_still_configuration()
picam2.configure(config)

picam2.start()

np_array = picam2.capture_array()
print(np_array)
picam2.capture_file("demo.jpg")
picam2.stop()
""",
}

# Prompt 03, task 4, plus what the I2C example imports, the camera commands
# the tutorials use, and mfruit-venv (task 5).
DEPENDS = {
    "python3", "python3-venv", "python3-gpiozero", "python3-lgpio",
    "python3-picamera2", "libcamera-tools", "i2c-tools", "git",
    "python3-smbus2", "python3-bme280", "rpicam-apps-core", "mfruitos-venv",
}
# With a desktop, and so that it can be removed without the rest.
RECOMMENDS = {"thonny"}


def control_field(name):
    text = (PKG / "debian" / "control").read_text()
    binary = text.split("\n\n", 1)[1]
    match = re.search(rf"^{name}:(.*(?:\n[ \t].*)*)", binary, re.M)
    return match.group(1)


def depends():
    return [d.strip() for d in control_field("Depends").split(",") if d.strip()]


def code_of(example):
    """The example without the comment block at its top and the blank line
    after it."""
    lines = (EXAMPLES / example).read_text().splitlines(keepends=True)
    while lines and (lines[0].startswith("#") or not lines[0].strip()):
        lines.pop(0)
    return "".join(lines)


def test_depends_on_the_programming_stack():
    assert set(depends()) == DEPENDS | {"${misc:Depends}"}
    assert {name.strip() for name in control_field("Recommends").split(",")} == RECOMMENDS


def test_depends_without_versions_or_alternatives():
    # Versions and alternatives would let APT pick something other than the
    # Raspberry Pi archive's build, or pin above it.
    for dependency in depends():
        assert "(" not in dependency and "|" not in dependency, dependency


@pytest.mark.parametrize("example", sorted(TUTORIAL_CODE))
def test_example_is_the_tutorials_code_unchanged(example):
    assert code_of(example) == TUTORIAL_CODE[example]


@pytest.mark.parametrize("example", sorted(TUTORIAL_CODE))
def test_example_header_names_its_source_and_licence(example):
    header = (EXAMPLES / example).read_text().split(TUTORIAL_CODE[example])[0]
    assert "unchanged" in header
    assert "https://" in header
    assert "CC BY-SA 4.0" in header or "BSD 2-Clause" in header


@pytest.mark.parametrize("example", sorted(TUTORIAL_CODE))
def test_example_compiles(example):
    compile((EXAMPLES / example).read_text(), example, "exec")


def test_every_example_is_installed_and_listed():
    installed = (PKG / "debian" / "install").read_text().split("\n")
    assert "examples/*.py usr/share/doc/mfruitos/examples/" in installed
    assert "examples/README.md usr/share/doc/mfruitos/examples/" in installed
    assert sorted(p.name for p in EXAMPLES.glob("*.py")) == sorted(TUTORIAL_CODE)
    readme = (EXAMPLES / "README.md").read_text()
    for example in TUTORIAL_CODE:
        assert f"`{example}`" in readme


def test_copyright_covers_every_example():
    copyright_text = (PKG / "debian" / "copyright").read_text()
    stanzas = re.findall(r"^Files: (.*)$", copyright_text, re.M)
    covered = {name for stanza in stanzas for name in stanza.split()}
    for example in TUTORIAL_CODE:
        assert f"examples/{example}" in covered
    for licence in ("Expat", "BSD-2-Clause", "CC-BY-SA-4.0"):
        assert re.search(rf"^License: {licence}\n ", copyright_text, re.M), licence


def test_i2c_steps_say_to_restart():
    # Prompt 03: I2C, SPI and serial changes need a reboot; every tool that
    # tells the user to turn them on says so.
    for path in (EXAMPLES / "i2c_sensor_bme280.py", EXAMPLES / "README.md"):
        text = path.read_text()
        at = text.index("raspi-config nonint do_i2c 0")
        assert "restart" in text[at - 200:at + 200], path.name


def test_camera_libraries_come_from_apt():
    # Prompt 03 trap: the pip versions of picamera2 and libcamera do not work
    # with the Pi camera stack. Nothing tells the user to pip install them.
    for path in [*EXAMPLES.iterdir(), PKG / "README.md"]:
        command = re.search(r"pip3? install[^\n]*camera", path.read_text(), re.I)
        assert command is None, (path.name, command)
    assert "do not install picamera2 with pip" in (EXAMPLES / "README.md").read_text().lower()
    assert "do not install picamera2 with pip" in (EXAMPLES / "camera_snapshot.py").read_text().lower()


def test_button_example_warns_about_i2c():
    # GPIO2 is the I2C data pin: on a Pi 4 the GPIO driver takes it from I2C
    # until a restart.
    for text in ((EXAMPLES / "button.py").read_text(), (EXAMPLES / "README.md").read_text()):
        assert "I2C" in text and "until the" in text and "restart" in text


def test_metapackage_ships_no_programs():
    install = (PKG / "debian" / "install").read_text()
    for line in filter(None, install.splitlines()):
        assert line.split()[-1] == "usr/share/doc/mfruitos/examples/"
    assert not (PKG / "Makefile").exists()


def have(*modules):
    return all(importlib.util.find_spec(m) is not None for m in modules)


def run_examples(folder, *names):
    return subprocess.run([sys.executable, str(RUN_EXAMPLES), str(folder), *names],
                          capture_output=True, text=True)


GPIO_I2C = ("gpiozero", "smbus2", "bme280")


@pytest.mark.skipif(not have(*GPIO_I2C), reason="needs gpiozero, smbus2 and bme280")
def test_gpio_and_i2c_examples_run():
    done = run_examples(EXAMPLES, "blink_led.py", "button.py", "i2c_sensor_bme280.py")
    assert done.returncode == 0, done.stdout
    assert "FAIL" not in done.stdout
    assert done.stdout.count("PASS") == 7


@pytest.mark.skipif(not have("picamera2", "numpy"), reason="needs picamera2")
def test_camera_example_runs():
    done = run_examples(EXAMPLES, "camera_snapshot.py")
    assert done.returncode == 0, done.stdout


BROKEN = [
    ("blink_led.py", "LED(17)", "LED(18)"),
    ("button.py", 'print("Pressed")', 'print("pressed")'),
    ("i2c_sensor_bme280.py", "address = 0x77", "address = 0x76"),
    ("i2c_sensor_bme280.py", "port = 1", "port = 0"),
]


@pytest.mark.skipif(not have(*GPIO_I2C), reason="needs gpiozero, smbus2 and bme280")
@pytest.mark.parametrize("example,old,new", BROKEN)
def test_run_examples_catches_a_changed_example(tmp_path, example, old, new):
    folder = tmp_path / "examples"
    shutil.copytree(EXAMPLES, folder)
    path = folder / example
    text = path.read_text()
    assert old in text
    path.write_text(text.replace(old, new))
    done = run_examples(folder, example)
    assert done.returncode == 1
    assert "FAIL" in done.stdout
