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

## cloud-init after the first boot

cloud-init applies Imager's settings on the first boot only; from then on
they live in the system's own files, such as NetworkManager's for Wi-Fi. Yet
cloud-init starts at every boot, early, and what comes after it waits. So
`mfruitos-cloud-init-done.service` turns it off once it has done its work:

- It runs after cloud-init's last stage, on a boot where cloud-init is on.
- If `cloud-init status` says `done`, with or without warnings, it writes
  `/etc/cloud/cloud-init.disabled`, cloud-init's own switch, flushed to the
  card. From the next boot cloud-init does not start.
- After an error, or if the power is cut before it runs, cloud-init stays on
  and runs again at the next boot, as it does on Raspberry Pi OS.

Measured on a Raspberry Pi 4 (mFruit OS 0.1, Wi-Fi), from the kernel's start:

| | With cloud-init | Without |
|---|---|---|
| Login prompt | 11.9 s | 10.3 s |
| Startup finished | 18.1 s | 10.3 s |

Most of the second line was the wait for Wi-Fi, which cloud-init's last
stages ask for. Nothing else at boot asks for it.

What changes while the switch is there: cloud-init steps that run at every
boot, such as `bootcmd` in your own `user-data`, do not run, and
`sudo cloud-init clean --reboot` does not run the first-boot setup again.
Editing Imager's files on the boot partition after the first boot never did
much: cloud-init applies them once for each instance ID in `meta-data`. To
turn cloud-init back on:

```sh
sudo rm /etc/cloud/cloud-init.disabled
```

## On a system that is not a new image

Installing the package turns its services on but starts none, so the
first-boot steps run at the next boot, and cloud-init is turned off after the
next boot on which it runs. Purging the package removes its marks, and the
cloud-init switch if this package wrote it, so cloud-init runs again.
