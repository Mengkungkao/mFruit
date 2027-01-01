# mfruitos-gpio

GPIO & Sensors. Its code is in
[applications/gpio-sensors](../../applications/gpio-sensors/README.md);
`gpio-sensors/` here is a link to it, `common/` a link to what it shares with
Settings, mFruit Store and the shell, and `MFruit/` a link to the MFruit
module, which the build's `qmllint` and QML tests need (the package does not
install it: `mfruitos-theme` does).

| Installs | What |
|---|---|
| `/usr/bin/mfruit-gpio` | The app, a C++ program with its QML views (the module `MFruit.Gpio`) built in |
| `/usr/share/mfruit-gpio/` | Its helper, in Python, which has the pins |
| `/usr/share/applications/org.mfruitos.Gpio.desktop` | Its desktop file |
| `/usr/share/icons/hicolor/scalable/apps/org.mfruitos.Gpio.svg` | Its icon, drawn for mFruit OS |
| `/usr/share/man/man1/mfruit-gpio.1.gz` | Its manual page |

It depends on:

- `python3-gpiozero` 2 and `python3-lgpio`, which drive the pins, and
  `python3-libgpiod` and `raspi-utils-core` (`pinctrl`), which look at them.
  Debian has GPIO Zero 1.6, so this package installs only where the Raspberry
  Pi archive is;
- `i2c-tools`, `python3-smbus2` and `python3-bme280`, for the sensors;
- `mfruitos-hardware`, which knows the header and the I2C bus, and
  `mfruitos-core`, which opens Thonny (recommended);
- `mfruitos-theme` 0.12, and the Qt Quick modules and Wayland platform it uses.

It runs nothing as root, and has no service. Nothing brings it: a
HAT uses pins of its own, and driving one of those can damage it.

The build is CMake's (`debian/rules`), and it runs the tests: `qmllint` on
every QML file with no warning allowed, the window driven with the keyboard and
the mouse, off screen, and the program with its helper on GPIO Zero's mock pins
(Debian's GPIO Zero 1.6, unless `nocheck`).

## Tests

- The build's tests, above (`ctest`).
- `tests/test_gpio_helper.py`: the helper. GPIO Zero's mock pins, made-up I2C
  sensors with the numbers of their data sheets, and every program it can
  write, run.
- `tests/test_gpio_app.py`: what holds the pieces together.
- `tests/session/run.sh` (CI): installed on Raspberry Pi OS Lite, with its
  GPIO Zero 2 and lgpio, the helper's tests on the installed helper, and the app
  in the mFruit OS session in labwc, where the keyboard switches a mock pin on
  (`tests/test_session_dpkg.py`).
- `tests/device/gpio.sh`: on a Pi, with an LED and a sensor, and you.
