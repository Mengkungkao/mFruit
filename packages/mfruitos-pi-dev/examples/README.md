# mFruit OS examples

Four small Python programs from Raspberry Pi's own tutorials. The code in
each is the tutorial's, unchanged; only the comments at the top are added,
with the wiring and how to run it. They run on mFruit OS as they do on
Raspberry Pi OS, with the libraries the `mfruitos-pi-dev` package installs.

| File | What it does | Parts |
|---|---|---|
| `blink_led.py` | Blinks an LED on GPIO17 | LED, 330 ohm resistor |
| `button.py` | Prints Pressed or Released for a button on GPIO2 | Push button |
| `i2c_sensor_bme280.py` | Prints humidity, pressure and temperature | BME280 sensor board |
| `camera_snapshot.py` | Takes one picture, `demo.jpg` | Raspberry Pi camera |

## Before you start

Copy the examples to your home folder, so the programs can save files:

```sh
cp -r /usr/share/doc/mfruitos/examples ~/examples
cd ~/examples
```

Run one with `python3 blink_led.py`, or open it in Thonny and click Run.
Stop it with Ctrl+C, or Stop in Thonny.

- **I2C** is off on a new system. Turn it on, then restart the Pi:
  `sudo raspi-config nonint do_i2c 0`. The change takes effect only after
  the restart.
- **The camera**: connect it with the Pi switched off. After you switch it
  on, `rpicam-hello --list-cameras` should list it.
- **Permissions**: your user needs the groups `gpio`, `i2c` and `video`.
  The first user of Raspberry Pi OS has them; `groups` lists yours.
- **Switch the Pi off** before you change the wiring.

## Things to know

- **GPIO2 is also the I2C data pin (SDA).** The button tutorial uses GPIO2,
  and the sensor needs it for I2C. On a Raspberry Pi 4 or earlier, running
  `button.py` switches GPIO2 from I2C to an input, and I2C stops working
  until the Pi restarts. Run `i2c_sensor_bme280.py` first, or restart after
  `button.py`. Other I2C devices, such as a battery board or a HAT, stop
  answering too.
- **A HAT may already use GPIO17 or GPIO2.** Take it off before you run
  these: `blink_led.py` drives GPIO17 as an output, and that can damage a
  HAT that drives the same pin.
- **The BME280's address** is 0x77 in the code, as on Adafruit's board.
  Most other boards use 0x76: `i2cdetect -y 1` shows `76` or `77`. If yours
  is at 76, change the `address` line, as the tutorial says.
- **Picamera2 and libcamera come from the Raspberry Pi archive** through
  apt. Do not install picamera2 with pip, not even in a virtual
  environment: that version does not match the Pi's camera stack.
- **The weather-station tutorial installs its library with
  `sudo pip3 install RPi.bme280`.** Raspberry Pi OS Trixie refuses that
  command. You don't need it: mFruit OS installs the same library from
  Debian, as `python3-bme280`.

## Python packages from pip

Outside a virtual environment, `pip install` stops with
`externally-managed-environment`. `mfruit-venv` makes a virtual environment
that also keeps the libraries installed with apt, so these examples still
run in it:

```sh
mfruit-venv ~/myproj
pip install requests
python3 ~/examples/blink_led.py
```

In an SSH session or on the console, `mfruit-venv` also activates the
environment, so `pip` and `python3` use it until you type `deactivate`.
Elsewhere it prints the `source` command that activates it. Run
`mfruit-venv ~/myproj` again to go back to it. In Thonny, click the
interpreter menu at the bottom right, choose Configure interpreter, and
choose `~/myproj/bin/python3`. `man mfruit-venv` has the rest.

## Where the code comes from

- `blink_led.py` and `button.py`: "LED control" and "Read button state" in
  [Use GPIO from Python](https://www.raspberrypi.com/documentation/computers/os.html#use-gpio-from-python),
  the Raspberry Pi documentation. (c) Raspberry Pi Ltd,
  [CC BY-SA 4.0](https://creativecommons.org/licenses/by-sa/4.0/).
- `i2c_sensor_bme280.py`: "Humidity, temperature and pressure" in
  [Build your own weather station](https://projects.raspberrypi.org/en/projects/build-your-own-weather-station/3),
  the Raspberry Pi Foundation. CC BY-SA 4.0.
- `camera_snapshot.py`: `capture_headless.py` from
  [picamera2-examples](https://github.com/raspberrypi/picamera2-examples).
  (c) 2021 Raspberry Pi, BSD 2-Clause licence.

The comments added at the top of each file are under the same licence as
the code. The licence texts are in
`/usr/share/doc/mfruitos-pi-dev/copyright`.
