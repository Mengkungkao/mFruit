# GPIO & Sensors Implementation Plan

> Worked through in the session that wrote it, task by task, tests first.

**Goal:** `mfruit-gpio`: the header live, outputs, PWM, inputs, I2C sensors, and a Python program for each.

**Architecture:** C++/QML window (as `applications/mfruit-store`) and a Python helper on GPIO Zero, in lines of JSON over stdin and stdout.

**Spec:** [docs/superpowers/specs/2026-12-29-gpio-sensors-design.md](../specs/2026-12-29-gpio-sensors-design.md)

## Global constraints

- No gpiochip number, bus number or `/dev` path in the code: pins and buses come from `org.mfruitos.Hardware1`.
- Never `RPi.GPIO`. Nothing as root. Tests touch no real pin and no real bus.
- Program and window: `mfruit-gpio`; package: `mfruitos-gpio`; app ID: `org.mfruitos.Gpio`; helper: `/usr/share/mfruit-gpio/helper.py`.

## The helper's lines

| From the app | |
|---|---|
| `{"do":"watch","gpios":[2,3]}` | Report these pins; `[]` stops |
| `{"do":"output","gpio":17,"on":true}` | |
| `{"do":"blink","gpio":17,"on_time":0.5,"off_time":0.5}` | |
| `{"do":"pwm","gpio":17,"value":0.4}` | |
| `{"do":"input","gpio":17,"pull":"up"}` | or `down`, `none` |
| `{"do":"release","gpio":17}` | |
| `{"do":"scan","bus":1}` | |
| `{"do":"sensor","bus":1,"address":118}` | Read it every second; without an address, stop |

| From the helper | |
|---|---|
| `{"event":"ready"}` or `{"event":"failed","detail":…}` | Once, at the start |
| `{"event":"pins","pins":{"17":{"level":1,"mode":"input","function":"","user":""}}}` | Those that changed |
| `{"event":"pin","gpio":17,"as":"output",…,"file":"led_gpio17.py","program":…}` | Done |
| `{"event":"released","gpio":17}`, `{"event":"refused","gpio":17,"why":"busy"}` | |
| `{"event":"found","bus":1,"devices":[{"address":118,"sensors":["BME280","BMP280"],"used":false}],"file":…,"program":…}` | |
| `{"event":"scan-failed","bus":1,"why":…}` | `denied`, `no-bus`, `stuck`, `error` |
| `{"event":"sensor","address":118,"sensor":"BME280","file":…,"program":…}` | Once, when it knows the sensor |
| `{"event":"reading","address":118,"sensor":"BME280","values":[{"name":"Temperature","value":"21.5","unit":"°C"}]}` | Every second |
| `{"event":"sensor-failed","address":118,"why":"gone"}` | or `unknown` |
| `{"event":"look-failed","detail":…}`, `{"event":"error","detail":…,"line":…}` | For the log |

## Review focus

- The window dies while an LED is on: the pin goes off.
- Open in Thonny while the pin blinks: the line is free before Thonny starts.
- A sensor is pulled out while it is read, and put back.
- A pin is taken by another program while the app shows it as free.
- A program was edited in Thonny, and the app saves one with the same name.

## Tasks

- [x] 1. The helper: programs and sensors (`helper/programs.py`, `helper/sensors/`), `tests/test_gpio_helper.py`
- [x] 2. The helper: pins, scan, the lines (`helper/pins.py`, `helper/i2c.py`, `helper/helper.py`)
- [x] 3. The window's C++: board, helper, pin list, what is selected, saving and opening a program
- [x] 4. The window's QML: Pins and Sensors, wide and narrow
- [x] 5. The package, `mfruitos-desktop` 0.11, the session test, the device test, docs
