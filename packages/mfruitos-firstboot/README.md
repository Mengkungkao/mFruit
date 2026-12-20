# mfruitos-firstboot

The mFruit OS extras on the first boot of a new image. Raspberry Pi OS's own
first-boot setup is left as it is:

- **With Raspberry Pi Imager's settings**, cloud-init reads them from the boot
  partition and sets up the user, Wi-Fi and its country, SSH and the locale.
- **Without them**, Raspberry Pi's user setup dialog asks for a user name and
  password. Wi-Fi stays off until the country is set, for example with
  `sudo raspi-config`.

## What it does

`mfruitos-firstboot.service` runs `/usr/lib/mfruitos/firstboot` once, before
anyone can log in:

1. It leaves a mark that shows a welcome in the login message of the first
   login (`/etc/update-motd.d/15-mfruitos-welcome`), with the commands for
   updates, settings, the Python examples and `mfruit-venv`.
2. It turns on the daily update check of `mfruitos-update`
   (`mfruitos-update-check.timer`).
3. It writes `/var/lib/mfruitos/firstboot-done`, which stops the service from
   running again.

Every step can run again with the same result. The mark is written last, to a
new file that is flushed and then renamed, after everything before it is
flushed to the card. If the power is cut during the first boot, the service
runs again at the next boot and finishes.

`mfruitos-power-check.service` runs `/usr/lib/mfruitos/power-check` at every
boot. It logs what `vcgencmd get_throttled` says, as a warning if the supply
voltage was too low or the CPU was throttled since power-on. A weak power
supply causes faults that look like software bugs. To read it:

```sh
journalctl -u mfruitos-power-check
```

## On a system that is not a new image

Installing the package turns both services on but starts neither, so the
first-boot steps run at the next boot. Purging it removes its marks.
