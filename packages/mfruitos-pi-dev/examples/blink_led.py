# Blink an LED: on for a second, off for a second, until you stop it.
#
# Wiring: GPIO17 (pin 11) to the long leg of the LED, the short leg to a
# 330 ohm resistor, the resistor to ground (pin 9).
#
# Run it with "python3 blink_led.py", or open it in Thonny and click Run.
# Stop it with Ctrl+C, or Stop in Thonny.
#
# The code below is Raspberry Pi's own example, unchanged: "LED control" in
# "Use GPIO from Python", Raspberry Pi documentation,
# https://www.raspberrypi.com/documentation/computers/os.html#use-gpio-from-python
# (c) Raspberry Pi Ltd, CC BY-SA 4.0. See README.md.

from gpiozero import LED
from time import sleep

led = LED(17)

while True:
    led.on()
    sleep(1)
    led.off()
    sleep(1)
