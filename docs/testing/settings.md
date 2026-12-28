# Settings on a Raspberry Pi 4 Model B

The phase check of Prompt 06 (services and Settings) and its result, on real
hardware.

## Phase check

It passes when all of this is done from Settings, without a terminal on the
Pi: join Wi-Fi, pair a Bluetooth keyboard, change the audio output, the
display scale and the time zone, enable I2C and restart; and when all of it
is still so after the restart.

1. Have ready: the Wi-Fi password, a Bluetooth keyboard, a second thing that
   plays sound, and a wired mouse or a touch screen.
2. Log in on the Pi's screen, and save what is open: the Pi restarts.
3. From the computer, run `tests/device/settings-phase.sh <user>@<address>`
   and do what it says. It takes about 15 minutes. It checks each change with
   the Pi's own tools (`nmcli`, `bluetoothctl`, `wpctl`, `raspi-config`) and
   files. To do only some of the steps again, name them:
   `tests/device/settings-phase.sh --only sound,scale,zone <user>@<address>`.
4. Copy the result below.

The tests for each page go into detail: `tests/device/` `wifi.sh`,
`bluetooth.sh`, `sound.sh`, `display.sh`, `appearance.sh`, `datetime.sh`,
`raspberry-pi.sh`, `software-update.sh` and `about.sh`.

## Results

Not passed yet. On 2026-12-26 the owner tried the pages on the Pi and says
that everything works, but the script saw only the first step done:

| | |
|---|---|
| Date | 2026-12-26, 13:28 |
| Image, and what was installed on it | mFruit OS 0.1, `mfruitos-settings` 0.11, `mfruitos-system` 0.4, `mfruitos-shell` 0.19, `mfruitos-session` 0.10, `mfruitos-greeter` 0.6 |
| Board | Raspberry Pi 4 Model B, RAM: |
| Wi-Fi | Passed: forgotten, and joined again with its password |
| Bluetooth keyboard | |
| Audio output | |
| Display scale | |
| Time zone | |
| I2C and the restart | |
| Still so after the restart | |
