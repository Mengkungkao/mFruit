# mfruitos-pi-dev

The tools Raspberry Pi's Python tutorials use, and four examples from those
tutorials. It is a metapackage: apart from the examples, it only depends on
other packages, and recommends Thonny, so that Thonny can be removed, as in
mFruit Store, and the rest stays.

## What it installs

| Package | For | Archive | On Raspberry Pi OS Lite already |
|---|---|---|---|
| `python3`, `python3-venv` | Python, and virtual environments | Debian | yes |
| `mfruitos-venv` | `mfruit-venv`, which makes a virtual environment for pip that keeps these packages importable ([README](../mfruitos-venv/README.md)) | mFruit OS | no |
| `python3-gpiozero`, `python3-lgpio` | GPIO Zero and the library it drives the pins with | Raspberry Pi | yes |
| `python3-picamera2` | Picamera2, the camera library | Raspberry Pi | no |
| `libcamera-tools` | `qcam`, libcamera's camera viewer, which needs a desktop; `libcamerify`, which runs a V4L2 program through libcamera; `libcamera-bug-report` | Raspberry Pi | no |
| `rpicam-apps-core` | `rpicam-still`, `rpicam-hello` and the other camera commands | Raspberry Pi | yes |
| `i2c-tools` | `i2cdetect`, `i2cget` and the other I2C commands | Debian | no |
| `python3-smbus2` | I2C from Python | Debian | yes |
| `python3-bme280` | The BME280 library of Raspberry Pi's weather-station tutorial (`RPi.bme280`) | Debian | no |
| `git` | Version control | Debian | no |
| `thonny` | The Python editor Raspberry Pi's tutorials use. It needs a desktop. | Debian | no |

Picamera2 is only in the Raspberry Pi archive, so the package installs only
where that archive is in the APT sources, as on mFruit OS and Raspberry Pi OS.
For GPIO Zero, libcamera and the libcamera tools, Debian has older versions;
APT takes Raspberry Pi's, which are newer. The conversion test checks that it
does.

On Raspberry Pi OS Lite, it installs about 400 packages: about 300 MB to
download and 1.1 GB on disk, estimated from the archive indexes of
2026-12-18. Most of it is what Thonny and Picamera2 recommend: Qt 5 and
OpenGL for Picamera2's preview window, and checkers and dialogs for Thonny.
Without recommended packages, `sudo apt install --no-install-recommends
mfruitos-pi-dev thonny`, it is about 260 packages, 160 MB and 620 MB.

Raspberry Pi OS with a desktop has all of these except `python3-bme280`.

## The examples

In `/usr/share/doc/mfruitos/examples/`: `blink_led.py`, `button.py`,
`i2c_sensor_bme280.py` and `camera_snapshot.py`, with a
[README](examples/README.md) that gives the wiring. The code in each is
Raspberry Pi's, unchanged; only the comments at the top are added. Where it
comes from and its licence are in the README and in `debian/copyright`.

## Things to know

- **Picamera2 and libcamera come from apt, never pip.** The pip version
  of Picamera2 does not match the libcamera that Raspberry Pi builds for
  its cameras. The examples say so.
- **I2C needs a restart after it is turned on.** The examples' README and
  the I2C example say so.
- **GPIO2 is both the button tutorial's pin and the I2C data pin.** On a
  Pi 4 or earlier, the GPIO driver lets a program take GPIO2 while I2C
  uses it, switches the pin to an input, and leaves it so when the program
  ends: I2C stops working until a restart
  (`drivers/pinctrl/bcm/pinctrl-bcm2835.c`, which has no strict mode). The
  examples' README and `button.py` say so.
- **`pip install` works only in a virtual environment.** `mfruit-venv`
  makes one in which GPIO Zero, Picamera2 and the rest stay importable.
- **Raspberry Pi's weather-station tutorial installs `RPi.bme280` with
  `sudo pip3 install`.** Trixie refuses that. Debian's `python3-bme280` is
  the same library, version 0.2.4, so the tutorial's code runs unchanged.

## Tests

- `tests/test_pi_dev.py` checks the dependencies, and that each example's
  code is the tutorial's, unchanged.
- The conversion test installs the package on mFruit OS made from Raspberry
  Pi OS Lite, checks where each package came from, and runs every example
  against stand-ins for the hardware: GPIO Zero's mock pins, a simulated
  BME280 and a Picamera2 stand-in that only allows what the installed
  Picamera2 has (`tests/conversion/run-examples.py`).
- `tests/device/pi-dev.sh` runs the examples on a Pi with the real parts.
