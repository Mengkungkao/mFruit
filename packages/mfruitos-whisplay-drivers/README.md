# mfruitos-whisplay-drivers

[PiSugar's driver](https://github.com/PiSugar/whisplay-plus) for the Whisplay
HAT Plus, 1.1.3, as packages. What is on the HAT, on which pins, and where
each fact comes from is in
[hardware/profiles/whisplay-hat-plus/](../../hardware/profiles/whisplay-hat-plus/README.md).

| Package | Installs |
|---|---|
| `mfruitos-whisplay-drivers` | The source of two kernel modules, `st7701p_pisugar` (the screen) and `snd-soc-whisplay-soundcard` (the sound), which DKMS builds for each kernel that is installed; the overlay `whisplay-plus.dtbo` on the boot partition; the firmware settings in `mfruitos-whisplay.txt` and a block at the top of `config.txt` that includes them |
| `mfruitos-whisplay-demo` | PiSugar's hardware demo, unchanged, as the app Whisplay Hat+ Demo |

Restart after installing or removing. Without the HAT the driver package does
nothing: the kernel loads the modules only when the HAT's overlay is there.

`upstream/` is PiSugar's source at `v1.1.3`, only the files a Raspberry Pi
needs, unchanged. `tests/test_whisplay.py` checks them against
`upstream.sha256`.

## Where it differs from PiSugar's install.sh

| install.sh | Here | Why |
|---|---|---|
| Builds the modules for the running kernel, once | DKMS builds them for every kernel, and again at each kernel update | Otherwise the screen is black after a kernel update |
| Adds `dtoverlay=whisplay-plus,display_dsi=1` to `config.txt` | `dtparam=display_dsi=1`, above every `dtoverlay` line | The HAT's EEPROM loads the overlay already. Loaded twice, the screen stays black, HDMI too (seen on a Raspberry Pi 4B, 2026-12-16). PiSugar's README has this way for a HAT with an EEPROM |
| `dtparam=i2c_csi_dsi=on` on a Raspberry Pi 4 | `dtparam=i2c_vc=on` | The firmware ignores the first there ("Unknown dtparam"), and then there is no touch |
| `camera_auto_detect=0` on a Raspberry Pi 4 | Not changed | It would turn a camera off. Not tested with a camera yet |
| Turns on I2C and I2S with `dtparam`, and SPI | Not changed | The overlay turns on the I2C and I2S it needs; nothing on the HAT uses SPI |
| Replaces `/etc/asound.conf` | Not changed | Sound goes through PipeWire, which finds the card itself |
| Leaves the button and the LED to programs, which use their pins themselves | `controls.dtsi`, which the build adds to the overlay, describes them for the kernel's drivers: the button is the input device `whisplay-button`, and the LEDs are `whisplay:red`, `:green` and `:blue` in `/sys/class/leds` | One owner for each pin: no app has to drive a pin, and none can turn the light off. The button's pin is only read. PiSugar's demo then cannot use them |
| Edits labwc's `rc.xml`, the person's own too | `mfruitos-session` has the line for the touch screen | Packages do not change files in home folders |
| Installs a sound, a touch and a gyro test app | Left out | The gyro test opens a web server on the network, and the sound test can leave the microphone recording when it quits |

## Update to a newer version of PiSugar's driver

1. Copy the files listed in `upstream.sha256` from the new tag over those in
   `upstream/`, and make `upstream.sha256` again: in `upstream/`,
   `find . -type f | sort | sed 's,^\./,,' | xargs sha256sum >../upstream.sha256`.
2. Read what changed in `install.sh` and in the overlay: the table above says
   what we do in its place. If the overlay got a driver for the button or the
   LED, `controls.dtsi` must go.
3. Add a changelog entry, build, and run `tests/device/whisplay.sh`.
