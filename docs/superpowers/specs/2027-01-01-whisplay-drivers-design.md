# The Whisplay HAT Plus's driver as a package

The owner approved this design on 2027-01-01, for task 1 of prompt 11 (the
Whisplay touch edition). Measurements, the compact shell and the edition's
image are its later tasks.

Done when: PiSugar's own demo runs on mFruit OS.

## What the HAT is

The prompt expected a small SPI screen that a daemon may draw on. That is the
earlier Whisplay HAT. The HAT Plus has a 480 × 640 screen on DSI, a normal
screen for the kernel and labwc, and a touch controller on I2C, a normal input
device. So there is no daemon here, and task 2 has one way to measure, not
two. The facts and where they come from are in
[hardware/profiles/whisplay-hat-plus/](../../../hardware/profiles/whisplay-hat-plus/README.md).

## What is built

- **`mfruitos-whisplay-drivers`:** PiSugar's source at v1.1.3, unchanged; DKMS
  builds its two modules for each kernel. Its overlay goes to
  `/boot/firmware/overlays/`, where the firmware looks for it because the HAT's
  EEPROM names it.
- **Firmware settings** in a file and a marked block of its own at the top of
  `config.txt`, above every `dtoverlay` line: `display_dsi=1` and `i2c_vc=on`
  on a Raspberry Pi 4, `pwm_backlight=on`. These are the ones that worked on
  2026-12-16. `mfruitos-boot-config`'s script writes them, which now takes
  another package's name and file. Removing the package takes them out.
- **`mfruitos-whisplay-demo`:** PiSugar's demo, apart, so that the edition's
  image does not need it. The three test apps beside it are left out: one
  opens a web server on the network, and another can leave the microphone
  recording.
- **Touch** goes to the HAT's screen also with a monitor connected: one line in
  `mfruitos-session`'s labwc configuration. labwc 0.20 no longer takes this
  from udev, which would have kept it in the driver's package.
- **Sound** goes through PipeWire: no `/etc/asound.conf`.

## Approaches

1. **DKMS** (the owner's choice): the modules follow every kernel update. It
   takes a compiler on the device, and a kernel update takes longer.
2. **Modules built by us:** smaller, but each kernel update leaves the screen
   black until we publish a package for it.
3. **PiSugar's `install.sh`:** loads the overlay twice on this HAT, builds for
   one kernel only, and edits files in home folders.

## Limits

- Raspberry Pi 5: the settings follow PiSugar's README, untested.
- Loading the overlay without the package cannot be helped: the EEPROM asks
  for it, and without the file the firmware goes on without it.
- The module for the screen is not in the initramfs. The boot splash may come
  later on the HAT's screen than on a monitor; task 4 looks at that.
