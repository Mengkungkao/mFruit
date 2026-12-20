# Baseline: mFruit OS 0.1 on a Raspberry Pi 4 Model B

Boot time and memory of the released image on real hardware, measured by the
phase check of milestone 0.1. Later releases compare against these numbers.

## Phase check

Steps, with the image from the release page installed through Raspberry Pi
Imager as [docs/install.md](../install.md) says.

**A. With Imager's settings** (user, Wi-Fi with its country, SSH on, locale):

1. Flash the card with mFruit OS 0.1 from the mFruit OS list in Imager.
2. Plug in HDMI, Ethernet and the power supply, and watch the screen: the
   mFruit OS splash, then the login prompt with the mFruit OS banner.
3. From the computer, run `tests/device/image-boot.sh <user>@<host>.local 5`,
   where `<host>` is the host name set in Imager (`mfruit` if none). It restarts the Pi four
   times, records each boot, then runs `apt update && apt full-upgrade`. Watch
   the splash and the login prompt at every boot. Type the sudo password when
   asked.
4. Run the examples: `tests/device/pi-dev.sh <user>@<host>.local
   raspberry-pi-4`, with the parts wired as it says.
5. Copy the summary table it prints into the results below.

**B. Without Imager's settings:**

1. Flash the card again, skipping all of Imager's customisation.
2. Boot with HDMI and a keyboard. mFruit OS asks for a user name and password,
   then shows the login prompt. Log in.
3. Check that Ethernet has an address (`ip -br addr`) and that Wi-Fi stays off
   until `sudo raspi-config` sets the country, then connects
   (`nmcli device wifi connect <network> --ask`).
4. Log in again: the welcome shows once, on the first login only.

If HDMI stays black, use the serial console: add `enable_uart=1` to
`config.txt` on the card's boot partition and connect a USB serial adapter to
pins 8 and 10.

A weak power supply causes faults that look like software bugs: each boot,
the script records `vcgencmd get_throttled`. Anything other than `0x0` means
the Pi saw under-voltage or throttled; record the power supply used.

## Results

Not measured yet.

| | |
|---|---|
| Date | |
| Image | |
| Board | Raspberry Pi 4 Model B, RAM: |
| Card | |
| Power supply | |
| With Imager's settings | |
| Without Imager's settings | |
| apt full-upgrade from the mFruit OS archive | |
| Prompt 03 examples | |

| Boot | Startup (systemd-analyze) | Used memory, idle | get_throttled | State | Ethernet up | Wi-Fi up |
|---|---|---|---|---|---|---|
