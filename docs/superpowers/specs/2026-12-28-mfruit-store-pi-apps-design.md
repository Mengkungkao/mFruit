# mFruit Store: apps from Pi-Apps

The owner asked for this on 2026-12-28 and chose the plugin inside mFruit
Store, with Pi-Apps' scripts allowed to run as root after a password.

## Why

[Pi-Apps](https://github.com/Botspot/pi-apps) has 256 apps for 64-bit
systems. About 197 are not in Debian's catalogue, such as Visual Studio Code,
Obsidian and Steam. People should find them where they find all other apps.

## The exception to a rule

The prompt says "Never run app scripts as root". About 205 of Pi-Apps'
install scripts run commands as root with `sudo`, and mFruit OS does not check
them. The exception is for this plugin only:

- it is a package of its own, `mfruitos-store-pi-apps`, not in
  `mfruitos-desktop` or the image;
- mFruit Store itself never runs as root and never sees the password;
- every installation and removal asks for the password, also an
  administrator's at the screen, for whom signed packages need none;
- each app's page says what its script may do, before Install.

## What the person sees

- **Pi-Apps** is an app in the list like the others, found by searching for it.
  Its page says what it is, with the warning, and installs the plugin's package
  as it does any other. (First meant as a page of its own.)
- Pi-Apps' apps stand in the same list and search, with "Pi-Apps" on the
  right. An app that Debian's catalogue has too is shown once, as Debian's.
- Their page has Install, or Open and Remove. "From Pi-Apps. Its script is not
  checked by mFruit OS and gets full control of this computer."
- While it works: what it does, its last line, Show Details for all of it, and
  Cancel before the script has begun. One installation at a time. Cancel at
  the password ends the script at once; when it had run a command as root
  before, its page says that it was interrupted, and has Remove.
- When it fails: the end of what it said, and that Pi-Apps does not officially
  support mFruit OS.

Hidden: apps that change the system rather than add one ("Downgrade
Chromium", "Better Chromium", "More RAM", other app stores), in a list in the
plugin with the reason for each.

## Approaches

| | For | Against |
|---|---|---|
| **Run Pi-Apps' own `manage` from mFruit Store** (chosen) | Every app; Pi-Apps' own care for repositories, removal and logs | Scripts as root |
| Install Pi-Apps with its own window | Least work | Another look, its own updater at each login, the same scripts |
| Only its ordinary packages | Keeps the rule | About 11 new apps |

## How

- **Pi-Apps is fetched, not copied into this repository**: it is GPL-3, mFruit
  OS is MIT. A shallow git clone in `~/.local/share/mfruit-store/pi-apps`,
  brought up to date at most once a day, when mFruit Store starts, never at
  login. An installed app is not updated by that.
- **`/usr/libexec/mfruitos-store-pi-apps/pi-apps`**, a shell script that runs
  as the person: `fetch`, `install <app>`, `remove <app>`. It gives Pi-Apps
  what it asks the system for: `__os_id=Debian`, `__os_release=13`,
  `__os_codename=trixie`, which mFruit OS is made from. It turns its usage
  counts off (`Enable analytics` = `No`): they send a hashed serial number.
- **The password**: the scripts call `sudo`. A `sudo` earlier in `PATH` adds
  `-A`, and `SUDO_ASKPASS` is a window of the plugin's with the shell's password box. It hands the
  password to `sudo` and keeps nothing. The script has a terminal of its own
  (a pty), so `sudo` remembers it for that installation only, for the usual 15
  minutes: a longer one asks again.
- **In mFruit Store**: `Software` becomes the base class that an app's page
  works with; `SoftwarePackage` (PackageKit) and `PiAppsSoftware` (the script)
  are the two kinds. `PiApps` reads the clone's folders into the same
  `StoreApp`s, each time: that takes little.
- **What is installed** is read from the clone's `data/status`.

## Smooth

Measured on the Raspberry Pi 4 Model B, off screen: the list is there after
0.2 seconds (1.1 before it was kept). With the 188 apps of Pi-Apps that fit it
is there after 0.17 seconds, 2,180 apps in all; fetching Pi-Apps took 2
seconds and 18 MB. Scrolling is looked at with the
owner at the screen.

## Not in this

Updating Pi-Apps' apps; making an app that fails work; keeping its apps apart
from a person's files.
