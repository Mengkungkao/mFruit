# GPIO & Sensors: the 40 pins and I2C sensors, without a terminal

The owner approved this design on 2026-12-29, for task 2 of the hardware
prompt. Task 1 (board detection) gives it the header's pins and buses.

## Why

Someone who learns electronics on a Raspberry Pi wants to see an LED light up
before writing a program, and then wants the program. The app does the first,
and writes the second.

Done when: an LED blinks and an I2C sensor reads from the app, and the
generated program runs unchanged in Thonny.

## What it does

- **Pins.** The 40-pin header, live. A free pin can be an output (on, off,
  blinking), dimmed with PWM, or an input with a pull resistor.
- **Sensors.** Scans the I2C bus on the header. Reads BME280, BMP280, SHT31,
  AHT20 (temperature and more), BH1750 (light) and, since 2026-12-30,
  MPU6050 (acceleration and turning). Since 0.3, which the owner asked for on
  2026-12-30: a graph of the last minute for each value; Stop, Start and
  Restart; and for a gyroscope, a board in 3D that turns with it, and Calibrate.
  Since 0.4: one pin that is on while a value is above, or below, a number.
  Since 0.5, asked for on 2026-12-31: a scan reads nothing; a device is chosen,
  then a way to see it (Numbers, Graph, 3D, XY, Control, Code). The 3D board
  stands in a space that is dragged round and zoomed. XY draws one value against
  another; it is no map, as none of the sensors knows where it is.
- **Program.** For what was just done, a Python program that does the same,
  with GPIO Zero for pins and smbus2 for I2C. Copy it, or open it in Thonny.

## Rules

- Pins that something else has are locked: those of I2C, SPI and the serial
  port while these are on, those a HAT is recognised by, and those another
  program uses. On a Pi 4, taking an I2C pin stops I2C until a restart.
- Looking changes nothing: the live view claims no pin.
- Two programs cannot use one pin, so Open in Thonny lets go of the pin first.
- Closing the app, or its end for any reason, switches off what it turned on.
- A scan sends nothing to a device but its address. A sensor is asked for
  readings only once the person chooses it: another device may have its address.
- A program that was saved before is never written over.
- Nothing runs as root.

## Approaches

| | For | Against |
|---|---|---|
| **A window in C++ and QML, with a Python helper on GPIO Zero** (chosen) | What is clicked and the program written for it use the same library, and a sensor's reading comes from the very code in the program | Two languages; a process more while the app is open |
| All in C++, on lgpio | One program | What the app does and what the program does could differ, sensors would be written twice |
| In the `mfruitos-hardware` service | Pins could stay on without a window | Any app could switch pins, and nothing says who did |

mFruit OS's apps are in C++ and not in Python (decision of 2026-12-24). The
helper is an exception, as GPIO Zero, which the prompt asks for, is Python.

## How

- **The window**, `mfruit-gpio` (`applications/gpio-sensors/`, package
  `mfruitos-gpio`), asks `mfruitos-hardware` for the header and the buses, so
  it knows no board. It starts the helper, and talks to it in lines of JSON.
- **The helper** reads all pins with Raspberry Pi's `pinctrl`, and who has
  them from the kernel through libgpiod, by the lines' names: no gpiochip
  number is written anywhere. It drives pins with GPIO Zero on lgpio, scans
  with `i2cdetect`, and reads sensors with smbus2. It ends, and its pins with
  it, when the window's end of the pipe closes.
- **A helper that crashes.** Raspberry Pi OS's kernel leaves a pin as it was
  when its program is killed (`persist_gpio_outputs`), so the window starts the
  helper again and has it switch those pins off.
- **Letting go of a pin.** GPIO Zero keeps a closed pin claimed until the
  program ends, and another program would hear "GPIO busy". The helper frees
  the line itself.
- **Sensors** are one small file each. The helper runs it to read, and the
  program for Thonny is that file with a loop under it.
- **The board in 3D** is a box that QtQuick.Shapes draws from its corners. Qt
  Quick 3D would add a large package to every image for six faces.
- **Calibrate** takes what the sensor says, still and flat, for zero. It
  refuses one that moves or is tilted, and writes nothing to the sensor.
- **Control a pin** is one rule, for one pin, on or off. The helper decides with
  each reading, so the window may be busy. Without a reading the pin is off.
- **Thonny** is opened through `mfruitos-core`, with the program saved in
  `Documents/GPIO Programs/`.

## Left out

- SPI devices, motors and servos.
- A compass: a gyroscope's heading is counted from where it started.
- DHT22 and DS18B20, which do not use I2C.
- Several pins in one program.
- Installing Thonny: it says to get it from mFruit Store.

## Tests

- The helper in Python: GPIO Zero's mock pins, made-up I2C sensors with the
  numbers from their data sheets, and every program it can write, run.
- The window in C++ and QML, off screen, with a stand-in for the helper, for
  `mfruitos-hardware` and for `mfruitos-core`.
- In the session test: installed, and an LED turned on with the real helper on
  mock pins.
- On the Pi 4B with the owner: an LED, and an I2C sensor. Only the sensor that
  is there is tested for real.
