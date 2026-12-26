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
   the Pi's own tools (`nmcli`, `bluetoothctl`, `wpctl`, `timedatectl`,
   `raspi-config`).
4. Copy the result below.

The tests for each page go into detail: `tests/device/` `wifi.sh`,
`bluetooth.sh`, `sound.sh`, `display.sh`, `appearance.sh`, `datetime.sh`,
`raspberry-pi.sh`, `software-update.sh` and `about.sh`.

## Results

Not run yet.

| | |
|---|---|
| Date | |
| Image, and what was installed on it | |
| Board | Raspberry Pi 4 Model B, RAM: |
| Wi-Fi | |
| Bluetooth keyboard | |
| Audio output | |
| Display scale | |
| Time zone | |
| I2C and the restart | |
| Still so after the restart | |
