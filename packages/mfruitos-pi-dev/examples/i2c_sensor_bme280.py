# Read a BME280 sensor on I2C once a second: humidity (%), pressure (hPa)
# and temperature (degrees C), until you stop it.
#
# Wiring: the sensor's Vin to 3.3V (pin 17), Gnd to ground (pin 6),
# SDA to GPIO2 (pin 3), SCL to GPIO3 (pin 5).
#
# Turn on I2C first, then restart the Pi:
#     sudo raspi-config nonint do_i2c 0
# After the restart, "i2cdetect -y 1" shows the sensor's address: 77 or 76.
# The code expects 0x77 (Adafruit's board). If yours shows 76, change the
# address line to 0x76, as the tutorial says.
#
# Run it with "python3 i2c_sensor_bme280.py", or open it in Thonny and click
# Run. Breathe on the sensor: the humidity goes up. Stop it with Ctrl+C.
#
# The code below is the Raspberry Pi Foundation's, unchanged: "Humidity,
# temperature and pressure" in "Build your own weather station",
# https://projects.raspberrypi.org/en/projects/build-your-own-weather-station/3
# (c) Raspberry Pi Foundation, CC BY-SA 4.0. See README.md.
# The tutorial installs the bme280 library with "sudo pip3 install", which
# Raspberry Pi OS Trixie refuses. mFruit OS installs the same library,
# RPi.bme280, from Debian as python3-bme280, so no pip is needed.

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
