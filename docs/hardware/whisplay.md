# The Whisplay HAT Plus: how fast its screen and touch are

Measured for Prompt 11, task 2: which way of drawing the compact touch
interface uses. What the HAT consists of is in
[its profile](../../hardware/profiles/whisplay-hat-plus/README.md).

## The choice

**labwc and Qt Quick on the HAT's own display device, drawn by the graphics
chip.** It is the way the desktop works already. Every movement measured ran
at the full 71 pictures a second of the screen, for about a tenth of the
Raspberry Pi 4B's processor.

## The second way does not exist on this HAT

The prompt compares this with a daemon that pushes pictures over SPI. That is
how the earlier Whisplay HAT works, whose screen has 240 × 280 pixels. The
HAT Plus has its screen on the Raspberry Pi's display connector (MIPI DSI),
and neither an SPI screen nor a daemon. The other way of drawing that it does
allow took that place in the comparison: pictures made by the processor.

## The screen

Raspberry Pi 4 Model B Rev 1.5, 2027-01-02, 13:44: kernel 6.18.65, labwc 0.20.2,
Qt 6.8.2, driver 1.1.3. The screen was turned to lie on its side (640 × 480),
with no monitor in use. Each movement took 5 seconds. A run a minute
earlier gave the same rates.

| Movement | Graphics chip: pictures a second | Processor in all | Graphics chip at work | Drawn by the processor: pictures a second | Processor in all |
|---|---|---|---|---|---|
| Nothing moves | 0 | 0 % | 0 % | 0 | 0 % |
| One icon moves | 71.0 | 9 % | 11 % | 62.5 | 6 % |
| Two pages of icons are swiped | 71.0 | 9 % | 11 % | 62.5 | 14 % |
| A see-through sheet comes down | 71.0 | 9 % | 13 % | 62.5 | 13 % |
| Everything is blurred, more and less | 71.0 | 6 % | 23 % | not possible | |

- The screen itself shows 70.98 pictures a second. With the graphics chip the
  slowest pictures (1 %) came 15 ms after the one before; 14 ms is the
  screen's own time for one.
- "Processor in all" is the share of all four cores at the speed they ran at.
  The Pi lowers that speed when there is little to do. It was 0.7 GHz for the
  first three movements and 1.7 GHz for the blur, so the blur's 6 % is more
  work than the 9 % above it. The highest is 1.8 GHz.
- Drawing with the processor stops at 62.5 because Qt then moves things by a
  timer of 16 ms and not by the screen's pictures. Movements look less even.
  Qt Quick has no blur there.

## What it means for the compact shell

- The prompt's warning about small SPI screens, to keep animations short and
  partial, does not apply to this HAT: a movement of the whole screen costs
  about as much as one of an icon.
- Blur has room too, with the graphics chip at work for a quarter of the time.
- A still screen costs nothing, so nothing should move all the time.

## The touch

The touch controller reports a moving finger **94 times a second**, more often
than the screen shows pictures, so every picture can follow the finger. The
slowest reports (1 %) came 32 ms after the one before, about two pictures
late. Measured at 13:49 the same day, with one finger drawing circles:
266 reports. PiSugar says about 90 a second.

The four corners match the picture (see the profile).

## Not measured

- The time from a touch to the picture that answers it.
- The electricity it takes, and a Raspberry Pi 5.
- The real compact shell: these are simple pictures of what it will do.

## To measure it again

    tests/device/whisplay-speed.sh <user>@<address>
    tests/device/whisplay-speed.sh <user>@<address> touch

Someone is logged in on the Pi, and the HAT's screen is on and not locked. A
window covers it for about a minute. With `touch` it asks for a finger that moves
in circles, and waits 45 seconds for it.
