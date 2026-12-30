"""The Python programs that GPIO & Sensors writes: each does what was just done
in the app, with GPIO Zero for the pins and smbus2 for I2C, and runs unchanged in
Thonny. Each function gives the program's file name and its text."""

from pathlib import Path

import sensors


def output(gpio, on):
    return f"led_gpio{gpio}.py", f"""\
# Turn {"on" if on else "off"} an LED on GPIO{gpio}.{" It can stay on after you stop the program." if on else ""}
from gpiozero import LED
from signal import pause

led = LED({gpio})
led.{"on" if on else "off"}()

pause()
"""


def blink(gpio, on_time, off_time):
    return f"blink_gpio{gpio}.py", f"""\
# Blink an LED on GPIO{gpio}, until you stop the program.
from gpiozero import LED
from signal import pause

led = LED({gpio})
led.blink(on_time={on_time:g}, off_time={off_time:g})

pause()
"""


def pwm(gpio, value):
    return f"dim_gpio{gpio}.py", f"""\
# Dim an LED on GPIO{gpio} with PWM: 0 is off, 1 is fully on.
from gpiozero import PWMLED
from signal import pause

led = PWMLED({gpio})
led.value = {value:g}

pause()
"""


def digital_input(gpio, pull):
    if pull == "none":
        return f"input_gpio{gpio}.py", f"""\
# Say when GPIO{gpio} changes. It has no pull resistor: something has to drive it.
from gpiozero import DigitalInputDevice
from signal import pause

pin = DigitalInputDevice({gpio}, pull_up=None, active_state=True)
pin.when_activated = lambda: print("High")
pin.when_deactivated = lambda: print("Low")

pause()
"""
    other = "ground" if pull == "up" else "3.3 V"
    pulled = "" if pull == "up" else ", pull_up=False"
    return f"button_gpio{gpio}.py", f"""\
# Say when a button between GPIO{gpio} and {other} is pressed.
from gpiozero import Button
from signal import pause

button = Button({gpio}{pulled})
button.when_pressed = lambda: print("Pressed")
button.when_released = lambda: print("Released")

pause()
"""


def scan(bus):
    return "scan_i2c.py", f"""\
# List the devices on I2C bus {bus}, by their addresses.
from smbus2 import SMBus


def answers(bus, address):
    try:
        # Memory chips could take the first way for a write.
        if 0x30 <= address <= 0x37 or 0x50 <= address <= 0x5F:
            bus.read_byte(address)
        else:
            bus.write_quick(address)
    except OSError:
        return False
    return True


with SMBus({bus}) as bus:
    for address in range(0x08, 0x78):
        if answers(bus, address):
            print(f"Found a device at 0x{{address:02x}}")
"""


def sensor(name, bus, address, offsets=None):
    known = sensors.SENSORS[name]
    source = Path(known.code().__file__).read_text(encoding="utf-8")
    code = source.split('"""\n', 1)[1].strip()
    names = [value.name.lower().replace(" ", "_") for value in known.values]
    parts = [f"{{{name}:.{value.decimals}f}} {value.unit}" for name, value in zip(names, known.values)]
    # Three to a line of the program; Python puts them together.
    lines = ["  ".join(parts[i:i + 3]) for i in range(0, len(parts), 3)]
    shown = '  "\n          f"'.join(lines)
    reads, correction = f"{', '.join(names)} = read(bus, address)", ""
    if offsets:
        # As it was calibrated in the app; the values after those are as they are.
        offsets = [*offsets, *[0] * (len(names) - len(offsets))]
        correction = f"# What the sensor says when it lies still and flat, from Calibrate.\noffsets = ({', '.join(map(str, offsets))})\n"
        reads = (f"values = [value - offset for value, offset in zip(read(bus, address), offsets)]\n"
                 f"    {', '.join(names)} = values")
    return f"read_{name.lower()}.py", f"""\
# Read the {name} sensor on I2C once a second, until you stop the program.
{code}


bus = SMBus({bus})
address = 0x{address:02x}
setup(bus, address)
{correction}
while True:
    {reads}
    print(f"{shown}")
    sleep(1)
"""
