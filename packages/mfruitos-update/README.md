# mfruitos-update

A daily check for updates. It installs nothing: updates stay the user's to
make, with `sudo apt full-upgrade`.

`mfruitos-update-check.timer` runs `mfruitos-update-check.service` 20
minutes after each start and once a day, at a random time within the hour,
making up a day the Pi was off at the next start. The service runs
`/usr/lib/mfruitos/update-check`, which:

1. refreshes APT's package lists (`apt-get update`) from every source:
   mFruit OS, Raspberry Pi OS and Debian;
2. counts the packages a full upgrade would install or upgrade, with
   `apt-get -s full-upgrade`, which changes nothing;
3. writes the count to `/var/lib/mfruitos/updates`, through a new file that
   is renamed into place, so a power cut leaves the old count or the new one.

The login message then says how many updates there are
(`/etc/update-motd.d/20-mfruitos-updates`). Once apt has installed, upgraded
or removed anything, the count is out of date: an APT hook,
`/etc/apt/apt.conf.d/50mfruitos-update`, removes it, and the line stays away
until the next check.

## Turning it on

Installing the package does not turn the timer on. On a new mFruit OS image,
`mfruitos-firstboot` turns it on at the first boot. Elsewhere:

```sh
sudo systemctl enable --now mfruitos-update-check.timer
```

To see when it last ran and what it found:

```sh
systemctl list-timers mfruitos-update-check.timer
journalctl -u mfruitos-update-check
```

Purging the package removes the count and the timer's link.
