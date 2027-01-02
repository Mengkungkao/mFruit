# Whisplay HAT Plus profile

Facts about PiSugar's Whisplay HAT Plus ("Whisplay HAT+" in its EEPROM) that
code needs, in `hat.conf`. It is not the earlier Whisplay HAT, which has a
240 × 280 screen on SPI, no touch, and a daemon that draws on it.

| Part | What it is | Bus | How we know |
|---|---|---|---|
| Screen | ST7701P, 480 × 640, upright | MIPI DSI, 2 lanes: DSI1 on a Raspberry Pi 4, DSI0 on a 5 | PiSugar's README; the Pi 4B: `DSI-1`, 480x640 at 70.98 Hz |
| Backlight | 0 to 100, software PWM at 500 Hz | GPIO22 | PiSugar's overlay; the Pi 4B |
| Touch | GT911, 10 points, about 90 reports a second | the DSI connector's own I2C bus, 0x5d | PiSugar's README; the Pi 4B: ID 911, firmware 1060. The four corners were tapped: x and y match the screen |
| Sound | ES8389, one speaker, microphones | I2S, and I2C1 at 0x10 | PiSugar's README; the Pi 4B |
| Motion sensor | QMI8658B | I2C1, 0x6b | the same |
| Compass | MQC5883P | I2C1, 0x2c | the same. The speaker's magnet is next to it: calibrate it |
| Button | high when pressed; bounces for up to 0.8 ms | GPIO17 | the same |
| RGB LED | on when low | GPIO25, 24, 23 | the same |
| Grove port | I2C, or UART with `dtparam=port_x_uart=on` | I2C1 or the serial port; GPIO27 chooses | PiSugar's README only: not tested |

"The Pi 4B" is the test of 2026-12-16 on a Raspberry Pi 4 Model B Rev 1.5
under Raspberry Pi OS (Trixie, kernel 6.18.65), with the vendor's driver
1.1.0, and again on mFruit OS on 2027-01-01, with 1.1.3
(`tests/device/whisplay.sh`). A Raspberry Pi 5 has not been
tested at all: what is said about it is PiSugar's README.

PiSugar's overlay has no driver for the button and the LED: its demo uses their
pins itself. mFruit OS gives them to the kernel's drivers
([`controls.dtsi`](../../../packages/mfruitos-whisplay-drivers/controls.dtsi)),
so no program drives a pin. What they do is in
[platform/system](../../../platform/system/README.md#the-light-of-the-whisplay-hat)
and [desktop/shell](../../../desktop/shell/README.md).

## What it shares with other projects on the header

The HAT sits on all 40 pins. Of the free ones:

| Pins | For |
|---|---|
| GPIO7 to 11 (SPI0), GPIO5, 12, 16, 26 | Nothing on the HAT uses them |
| GPIO14, 15 (serial port) | Free, unless the Grove port is set to UART |
| GPIO2, 3 (I2C1) | Shared: other devices work beside the HAT's, at any address but 0x10, 0x1a (the driver looks for another sound chip there), 0x2c and 0x6b |

These do clash:

- **Raspberry Pi's first tutorials:** the LED on GPIO17 is the HAT's button,
  and a button on GPIO2 takes the I2C bus from the sound and the sensors until
  the next restart. Take the HAT off for them.
- **GPIO18 to 21:** I2S for the sound, so no PWM on GPIO18 or 19, no other
  sound HAT, and no SPI1.
- **GPIO13:** PWM1 is not free: the touch controller's interrupt.
- **A second DSI screen** on a Raspberry Pi 4: the HAT has the connector.
