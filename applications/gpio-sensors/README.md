# gpio-sensors

GPIO & Sensors: people try the 40-pin header and I2C sensors with the mouse,
and get the Python program that does the same. `mfruit-gpio` is a C++ program
(`src/`); its views are QML (`qml/`), in the module `MFruit.Gpio`, which the
build links into it, drawn with the
[MFruit module](../../desktop/themes/MFruit/README.md). A helper in Python
(`helper/`) has the pins, with GPIO Zero.

```sh
mfruit-gpio             # the pins
mfruit-gpio sensors     # the sensors on I2C
```

## What it does

- **Pins** shows the header live: which pins are on, off or in use. A free pin
  can be an output (on, off, blinking), dimmed with PWM, or an input with a
  pull-up, a pull-down or neither.
- **Sensors** scans the I2C bus and reads a sensor once a second: BME280,
  BMP280, SHT31, AHT20 (temperature and more), BH1750 (light) and
  MPU6050 (acceleration and turning).
- **The program** for what was just done can be copied, or opened in Thonny. It
  is saved in `Documents/GPIO Programs/`, never over another one.

## What it takes care of

- **Pins that something else has are locked**: those of I2C, SPI and the serial
  port while these are on, those a HAT is recognised by, and those another
  program uses. On a Pi 4, taking an I2C pin stops I2C until a restart.
- **Looking changes nothing**: Raspberry Pi's `pinctrl` says how the pins are,
  and the kernel, through libgpiod, who has them. No pin is claimed for it.
- **No gpiochip number is written anywhere**: GPIO Zero finds the board's chip,
  and the live view finds lines by their names.
- **Two programs cannot have one pin.** Open in Thonny lets go of it first. GPIO
  Zero would keep it until the program ends, so the helper frees the line
  itself.
- **The pins go off with the window.** The helper ends when its standard input
  closes, which it does however the app ends. When it is the helper that is
  killed, the kernel leaves its pins as they were (`persist_gpio_outputs`), so
  the app starts it again and has it switch them off.
- **A program that Thonny stops leaves its LED as it was**, for the same reason:
  Thonny's Stop button kills it. In the app the pin is free then, and Output
  switches it off.
- **A scan sends nothing to a device but its address.** A sensor is asked for
  readings once the person chooses it, and only after the number of its chip
  was checked, where it has one.
- **Nothing runs as root**: the person is in the groups `gpio` and `i2c`, as on
  Raspberry Pi OS.

## The app and its helper

They talk in lines of JSON, one object a line.

| From the app | |
|---|---|
| `{"do":"watch","gpios":[2,3]}` | Say how these pins are; `[]` stops |
| `{"do":"output","gpio":17,"on":true}` | |
| `{"do":"blink","gpio":17,"on_time":0.5,"off_time":0.5}` | |
| `{"do":"pwm","gpio":17,"value":0.4}` | From 0 to 1 |
| `{"do":"input","gpio":17,"pull":"up"}` | or `down`, `none` |
| `{"do":"release","gpio":17}` | |
| `{"do":"scan","bus":1}` | |
| `{"do":"sensor","bus":1,"address":118}` | Read it every second; without an address, stop |

| From the helper | |
|---|---|
| `{"event":"ready"}`, `{"event":"failed","detail":…}` | Once, at the start |
| `{"event":"pins","pins":{"17":{"level":1,"mode":"input","function":"","user":""}}}` | Those that changed |
| `{"event":"pin","gpio":17,"as":"output","on":true,"file":…,"program":…}` | It is done; the program does the same |
| `{"event":"released","gpio":17}` | |
| `{"event":"refused","gpio":17,"why":"busy"}` | or `error`, with a `detail` |
| `{"event":"found","bus":1,"devices":[{"address":118,"sensors":["BME280","BMP280"],"used":false}],"file":…,"program":…}` | |
| `{"event":"scan-failed","bus":1,"why":…}` | `denied`, `no-bus`, `stuck`, `error` |
| `{"event":"sensor","address":118,"sensor":"BME280","file":…,"program":…}` | Once, when it knows the sensor |
| `{"event":"reading","address":118,"sensor":"BME280","values":[{"name":"Temperature","value":"21.5","unit":"°C"}]}` | Every second |
| `{"event":"sensor-failed","address":118,"why":"gone"}` | or `unknown` |
| `{"event":"look-failed","detail":…}`, `{"event":"error","detail":…,"line":…}` | For the log |

To add a sensor, write a file in `helper/sensors/` with `setup(bus, address)`
and `read(bus, address)`, and list it in `helper/sensors/__init__.py`. The
helper reads with that file, and the program for Thonny is the same file with a
loop under it.

## Files

| File | What |
|---|---|
| `src/main.cpp` | The program: the command line and the one window |
| `src/bench.*` | `Bench`: what the window works with; the helper's life, orders to it and what it answers, and opening programs |
| `src/pinlist.*` | `PinList`, a list model: each pin, and why it is locked |
| `src/i2c.*` | `I2c`: the scan, and the sensor that is read |
| `src/board.*` | The header and the I2C bus, from `mfruitos-hardware` |
| `src/helper.*` | The helper's process |
| `src/programs.*` | Saving programs |
| `src/logging.*` | The log's category |
| `../../desktop/common/` | One window; light or dark and the accent. Shared with Settings, mFruit Store and the shell |
| `qml/Main.qml`, `qml/GpioView.qml` | The window, and everything in it |
| `qml/PinsPage.qml`, `qml/HeaderView.qml`, `qml/PinCell.qml`, `qml/PinDetail.qml` | Pins: the header, a pin in it, and the pin that is chosen |
| `qml/SensorsPage.qml` | Sensors |
| `qml/ProgramCard.qml`, `qml/Message.qml`, `qml/PillButton.qml` | Pieces of both |
| `helper/helper.py` | The helper: reads lines, says lines |
| `helper/pins.py`, `helper/look.py`, `helper/i2c.py` | Driving pins, looking at them, and I2C |
| `helper/programs.py`, `helper/sensors/` | The programs, and the sensors |
| `org.mfruitos.Gpio.desktop`, `org.mfruitos.Gpio.svg`, `mfruit-gpio.1` | The desktop file, the icon and the manual page |
| `tests/` | The window's tests, with stand-ins for the helper and the services (`standins.h`); the helper's are in [`tests/test_gpio_helper.py`](../../tests/test_gpio_helper.py) |

The window's Wayland app ID is `org.mfruitos.Gpio`, the desktop file's name, so
the dock matches its window to its icon.

## Build and test

It needs Qt 6.8 (as Debian Trixie ships it), GLib and, for the QML tests and
`qmllint`, the folder that holds the MFruit module. No test touches a real pin
or bus. Those that run the real helper use GPIO Zero's mock pins, and skip
without GPIO Zero.

```sh
cmake -S applications/gpio-sensors -B build/gpio -DMFRUITOS_QML_IMPORT_PATH=$PWD/desktop/themes
cmake --build build/gpio && ctest --test-dir build/gpio
python3 -m pytest tests/test_gpio_helper.py tests/test_gpio_app.py
```

`GPIOZERO_PIN_FACTORY=mock mfruit-gpio` starts the app with pins that are not
real, and `QT_LOGGING_RULES="mfruit.gpio.debug=true"` logs what the app
and its helper tell each other.
