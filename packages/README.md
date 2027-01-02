# packages

One Debian source package per folder: `packages/<name>/` holds the source and
`packages/<name>/debian/`. Every name starts with `mfruitos-`.

| Package | Installs |
|---|---|
| `mfruitos-minimal` | Nothing itself: it depends on the three below. Installing it turns Raspberry Pi OS Lite into mFruit OS ([docs/convert.md](../docs/convert.md)). |
| `mfruitos-keyring` | The archive's public key, `/usr/share/keyrings/mfruitos-archive-keyring.pgp`, built from every `.asc` file in `keys/` |
| `mfruitos-archive` | `/etc/apt/sources.list.d/mfruitos.sources`, and `/etc/apt/preferences.d/mfruitos.pref`, which pins only `mfruitos-*` packages to priority 1001 |
| `mfruitos-branding` | `/etc/os-release` and `/etc/issue` for mFruit OS, through `dpkg-divert`; a line in the login message; the logo |
| [`mfruitos-boot-config`](mfruitos-boot-config/README.md) | The mFruit OS block at the top of `/boot/firmware/config.txt`, the `mfruitos-config.txt` it includes, and the splash options in `cmdline.txt`. It never changes a line the user wrote. Other packages can bring firmware settings of their own through it. Not in `mfruitos-minimal` yet. |
| [`mfruitos-whisplay-drivers`](mfruitos-whisplay-drivers/README.md) | PiSugar's driver for the Whisplay HAT Plus: two kernel modules that DKMS builds for each kernel, the overlay and the firmware settings the HAT needs. `mfruitos-whisplay-demo`, from the same source, is PiSugar's hardware demo. Not in `mfruitos-minimal`, `mfruitos-desktop` or the image. |
| [`mfruitos-plymouth-theme`](mfruitos-plymouth-theme/README.md) | The boot, shutdown and reboot splash: the logo and a spinner on black, as the Plymouth theme `mfruitos`, with text in Inter. Its initramfs hook keeps the logo and the font in the initramfs. Recommends `mfruitos-boot-config`, which puts `splash` on the kernel command line. Not in `mfruitos-minimal` yet. |
| [`mfruitos-pi-dev`](mfruitos-pi-dev/README.md) | The tools Raspberry Pi's Python tutorials use: it depends on GPIO Zero and lgpio, Picamera2, the libcamera tools and rpicam-apps, smbus2, the BME280 library, i2c-tools, venv and `mfruitos-venv`, and git, and recommends Thonny, which APT takes from the Raspberry Pi archive where it has them. Itself it installs only four examples from those tutorials, unchanged, in `/usr/share/doc/mfruitos/examples/`: an LED, a button, a BME280 sensor on I2C and a camera picture. Not in `mfruitos-minimal`. |
| [`mfruitos-venv`](mfruitos-venv/README.md) | `mfruit-venv DIR`, which makes a Python virtual environment for pip that keeps the Python packages installed with apt, such as GPIO Zero and Picamera2, and in a bash login shell activates it. `mfruitos-pi-dev` depends on it. Not in `mfruitos-minimal`. |
| [`mfruitos-firstboot`](mfruitos-firstboot/README.md) | A service that runs once, on the first boot of a new image, after Raspberry Pi OS's own first-boot setup is left to do its work: it turns on the daily update check and leaves a welcome for the first login. It can run again after a power cut. Another turns cloud-init off once it has applied Imager's settings, so later boots reach the login prompt sooner, and a third logs `vcgencmd get_throttled` at every boot. The image installs it; `mfruitos-minimal` does not depend on it. |
| [`mfruitos-update`](mfruitos-update/README.md) | A daily timer that refreshes APT's package lists and counts the upgrades available, and a line in the login message that says how many there are. It installs nothing. Installing the package does not turn the timer on; `mfruitos-firstboot` does. |
| [`mfruitos-theme`](mfruitos-theme/README.md) | The mFruit OS design tokens as the QML module `MFruit` (colours for light and dark, the type scale in Inter, spacing, radii, three materials, spring presets and Reduce Motion), and `mfruit-gallery`, which shows them. Its code is in `desktop/themes/MFruit/` and `desktop/gallery/`; the package folder links to it. Not in `mfruitos-minimal` or the image yet; `mfruitos-desktop` brings it. |
| [`mfruitos-greeter`](mfruitos-greeter/README.md) | The login screen, for greetd: the people who can log in, a password field, Restart and Shut Down, in cage. It makes the graphical target the default once, after Raspberry Pi's first-boot setup. Its code is in `desktop/greeter/`. Not in `mfruitos-minimal` or the image yet; `mfruitos-desktop` brings it. |
| [`mfruitos-lock`](mfruitos-lock/README.md) | `mfruit-lock`, the lock screen: Super+L, or the screen turned off for a while, and the person's password brings the desktop back. The compositor holds the lock, PAM checks the password, and a systemd user service keeps it up. A C++ program with its QML inside. Its code is in `desktop/lock/`. `mfruitos-desktop` brings it. |
| [`mfruitos-session`](mfruitos-session/README.md) | `mfruitos-session`, which greetd runs at login: labwc with the mFruit OS configuration in `/etc/xdg/labwc/` (apps open maximised; the Super key opens search), and `mfruitos-session.target`, which starts the shell. Its files are in `desktop/session/`. Not in `mfruitos-minimal` or the image yet; `mfruitos-desktop` brings it. |
| [`mfruitos-shell`](mfruitos-shell/README.md) | `mfruit-shell` and its systemd user service, which restarts it: the desktop background, a status bar (time, network, Bluetooth, volume, battery, low voltage), a dock (pinned and running apps), the home screen (apps on pages and in folders, arranged by dragging) and search for apps, as layer-shell surfaces. Its code is in `desktop/shell/`. Not in `mfruitos-minimal` or the image yet; `mfruitos-desktop` brings it. |
| [`mfruitos-desktop-theme`](mfruitos-desktop-theme/README.md) | The labwc and GTK 3 themes `mFruit` and `mFruit-Dark` and the `mFruit` icon theme, made from the design tokens; GSettings defaults that choose them; Inter as the sans-serif font. Its code is in `desktop/themes/system/`. Not in `mfruitos-minimal` or the image yet; `mfruitos-desktop` brings it. |
| [`mfruitos-desktop`](mfruitos-desktop/README.md) | The whole desktop in one package: it depends on the login screen, the session, the shell and the desktop theme, the services the shell reads (PipeWire, UPower, GSettings' schemas), `notify-send`, Xwayland, and the Chromium web browser and the PCManFM file manager. It installs two files: Wi-Fi power saving off in NetworkManager, and an entry that hides PCManFM's Desktop Preferences from the shell. Not in `mfruitos-minimal` or the image yet. |
| [`mfruitos-core`](mfruitos-core/README.md) | `mfruitos-core`, the core service on the session bus (`org.mfruitos.Core1`): the installed apps, starting them as systemd services, which run, and the person's settings with defaults. A C program on GLib; D-Bus starts it on the first call. Its interfaces go to `/usr/share/dbus-1/interfaces/`. |
| [`mfruitos-system`](mfruitos-system/README.md) | `mfruitos-system`, the system service on the system bus (`org.mfruitos.System1`): the hostname, the time zone, the Raspberry Pi's interfaces through `raspi-config nonint`, and restart and shut down, each behind a polkit action (an administrator at the screen needs no password; anyone else types an administrator's). A C program on GLib that runs as root; D-Bus starts it on the first call. Not in `mfruitos-minimal` or the image yet. It also keeps the Wi-Fi connection of a quiet computer, with one ping to the router every 30 seconds (`mfruitos-wifi-keepalive`). |
| [`mfruitos-hardware`](mfruitos-hardware/README.md) | `mfruitos-hardware`, the hardware service on the session bus (`org.mfruitos.Hardware1`): the board, its pins and its interfaces, and the USB serial devices, with a notification that names the port when one is plugged in. A C program on GLib and libgudev that the desktop session starts. `mfruitos-desktop` brings it. |
| [`mfruitos-apps`](mfruitos-apps/README.md) | `mfruit-app`, which installs, updates, rolls back, removes and starts apps in mFruit OS's own format, from a terminal, in the person's home folder, and for who makes an app starts, tries, builds and publishes one ([guide](../docs/apps/README.md)). A C program on GLib, json-glib and libarchive. Its code is in `platform/apps/`, the template in `platform/sdk/`. Not in `mfruitos-desktop` or the image yet. |
| [`mfruitos-mdeveloper`](mfruitos-mdeveloper/README.md) | mDeveloper for ESP32, Arduino, Pico and STM32, with the editor, build tools, AI Engineer and serial monitor in one desktop window. mFruit Store has the same app in mFruit OS's own format, which is the one for people; only one of the two can be installed. |
| [`mfruitos-gpio`](mfruitos-gpio/README.md) | `mfruit-gpio`, GPIO & Sensors: the 40-pin header live, with pins switched on and off, blinking, dimmed or read, sensors on I2C, and the Python program for each, which opens in Thonny. A C++ program with its QML inside, and a helper in Python on GPIO Zero that has the pins. Its code is in `applications/gpio-sensors/`. Discontinued for now: not in `mfruitos-desktop` or the image. |
| [`mfruitos-settings`](mfruitos-settings/README.md) | `mfruit-settings`, the Settings app: a searchable list of pages in groups, each sliding in from the right. A C++ program with its QML inside, drawn with the MFruit module. Its Wi-Fi, Bluetooth and Sound pages work; the others are placeholders. Its code is in `desktop/settings/`. Not in `mfruitos-desktop` or the image yet. |
| [`mfruitos-store`](mfruitos-store/README.md) | `mfruit-store`, mFruit Store: the desktop apps in Debian's catalogue, with a search, which it installs, opens, updates and removes through PackageKit, waiting while something else installs. A C++ program with its QML inside. Its code is in `applications/mfruit-store/`. Not in `mfruitos-desktop` or the image yet. |
| [`mfruitos-processing`](mfruitos-processing/README.md) | `mfruit-processing`, Processing: which apps and services are running, who runs them, what they take of the processor and the memory, and quitting an app that hangs. A C++ program with its QML inside. Its code is in `applications/mfruit-processing/`. `mfruitos-desktop` brings it. |
| [`mfruitos-browser`](mfruitos-browser/README.md) | `mfruit-browser`, Browser: a web browser on WebKitGTK, like a phone's on an upright small screen and between a tablet's and a laptop's on a monitor. A C program on GTK 4 and libadwaita. Its code is in `applications/mfruit-browser/`. Not in `mfruitos-desktop` or the image yet. |
| `mfruitos-hello` | A sample program that shows the build works. It is not released. |

## Build

A package's folder can hold links to product code elsewhere in the
repository, such as `packages/mfruitos-theme/MFruit`, a link to
`desktop/themes/MFruit`: the build copies the files they point to.

`make package PKG=<name>` builds one package in the build container with
sbuild, in a clean Debian Trixie arm64 chroot: the source package, the binary
packages and a `.changes` file that lists them all. Then lintian runs and
fails the build on any error or warning. The results land in
`build/out/<name>/`. `make packages` builds them all, as CI does on every pull
request.

The chroot is made once with mmdebstrap and kept in `build/cache/sbuild/`.
Delete that folder to make a new one. CI keeps it for a week.

`make pkgtest` then installs and removes the built packages with dpkg, as
root in a throwaway container, and renders the boot splash. CI runs it after
`make packages`.

## Release

1. Add a new entry at the top of `debian/changelog`, with a higher version
   and the suite `trixie`, for example with `dch -v 0.2 -D trixie`. Merge it
   into `main` through a pull request.
2. Tag the merged commit with `<source package>/<version>` and push the tag:

   ```sh
   git switch main && git pull
   git tag mfruitos-branding/0.2
   git push origin mfruitos-branding/0.2
   ```

   Git does not allow some characters in tag names, so write the version as
   DEP-14 does: `~` becomes `_` and `:` becomes `%`. Version `1.0~rc1` is tag
   `mfruitos-foo/1.0_rc1`.

   Push release tags one per `git push`, or at most three together: GitHub
   starts no workflow at all for a push that creates more than three tags.
   A tag pushed that way has to be deleted on GitHub
   (`git push origin :refs/tags/<tag>`) and pushed again.
3. The **Publish package** workflow builds the package, runs lintian and adds
   it to `trixie-testing`. Test it on a device that has the testing source
   ([docs/convert.md](../docs/convert.md#test-new-versions-before-they-are-released)).
4. Run **Promote to stable** (Actions tab, on `main`) with the package name.

The workflow stops before it builds anything unless the tag names the version
at the top of that package's `debian/changelog`, on a commit that is on `main`.

A package that is installed for a test and then built again with the same
version needs a new date in its changelog entry. Every file in a package has the
date of that entry, and Qt goes by it: it keeps a compiled copy of each QML file
in `~/.cache`, and with the same date it goes on using the old copy.
