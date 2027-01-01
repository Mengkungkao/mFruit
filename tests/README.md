# tests

Repository tests. Run them in the build container with `make test`, or on any
machine with Python 3 and pytest with `python3 -m pytest tests`.

`hardware-guard.sh` fails if code outside `hardware/` names a gpiochip number or
an SPI device node. `make lint` runs it.

`test_keys_doc.py` runs the commands in
[docs/security/keys.md](../docs/security/keys.md) with a throwaway key, a
scripted passphrase dialog and a stand-in for `gh`, then checks the key, the
backup and the CI copy of the subkey. `sqv`, which APT on Trixie uses to check
signatures, is in the build container; without it, that one check is skipped.

`test_archive.py` publishes small packages with
[build/archive/publish.sh](../build/archive/publish.sh) to a local git
repository with a throwaway key, then reads the result with APT as an ordinary
user: a new archive, release to testing, promotion, a newer version, refused
changes, a damaged archive, two runs at once, waiting for GitHub Pages
while another run pushes, and publishing the Imager list without a key while
every other run keeps it. It also checks the package
files against the pages that repeat them. It needs reprepro and debhelper,
which the build container has.

It also goes through the change from the test key to the real key as
[docs/security/keys.md](../docs/security/keys.md) orders it, with stand-in
keys: a system that takes every update keeps updating, one that missed the new
public key is refused until it runs the page's commands, and what the real
test key signed (`fixtures/test-key/`) is refused by a keyring without that
key.

`device/archive-key.sh <user>@<address> ready|done` checks which key a Pi
trusts, before CI switches to the real key and after the test key is gone. It
needs no password and changes nothing on the Pi. `device/archive-key-pi.sh` is
its part that runs on the Pi.

`test_imager_list.py` makes the Raspberry Pi Imager list with
[build/imager/os-list.py](../build/imager/README.md) for a small image: every
field, the boards from the hardware profiles, every board showing the image
when filtered as Imager filters, cloud-init for Imager's settings, the sums
matching the image, and a list with a field Imager would get wrong refused.
It checks the icon and the list's address on the archive site and in
[docs/install.md](../docs/install.md).

`test_release_assets.py` runs
[build/release/assets.py](../build/release/assets.py) on a small stand-in for
a checked image: the release files and their names, a checksum file that
`sha256sum -c` accepts, the package list from pi-gen's `.info`, an Imager list
pointing at the release, the draft notes, and the tags it refuses. It runs
`build/release/check-download.sh` with a stand-in for `curl`: it accepts the
list and image a user gets, waits for GitHub Pages to serve the new list, and
fails when the image does not download or is another one.

`test_theme.py` checks the MFruit QML module and the Gallery: the qmldir and
the token lists, so the Gallery shows every token; then, with Qt's `qml` tool,
the values (text contrast in light and dark, the type scale and spacing on the
4-pixel grid, radii, materials) and Qt's SpringAnimation driven by each spring
preset, which has to overshoot as a real spring does and, with Reduce Motion,
land at once. The build container has no Qt, so those skip there; `make
pkgtest` runs them after `test_theme_dpkg.py` has installed `mfruitos-theme`
and so Qt. Set `MFRUITOS_QML` to use another `qml` tool. `qmltools.py` holds
what both share, and `qml/spring-probe.qml` drives the springs.

`test_theme_dpkg.py` installs `mfruitos-theme` with apt, runs the installed
Gallery, and has it take a picture of every section in light and dark on a
virtual screen with OpenGL (Mesa's llvmpipe): no QML warnings, the palette's
backgrounds, and the materials over the blurred wallpaper. `make pkgtest`
saves the pictures in `build/out/pkgtest/gallery/`.

`test_greeter.py` drives the login screen (`desktop/greeter`) with Qt's
`qml` tool against a stand-in greetd, `fake_greetd.py`, which speaks greetd's
protocol on a socket: the people listed, a wrong password and then the right
one, the last person first, PAM's messages, no one to list, and greetd not
there. It needs the module `MFruit.Greeter`, built (`$MFRUITOS_GREETER_IMPORT`
names the build's `qml/` folder) or installed; otherwise it skips. In the
session test it also runs the installed PAM files, as root, through
`pam_probe.py`, which calls libpam as greetd does: a login and the login
screen go as with greetd's own files but without running the login message
(`/etc/update-motd.d`), a wrong password or `/run/nologin` stops a login,
and the login screen's file lets nobody but `_greetd` through.

`test_session.py` checks labwc's mFruit OS configuration, the systemd user
units of the session and the shell, `mfruitos-session` with a stand-in labwc,
and the greeter's `boot-to-desktop` with a stand-in `systemctl`.

`test_desktop_theme.py` runs `desktop/themes/system/generate.py` and checks
the labwc, GTK 3 and icon themes against the colour tokens, the GSettings
defaults with `glib-compile-schemas --strict`, and the fontconfig file. Run
inside a Wayland compositor (`WAYLAND_DISPLAY` set), it also draws GTK widgets
with each theme (`gtk/gtk-probe.py`) and reads the palette that Qt's GTK
platform theme gives a Qt app (`qml/palette-probe.qml`): both must have the
mFruit accent. `desktoptools.py` holds what it shares with the next one.

`test_core.py` builds `mfruitos-core` (`platform/core`) with CMake, with no
compiler warnings allowed, and runs its unit tests in C with `ctest`. Then it
runs the service on a private session bus, where D-Bus starts it on the
first call, and drives it with `busctl --user`, as on a Pi: the apps from
desktop files in a home folder, an app started with files and an activation
token, which run, `AppsChanged` when a desktop file comes, the settings and
their file, the errors, and introspection matching the interface files. It
does this once with no systemd, where the service starts apps itself, and
once with `fakesystemd.py`, a stand-in systemd user manager that records the
transient units it is asked for, starts their programs and announces units,
jobs and states as systemd does. `MFRUITOS_CORE_BUILD=<folder>` tests a build
made elsewhere, such as one with sanitizers. The build container has
`libglib2.0-dev`, `dbus-daemon`, `python3-gi` and `systemd` (for `busctl`)
for it.

`device/core.sh <user>@<address> [mfruitos-core.deb]` runs `mfruitos-core`
on a Pi in a logged-in desktop session, with the real systemd: `busctl --user`
lists the apps and starts the file manager as a transient service in
`app.slice`, its window opens (you say whether it did), `Running` follows
it, a restarted service still knows it runs, and a setting is kept.
`device/core-pi.sh` is its part that runs on the Pi.

`test_hardware.py` builds `mfruitos-hardware` (`platform/hardware`) and runs
its unit tests in the same way, then the service on a private session bus, on a
computer made of files, with a stand-in for the shell's notifications. Its USB
devices come from `fakeusb.py`, which makes them with umockdev: a board that is
plugged in, unplugged, restarts, comes back on another port, has two ports or
may not be used. `test_hardware_dpkg.py` checks the installed package, in the
session test's container. `device/hardware.sh <user>@<address>
[mfruitos-hardware.deb]` does it on a Pi, where you plug a real board in.

`test_apps.py` builds `mfruit-app` (`platform/apps`) and runs every command on a
computer made of files: the sample app's whole life, versions that do not start,
apps that are open, files that try to get out of their folder, manifests against
the schema, and each command stopped at every one of its steps, as in a power
cut. `test_apps_dpkg.py` checks the installed package, in the session test's
container. `device/apps.sh <user>@<address> [mfruitos-apps.deb]` does it on a
Pi, and with `--power-cut` you cut the Pi's power while it updates.

`test_app_tools.py` does what somebody who makes an app does: `new`, `try`, `build`
and `publish`, up to an app that is installed by its ID. It opens the windows of the
template and of the sample off screen, the sample's with GPIO Zero's pretend pins
(they need PySide6, which the build container has), and holds the guide in
`docs/apps/` against the program and the schema.

`test_catalogue.py` does the whole way of the catalogue of apps with a throwaway
key: `build/catalogue/catalogue.py` makes it and refuses what is wrong,
`publish.sh` signs it beside an archive and again with a new key, and `mfruit-app`
installs from it, and refuses one that is not signed, changed or older, and an
app that is another file.

`test_system.py` builds `mfruitos-system` (`platform/system`) with CMake, with
no compiler warnings allowed, and runs its unit tests in C with `ctest`
against `platform/system/tests/raspi-config.sh`, a stand-in `raspi-config`
that keeps its settings in files. Then it runs the service on a private
system bus with `fakepolkit.py`, a stand-in polkit and logind that answer as
a test tells them (yes, no, or a password, right or wrong, if the call allows
asking) and record what they were asked, and drives it with `busctl`: every
setting read and changed, checked before polkit is asked, the polkit action
for each, what `raspi-config` was run with and as whom, `RestartNeeded`
across a restart of the service, one change at a time, restart and shut
down through logind, a `raspi-config` that fails, is missing or hangs, idle
exit, and introspection matching the interface files. Every method is
called with polkit saying no to everything, as the `org.mfruitos.Polkit.Action`
annotations of the interface files say it must answer: refused after asking
for one of its actions, with nothing changed, or, for a method that only
reads, without asking polkit ([docs/security/rules.md](../docs/security/rules.md)).
It also checks the
D-Bus, systemd and polkit files, and runs the polkit rule in Node.js when
Node.js is there. `MFRUITOS_SYSTEM_BUILD=<folder>` tests a build made
elsewhere, such as one with sanitizers.

`device/system.sh <user>@<address> [mfruitos-system.deb]` runs
`mfruitos-system` on a Pi with the real polkit and `raspi-config`, as an
administrator who is also logged in at the Pi's screen. Over SSH polkit asks
for their password before the time zone changes (they type it); from their
session at the screen it changes with no password, and I2C goes over and
back, with `RestartNeeded` following. A user who is not an administrator,
made for the test and removed after, gets a password prompt for an
administrator's password. `device/system-pi.sh` is its part that runs on the
Pi.

`device/password.sh <user>@<address> [<.deb> ...]` tests the shell's password
prompt on a Pi's screen: in your own session `pkcheck` asks polkit for
something, and you press Cancel, type a wrong password and the right one,
bring up the on-screen keyboard, and watch the prompt go when the app that
asked does. Then you log in with an account it makes, which is not an
administrator, and change the time zone in Settings with your password. It
removes the account and puts the time zone back.

`test_settings.py` checks what holds the Settings app (`desktop/settings`)
together: every QML file in its module, every source built, the pages
Prompt 06 asks for in its order, the glyphs and hues they use being the
MFruit module's, the desktop file named for the window's app ID, and the
package, and that the Wi-Fi page goes through NetworkManager and
`mfruitos-system` on D-Bus and runs no programs. The app's own tests in C++
and QML run in its package build: the catalog, search and the navigator;
the Wi-Fi page's decisions (security, passwords, signal bars, the countries);
the Wi-Fi code and the page, driven with the mouse and the keyboard, against
python-dbusmock's NetworkManager and a stand-in `mfruitos-system` on a
private bus that plays the system bus; and the window driven with the
keyboard, the mouse and a touch swipe, off screen.

`device/settings.sh <user>@<address> [<.deb> ...]` starts Settings on a Pi's
screen with its debug messages on and asks you to search, open pages and go
back with the keyboard, the mouse and, on a touch screen, a swipe; it reads
from the journal what the app did and asks whether it looked right.

`device/wifi.sh <user>@<address> [<.deb> ...]` opens Settings at its Wi-Fi
page on a Pi's screen and asks you to turn Wi-Fi off and on, join a network
and change the Wi-Fi country and put it back; it checks each change with
`nmcli` and `busctl` on the Pi. If its SSH session runs over Wi-Fi it says
so, and waits for the Pi to come back after a change that cuts it.

`test_mfruit_store.py` checks what holds mFruit Store (`applications/mfruit-store`)
together: every file built and linted, the desktop file named for the window's
app ID, signed packages only and nothing cleared out, no programs run and no lock
touched, and what its package brings. The app's own tests in C++ and QML run
in its package build: the catalogue and the search; installing, updating,
removing and waiting against a stand-in for PackageKit; the program, closed
and started again while it installs; and the window with the keyboard and the
mouse, off screen.

`device/mfruit-store.sh <user>@<address> [<.deb> ...]` starts mFruit Store on
a Pi's screen and asks you to install VLC while something else has apt's lock, to
open it and to remove it; it reads from the journal and from dpkg what
happened. VLC must not be installed before.

`test_gpio_helper.py` runs the helper of GPIO & Sensors
(`applications/gpio-sensors/helper`) on GPIO Zero's mock pins: driving pins and
letting go of them, the live view, the I2C scan, and the sensors, which
`fakei2c.py` makes up with the numbers of their data sheets. It runs every
program that the app can write for Thonny. With GPIO Zero 2 and lgpio it also
checks on a made-up chip that another program can have a pin that was let go
of; the build container has GPIO Zero 1.6, so that runs in the session test,
with the installed helper. `test_gpio_app.py` checks what holds the app
together.

`device/gpio.sh <user>@<address> [<.deb> ...]` starts GPIO & Sensors on a Pi's
screen and asks you to blink an LED and to read a sensor, and to run both
programs in Thonny.

`test_mdeveloper.py` starts the real mDeveloper editor server with a stand-in browser.
It checks the private login, creates an Uno project and checks that closing
the window or ending the app releases the port. `test_apps.py` installs the
per-user archive on its simulated Pi. The session test checks the desktop
package and the home screen entry. See the [Pi 4B steps](../applications/mdeveloper/README.md)
for the real boards.


`test_mfruit_processing.py` checks what holds Processing
(`applications/mfruit-processing`) together: every file built and linted, the
desktop file named for the window's app ID, nothing run as root and no signal
sent by itself, and what its package brings. The app's own tests in C++ and QML
run in its package build, with a `/proc` in a folder and stand-ins for systemd,
`mfruitos-core` and the compositor.

`device/processing.sh <user>@<address> [<.deb> ...]` opens Processing on a
Pi's screen, compares its figures with the Pi's, measures what it takes itself,
and asks you to quit the file manager in it, and to force one to quit that
hangs. The file manager must be closed before.

`session/run.sh` is the session test. It installs the desktop packages from
`build/out/` with apt in a container made from the Raspberry Pi OS Lite image
(`conversion/raspios-image.sh` makes it), so labwc, cage, greetd and Qt are
the Raspberry Pi's, and runs `test_session_dpkg.py` and `test_greeter.py`
there: the files, units and defaults the packages install; `mfruitos-session`
in labwc on wlroots' headless backend, with the shell a layer-shell surface
on the background layer and a new app's window maximised under the mFruit
title bar; GTK and Qt apps with the mFruit accent; Settings, searched with
the keyboard, a page slid in and out, and its Wi-Fi page turning the
stand-in NetworkManager's Wi-Fi off and on; mFruit Store, which installs VLC
with the real PackageKit from the archives the image uses, waits while the
test has apt's lock, opens it and removes it; Processing, which lists the file
manager and quits it; the password prompt, for which
polkit is a stand-in (`fakepolkit.py`), as a container has no login session,
but polkit's own helper checks the passwords with PAM; and the login screen in
cage. `test_two_screens_dpkg.py` has a desktop of its own with two headless
screens: the same picture on both, one across both, and one of them alone,
first with labwc alone and then with the shell, where they are chosen with the
keyboard and one is pulled out.
Pictures go to `build/out/session-test/session/`. Last it runs
`test_system_dpkg.py`: it starts a system bus with Raspberry Pi OS's
configuration, makes an administrator and a user who is not one, and has
each change the time zone through `mfruitos-system`, with the real polkit and
`raspi-config`, from a terminal with `pkttyagent` in it. The user who is not
an administrator is asked for an administrator's password: their own is
refused, the administrator's works. CI runs it after the conversion test; it
needs Docker and sudo.

`device/session.sh <user>@<address>` checks the same on a real Pi with a
screen: it booted to the login screen, you log in on the Pi, the session and
the shell run, and the shell comes back within 3 seconds when killed while
an app keeps running.

`conversion/` is the conversion test. `conversion/run.sh` follows
[docs/convert.md](../docs/convert.md) in a container made from the Raspberry
Pi OS Lite image, against an archive built from the packages in `build/out/`
and served at the archive's real address, then runs `conversion/check.sh`.
That also checks the Raspberry Pi tools are there and update from the Raspberry
Pi archive. Then `conversion/raspi-tools.sh` drives
[platform/pi/raspi.py](../platform/pi/README.md) against the real raspi-config
there, on Raspberry Pi OS's stock boot files. CI runs it after
`make packages`; it needs Docker and sudo.

`device/convert-pi.sh <user>@<address>` does the same conversion on a real
Raspberry Pi over SSH, against the published archive, and adds the checks that
need the hardware (`vcgencmd`, `rpi-eeprom-update`, `rpicam-hello`, `pinout`).
`device/pi-tools.sh <user>@<address> <profile>` runs the tool checks and
`raspi-tools.sh` on a converted Pi, then turns on I2C, SPI, the serial port and
camera detection, restarts it, and checks the device nodes that
`hardware/profiles/<profile>/interfaces.env` lists and that Bluetooth stays;
`device/pi-interfaces.sh` is its part that runs on the Pi. Both save the
session in `build/out/device/`.

`test_raspi.py` tests `platform/pi/raspi.py` against a stand-in for
raspi-config.

`test_pi_dev.py` checks what `mfruitos-pi-dev` depends on, and that each of
its examples is Raspberry Pi's tutorial code, unchanged below the comments it
adds. Where GPIO Zero, smbus2 and the BME280 library are installed, it also
runs the examples with `conversion/run-examples.py` and checks that the script
catches a changed example; the build container does not have them, so there
those tests skip. The conversion test runs `conversion/pi-dev.sh` last: it
installs `mfruitos-pi-dev` from the test archive with apt, checks that every
package it brings is installed, that Picamera2, libcamera, GPIO Zero, lgpio and
rpicam-apps come from the Raspberry Pi archive and that Python imports them
from those packages and not from pip, runs the tools, then runs each installed
example, unchanged, as the user with ID 1000 with `run-examples.py`: GPIO
Zero's mock pins for the LED and the button, a simulated BME280 with the
datasheet's worked example for the sensor, and for the camera a stand-in made
from the installed Picamera2 class, which fails on any method or argument that
Picamera2 does not have. Then it removes the package.
`device/pi-dev.sh <user>@<address> <profile>` runs the four examples on a Pi
with the real parts: you watch the LED and press the button.

`test_venv.py` runs `mfruit-venv` and its bash function from
`packages/mfruitos-venv/` with apt's Python: a new environment that sees apt's
packages, activation by the function and an offline `pip install` into it,
going back to an environment, each refusal, the warning about a pip copy of
Picamera2 or libcamera, and the profile script in bash, bash in POSIX mode and
dash. pip installs wheels that `conversion/make-wheel.py` writes, so nothing
uses the network. The build container has `python3-venv` for it. The
conversion test then runs `conversion/venv.sh`: it installs `mfruitos-venv`,
runs `conversion/venv-user.sh` as the user with ID 1000 in login shells
(`mfruit-venv myproj && pip install requests` from PyPI, GPIO Zero and
Picamera2 imported from apt's files in the environment, an LED on GPIO Zero's
mock pins, `pip install picamera2` keeping apt's copy, and the warning and the
fix for a pip copy), then removes and purges the package and checks that login
shells still start cleanly. `device/venv.sh <user>@<address>` runs
`venv-user.sh` on a Pi over SSH.

`test_boot_config.py` runs the `mfruitos-boot-config` helper on copies of the
boot files of a new Raspberry Pi OS image (`fixtures/`), and checks the text
the package ships against the firmware's rules. `test_boot_config_dpkg.py`
installs, reinstalls, removes and purges the built package with dpkg and
checks that the user's own lines come through unchanged. It writes
`/boot/firmware`, so it runs only through `make pkgtest`, as root in a
throwaway container, and refuses to run where a boot partition exists.

`test_plymouth_theme.py` checks the `mfruitos-plymouth-theme` theme file, its
initramfs hook and the images its build draws. `test_plymouth_theme_dpkg.py`,
run by `make pkgtest`, installs the package with apt, checks how it sets and
gives back the Plymouth theme, builds an initramfs with `mkinitramfs` for a
stand-in kernel and checks the theme, the logo and Inter are in it. Then it
runs `plymouthd` with its X11 renderer on a virtual screen (Xvfb) in boot,
shutdown and reboot mode. It checks the picture and saves screenshots to
`build/out/pkgtest/`.

`test_firstboot.py` runs the scripts of `mfruitos-firstboot` and
`mfruitos-update` with stand-ins for `systemctl`, `vcgencmd` and `apt-get`:
the first-boot script turns on the update timer, leaves the welcome and
writes its done mark last; it runs again to the same result, and after a
cut-off part way through it leaves no mark, so it runs again and finishes.
The welcome shows once. The power check reads `get_throttled` values. The
update check counts a simulated full upgrade, keeps the old count when apt
fails, and the login line says how many updates there are; the APT hook
removes the count that both use. It checks the units, which units each package turns on,
and runs `systemd-analyze verify` where it is installed.
`test_firstboot_dpkg.py`, run by `make pkgtest`, installs both packages with
apt: the first-boot and power services are turned on and the timer is not,
the first-boot script turns the timer on, an apt run removes the update
count, remove keeps the timer choice and purge
takes everything away.

`test_image_build.py` checks the pi-gen setup of the image: the submodule is
pi-gen's `arm64` branch at the commit `build/pi-gen-stage/README.md` names,
`build/pi-gen-config` makes only the settings it should, and the stage's
`prerun.sh` is executable. It checks the stage installs the five packages
after adding the archive, that its archive files are links to the packages'
own, that its `00-run.sh` writes the key and the source file byte for byte as
the packages install them, and that it exports the image. Then it runs `build/image.sh` with a stand-in for
Docker, so pi-gen's own `build-docker.sh` runs: the build gets pi-gen's files
at the pinned commit, the config and the mFruit OS stage with its links
replaced by the files, stage2 does not export an image, the container is
privileged and told pi-gen's commit, and what pi-gen deploys ends up in the
output folder. It skips the parts that need the submodule when it is not
checked out.

`image/check-image.sh build/out/image` checks an image `build/image.sh` made,
without booting it: every stage ran, the sizes and checksums in `.os.json`, a
FAT boot and an ext4 root partition, `cmdline.txt` and `fstab` pointing at the
image's own partitions, the host name `mfruit`, `/etc/rpi-issue` naming
stage-mfruitos, and `mfruitos-boot-config`'s block in `config.txt` and splash
options in `cmdline.txt`. Then it makes a container from the root file system
and runs `image/inside.sh` in it: os-release says mFruit OS, the `mfruitos-*`
packages are installed with their files as packaged, `apt-get update` reads
the mFruit OS archive with no errors or warnings, each `mfruitos-*` package is
the archive's newest version at priority 1001, the Plymouth theme is
`mfruitos`, and the examples and `mfruit-venv` are there. It leaves a copy of the image's os-release beside the image, for the
release. It needs sudo, Docker and the network. Last, `image/first-boot.sh` boots the root file
system twice with systemd in a privileged container: at the first boot
`mfruitos-firstboot` runs and finishes before logins are allowed, turns on
the update timer and leaves the welcome, and the power check is skipped for
want of `/dev/vcio`; at the second it does not run again. Raspberry Pi's own
first boot needs the hardware and the boot partition, so it only partly runs
there. After each boot nothing may listen on the network but `avahi-daemon` and a DHCP client.
systemd's own first-boot step, which would turn on every unit with no preset
against it (SSH among them), is held back in the container, as the Pi's
read-only root file system holds it back at a real first boot.
The **Image** workflow runs all of this after each build.

`device/gallery.sh <user>@<address> [<.deb>]` runs the Gallery on a Raspberry
Pi's screen, on the user's Wayland desktop or, with none, full screen: it
scrolls through every token in light and dark and passes at 58 frames a
second or more, drawn with OpenGL, and brings back its pictures.
`device/gallery-pi.sh` is its part that runs on the Pi.

`test_github.py` checks the GitHub side of the repository. Every `uses:` in
`.github/` names an Action at a full commit SHA with its release in a comment
(`@<sha> # v6.1.0`), each Action at one commit in every workflow; a tag, a
branch or a short SHA fails. The ruleset for `main` in
`.github/rulesets/main.json` targets the default branch, has no bypass list,
blocks force pushes and deletion, needs a pull request with no approval from a
second person, and requires checks that are jobs of a workflow every pull
request runs.

`github/check-repository.sh [--push <remote>]` reads the live settings of
[docs/security/repository.md](../docs/security/repository.md) through the
GitHub CLI: the rules on `main` and no one to bypass them, secret scanning and
push protection, the owner as the `archive` environment's reviewer, Actions
pinned to a commit and the latest GitHub Pages build. With `--push` it also
pushes an empty commit straight to `main`, which GitHub must refuse; it tries
only when `main` has a pull request rule. It needs `gh` logged in as the owner.

`test_security_rules.py` checks the security rules of
[docs/AGENTS.md](../docs/AGENTS.md) ([docs/security/rules.md](../docs/security/rules.md)).
It runs `build/security/check-package.py`, which `build/package.sh` runs on
every package it builds, on units and packages made up for the test: a root
service without systemd's sandbox, a service systemd does not keep off the
network, a drop-in with a command of its own, a network socket enabled at
install and a D-Bus system service started as root fail; a service with its
own user or the sandbox, user units and local sockets pass. For each service
a D-Bus policy file lets own a name on the system bus, every method of its
interfaces names its polkit actions in an annotation, each action is in a
polkit policy file and in the service's code, and a test reads the
annotations. The product code is searched for what opens a network socket.
Every line of `build/security/exceptions.txt` must name something in the
repository.

## The Whisplay HAT Plus

`test_whisplay.py` checks that PiSugar's files are unchanged, that the overlay,
the firmware settings and the session's labwc configuration say what
`hardware/profiles/whisplay-hat-plus/hat.conf` says, and the scripts that
change the boot partition. The conversion test runs `conversion/whisplay.sh`
last: it installs `mfruitos-whisplay-demo` with apt, checks that DKMS built
both modules for every kernel of Raspberry Pi OS, and removes it. With the HAT,
`device/whisplay.sh <user>@<address> [<.deb>...]` installs the packages,
restarts the Pi, reads what the kernel found, and asks about PiSugar's demo.
