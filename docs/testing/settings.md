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

Every step was seen working on the Pi between 2026-12-26 and 2026-12-29, all
of it done from Settings. It took several runs. The script has not passed in
one go, and the last steps were done by hand and checked over SSH.

| | |
|---|---|
| Image | mFruit OS 0.1, with the packages named below |
| Board | Raspberry Pi 4 Model B Rev 1.5, RAM: 4 GB |
| Wi-Fi | Passed on 2026-12-26, 2026-12-27 and twice on 2026-12-28: joined with its password |
| Bluetooth keyboard | Passed twice on 2026-12-28: a Logi K250 paired, and typed |
| Audio output | Passed on 2026-12-28: changed to the HDMI screen, and in the next run to a JBL Flip 5, which was heard |
| Display scale | Passed on 2026-12-29: 125% |
| Time zone | Passed on 2026-12-28: Indian/Mayotte. The script said that it had not changed (see below) |
| I2C and the restart | Passed twice on 2026-12-28: `/dev/i2c-1` is there after the restart |
| Still so after the restart | Wi-Fi, the keyboard, the HDMI screen as the output, the scale, the time zone and I2C. A Bluetooth speaker has to be tapped in Settings to connect again |

What was installed on it:

| Run | Packages |
|---|---|
| 2026-12-26, 13:28 | `mfruitos-settings` 0.11, `mfruitos-system` 0.4, `mfruitos-shell` 0.19, `mfruitos-session` 0.10, `mfruitos-greeter` 0.6 |
| 2026-12-27, 12:11 | `mfruitos-settings` 0.13, `mfruitos-system` 0.5, `mfruitos-shell` 0.22, `mfruitos-session` 0.11 |
| 2026-12-28, 14:49 | `mfruitos-settings` 0.16, `mfruitos-system` 0.6, `mfruitos-shell` 0.22, `mfruitos-session` 0.11 |
| 2026-12-28, 23:59 | `mfruitos-settings` 0.16, `mfruitos-system` 0.7, `mfruitos-shell` 0.23, `mfruitos-session` 0.11 |
| 2026-12-29, 12:42, by hand: the scale | `mfruitos-settings` 0.21, `mfruitos-system` 0.9, `mfruitos-shell` 0.27, `mfruitos-session` 0.12 |

- **The scale:** `mfruitos-settings` 0.21, `mfruitos-shell` 0.27 and
  `mfruitos-session` 0.12 are from the branch `two-screens`, which is not
  merged. With 0.6 of Settings and 0.10 of the session, the scale was kept and
  put back after a login on 2026-12-25, but not tried over a restart.
- **The time zone:** the script asks `timedatectl`, which can give the old
  time zone for up to half a minute after a change, so it failed this step
  twice. Settings' log has the change, and the new time zone was there after
  the restart. The branch `phase-check-steps`, not merged, corrects the script.
