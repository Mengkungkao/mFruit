# Print whether a button is pressed, once a second, until you stop it.
#
# Wiring: GPIO2 (pin 3) to one side of a push button, the other side to
# ground (pin 14). No resistor: the Pi's pull-up holds GPIO2 high until the
# button pulls it to ground.
#
# GPIO2 is also the I2C data pin. On a Raspberry Pi 4 or earlier, running
# this switches GPIO2 from I2C to an input, and I2C stops working until the
# Pi restarts. Run i2c_sensor_bme280.py before this one, not after.
#
# Run it with "python3 button.py", or open it in Thonny and click Run.
# Stop it with Ctrl+C, or Stop in Thonny.
#
# The code below is Raspberry Pi's own example, unchanged: "Read button
# state" in "Use GPIO from Python", Raspberry Pi documentation,
# https://www.raspberrypi.com/documentation/computers/os.html#use-gpio-from-python
# (c) Raspberry Pi Ltd, CC BY-SA 4.0. See README.md.

from gpiozero import Button
from time import sleep

button = Button(2)

while True:
    if button.is_pressed:
        print("Pressed")
    else:
        print("Released")
    sleep(1)
