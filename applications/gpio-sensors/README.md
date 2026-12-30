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
- **Sensors** scans the I2C bus and lists what answers. Choose a sensor, then how
  to see it: Numbers, Graph, 3D, XY, Control or Code. Only then is it read. It
  knows BME280, BMP280, SHT31, AHT20 (temperature and more), BH1750 (light) and
  MPU6050 (acceleration and turning). Each value has a graph of the last minute. Stop holds everything as
  it is, Start goes on, and Restart sets the sensor up again with empty graphs.
- **XY** draws one value against another, for the last minute, like a pen.
- **A gyroscope** shows as a board in 3D that turns as the sensor does. Drag to
  look at it from another side; scroll or pinch to zoom. It can be calibrated: laid flat and still for two seconds, it learns what the sensor
  says too much. That stays while the app is open, and the program has it too.
- **Control a pin** turns one pin on while a value is above, or below, a number:
  an LED when it gets warm. It goes off again a little further back, so that it
  does not flicker, and whenever the sensor is stopped or does not answer.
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
- **A heading is not a compass's.** Gravity says what is level, but nothing says
  where north is: the heading is counted from Restart, and drifts slowly.
- **GPIO Zero can wait for itself for ever**, when Python clears up an old LED
  while a new one is made. The helper gives it a lock that cannot.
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
| `{"do":"sensor","bus":1,"address":118}` | Read it, from the start; without an address, stop |
| `{"do":"calibrate"}` | The sensor that is read lies still and flat now |
| `{"do":"rule","value":0,"above":true,"limit":30,"gpio":17}` | The pin goes with the sensor's first value; without a pin, no longer |

| From the helper | |
|---|---|
| `{"event":"ready"}`, `{"event":"failed","detail":…}` | Once, at the start |
| `{"event":"pins","pins":{"17":{"level":1,"mode":"input","function":"","user":""}}}` | Those that changed |
| `{"event":"pin","gpio":17,"as":"output","on":true,"file":…,"program":…}` | It is done; the program does the same |
| `{"event":"released","gpio":17}` | |
| `{"event":"refused","gpio":17,"why":"busy"}` | or `error`, with a `detail` |
| `{"event":"found","bus":1,"devices":[{"address":118,"sensors":["BME280","BMP280"],"used":false,"values":3,"turns":false}],"file":…,"program":…}` | |
| `{"event":"scan-failed","bus":1,"why":…}` | `denied`, `no-bus`, `stuck`, `error` |
| `{"event":"sensor","address":118,"sensor":"BME280","calibrates":false,"file":…,"program":…}` | When it knows the sensor, and again when it is calibrated |
| `{"event":"reading","address":118,"sensor":"BME280","values":[{"name":"Temperature","value":"21.5","unit":"°C"}]}` | Every second; five times a second for a gyroscope |
| `{"event":"motion","address":104,"q":[1,0,0,0]}` | How a gyroscope is held, 30 times a second: the turn from the sensor to the room (w, x, y, z) |
| `{"event":"calibrated","address":104}` | |
| `{"event":"calibration-failed","address":104,"why":"moved"}` | or `tilted`, `gone` |
| `{"event":"sensor-failed","address":118,"why":"gone"}` | or `unknown` |
| `{"event":"rule","value":0,"above":true,"limit":30,"back":29.5,"gpio":17,"on":false,"file":…,"program":…}` | At its begin, and when the pin goes on or off; `back` is where it goes off again |
| `{"event":"rule-ended","why":"asked"}` | or `pin` (it was used for something else), `busy`, `error` |
| `{"event":"look-failed","detail":…}`, `{"event":"error","detail":…,"line":…}` | For the log |

To add a sensor, write a file in `helper/sensors/` with `setup(bus, address)`
and `read(bus, address)`, and list it in `helper/sensors/__init__.py`. The
helper reads with that file, and the program for Thonny is the same file with a
loop under it. One that measures acceleration and turning says `motion=True`.

## Files

| File | What |
|---|---|
| `src/main.cpp` | The program: the command line and the one window |
| `src/bench.*` | `Bench`: what the window works with; the helper's life, orders to it and what it answers, and opening programs |
| `src/pinlist.*` | `PinList`, a list model: each pin, and why it is locked |
| `src/i2c.*` | `I2c`: the scan, and the sensor that is read |
| `src/history.*` | `History`: the last minute of a sensor, and its lines |
| `src/board.*` | The header and the I2C bus, from `mfruitos-hardware` |
| `src/helper.*` | The helper's process |
| `src/programs.*` | Saving programs |
| `src/logging.*` | The log's category |
| `../../desktop/common/` | One window; light or dark and the accent. Shared with Settings, mFruit Store and the shell |
| `qml/Main.qml`, `qml/GpioView.qml` | The window, and everything in it |
| `qml/PinsPage.qml`, `qml/HeaderView.qml`, `qml/PinCell.qml`, `qml/PinDetail.qml` | Pins: the header, a pin in it, and the pin that is chosen |
| `qml/SensorsPage.qml` | Sensors: the list, the ways to see a sensor, and the one chosen |
| `qml/NumbersView.qml`, `GraphCard.qml`, `SpaceView.qml`, `XyView.qml`, `ControlCard.qml` | Those ways |
| `qml/ControlCard.qml`, `qml/ChoiceRow.qml` | Control a pin, and a row to choose something a step at a time |
| `qml/GraphCard.qml`, `qml/BoardView.qml` | A graph, and the board in 3D, which QtQuick.Shapes draws: so few faces need no 3D engine |
| `qml/ProgramCard.qml`, `qml/Message.qml`, `qml/PillButton.qml` | Pieces of both |
| `helper/helper.py` | The helper: reads lines, says lines |
| `helper/pins.py`, `helper/look.py`, `helper/i2c.py` | Driving pins, looking at them, and I2C |
| `helper/rule.py` | The pin that goes with a sensor |
| `helper/motion.py` | How a gyroscope is held, and its calibration |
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
