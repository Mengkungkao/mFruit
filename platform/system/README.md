# platform/system: mfruitos-system

`mfruitos-system` serves `org.mfruitos.System1` on the D-Bus system bus: the
computer's own settings, which only an administrator may change (its name,
its time zone, its clock, and the Raspberry Pi's I2C, SPI, serial port,
camera detection, SSH, VNC, Wi-Fi country and how it starts), restarting and
shutting down, what the firmware says about power and heat, and clearing the
downloaded packages.
It runs as root, so that the Settings app never does; polkit decides who may
change what.

| | |
|---|---|
| Bus | the system bus |
| Name | `org.mfruitos.System1` (only root may own it: `org.mfruitos.System1.conf`) |
| Object | `/org/mfruitos/System1` |
| Interfaces | [`org.mfruitos.System1.Settings`](../dbus/org.mfruitos.System1.Settings.xml), [`org.mfruitos.System1.Power`](../dbus/org.mfruitos.System1.Power.xml), [`org.mfruitos.System1.Storage`](../dbus/org.mfruitos.System1.Storage.xml), [`org.mfruitos.System1.Passcode`](../dbus/org.mfruitos.System1.Passcode.xml), [`org.mfruitos.System1.People`](../dbus/org.mfruitos.System1.People.xml) |
| Started by | D-Bus, as root, on the first call (`org.mfruitos.System1.service`), through systemd (`mfruitos-system.service`); it ends after 30 seconds without a call |

The interface files in [`platform/dbus/`](../dbus/README.md) are the
interface, compiled into the program as in `mfruitos-core`: GDBus serves its
introspection from them and refuses a call whose arguments do not match, and
the service does not start if its handlers and the files differ. Their
comments list the settings, their values and the errors.

## The passcode

Six digits that open the login screen, the lock screen and the saved passwords
in place of a person's password, and nothing else ([design](../../docs/superpowers/specs/2027-01-01-passcode-design.md)).
`/var/lib/mfruitos-passcode` keeps its hash for root only (`src/passcode.h`).
The login screen's PAM file runs `/usr/libexec/mfruitos-passcode`; the lock
screen, which runs as the person, and Settings call
`org.mfruitos.System1.Passcode`, which is always about the caller. Setting it
takes the person's own password with the call. After ten wrong tries in a row it is not
taken until the password was right once.

**Waits** ([design](../../docs/superpowers/specs/2027-01-02-wrong-tries-design.md)).
After the fourth wrong passcode in a row the next one waits 1 minute, then 5
and 10 minutes, 1 hour and 2 hours; the same for passwords at the login screen
and the lock screen (`src/tries.h`). The same wrong one again counts once, and
a right one of either forgets all. A restart begins the wait anew.
`mfruitos-waits.path` starts `mfruitos-waits.service` while there is one, which
takes it away when it is over. SSH, `sudo` and polkit's prompt neither count
nor wait.

`Confirm` asks for the person's own password and does nothing else: Settings'
Lock Screen page opens with it.

**Saved passwords** ([design](../../docs/superpowers/specs/2027-01-02-wrong-tries-design.md)).
`gnome-keyring` encrypts what apps save with one password, the login password
as a rule. When a passcode is set, it gets a random key in its place, and
`1000.keyring` keeps that key twice, encrypted with the password and with the
passcode (`src/keys.h`, `src/keyring.h`).

- At a login, PAM's `mfruitos-passcode keyring` opens them with the key that
  the passcode or the password opened. Later the desktop's prompt asks `Open`.
- While the person is logged in the key is in `/run/mfruitos-passcode`, for root
  only: a new password (`passwd`) gets it the first time it unlocks the lock
  screen.
- Without a passcode, `gnome-keyring` has the login password, as before.
- **Losing `1000.keyring` is losing the saved passwords.** Purging the package
  keeps it. `~/.local/share/keyrings/login.keyring.before-passcode` is the file
  as the password opened it, until the first login that opened the new one.
- A password that an administrator resets does not open the key, as with
  `gnome-keyring` alone. The passcode still does, and the password gets the key
  the next time it is used after that. On Settings' Users page the passcode
  goes with the old password, which then is what opens them: the desktop's
  prompt takes it.
- An SD card in another computer: six digits are soon tried, here as with the
  passcode itself. The card is not encrypted.

To end somebody's waits, as an administrator over SSH, with their number
(`id -u`):

```sh
cd /var/lib/mfruitos-passcode && sudo rm -f 1000.tries 1000.wait 1000.password 1000.password-tries 1000.password-wait
```

They take their passcode away themselves, in Settings. For them,
`sudo rm /var/lib/mfruitos-passcode/1000` does; `1000.keyring` has to stay.

## The people

`org.mfruitos.System1.People` adds, changes and deletes who can log in
([design](../../docs/superpowers/specs/2027-01-02-users-page-design.md)). Debian's
AccountsService does the work; `src/people.c` adds what it leaves out:

- nobody deletes themselves, somebody who is logged in, or the only
  administrator;
- a new person gets the groups for what is connected to the computer (sound,
  camera, GPIO, I2C, SPI, serial), but not `input`, whose members can read what
  others type;
- a deleted person's passcode, timed jobs and automatic login go too, and kept
  files are for administrators only, because Linux gives a deleted person's
  number to the next one;
- the key of their saved passwords goes last: nobody can read those any more,
  also in kept files.

Every change asks for an administrator's password, every time.

## From a terminal

```sh
# Every setting, and one
busctl --system call org.mfruitos.System1 /org/mfruitos/System1 org.mfruitos.System1.Settings GetAll
busctl --system call org.mfruitos.System1 /org/mfruitos/System1 org.mfruitos.System1.Settings Get s i2c

# Change one; the reply says whether it waits for a restart
busctl --system call org.mfruitos.System1 /org/mfruitos/System1 org.mfruitos.System1.Settings Set sv i2c b true
busctl --system call org.mfruitos.System1 /org/mfruitos/System1 org.mfruitos.System1.Settings Set sv timezone s Australia/Sydney
busctl --system call org.mfruitos.System1 /org/mfruitos/System1 org.mfruitos.System1.Settings Set sv serial s port

# Set the clock by hand (microseconds since 1970, UTC): first stop it setting itself
busctl --system call org.mfruitos.System1 /org/mfruitos/System1 org.mfruitos.System1.Settings Set sv networkTime b false
busctl --system call org.mfruitos.System1 /org/mfruitos/System1 org.mfruitos.System1.Settings SetTime x "$(date -d '2026-12-26 09:30' +%s)000000"

# What waits for a restart, and restart
busctl --system get-property org.mfruitos.System1 /org/mfruitos/System1 org.mfruitos.System1.Power RestartNeeded
busctl --system call org.mfruitos.System1 /org/mfruitos/System1 org.mfruitos.System1.Power Reboot

# Whether the power supply or heat slows it down: the flags of vcgencmd get_throttled
busctl --system call org.mfruitos.System1 /org/mfruitos/System1 org.mfruitos.System1.Power GetThrottled

# Delete the packages apt has downloaded and installed already
sudo busctl --system call org.mfruitos.System1 /org/mfruitos/System1 org.mfruitos.System1.Storage ClearPackages

# What it did: its log
journalctl -u mfruitos-system
```

Over SSH, or as a user who is not an administrator, polkit wants a password
and `busctl` alone cannot ask for one: it fails with "Interactive
authentication required". Run `pkttyagent` for it, which asks in the
terminal:

```sh
sh -c 'pkttyagent --process $$ & sleep 0.5; exec busctl --system call org.mfruitos.System1 \
    /org/mfruitos/System1 org.mfruitos.System1.Settings Set sv ssh b true'
```

## Settings

Every setting but the time zone, `networkTime`, `keyboardLayout`, `bootTo` and
`panelRotation` is read and changed with
Raspberry Pi's own `raspi-config nonint`, so it changes the same files in the same way as on
Raspberry Pi OS; mFruit OS has no settings tool of its own (the rule in
[AGENTS.md](../../docs/AGENTS.md)). This replaces the Python wrapper
`platform/pi/raspi.py` for the desktop ([decisions](../../docs/decisions.md)),
and keeps its rules:

| Setting | Type | raspi-config | Restart |
|---|---|---|---|
| `hostname` | s | `get_hostname`, `do_hostname` | yes |
| `timezone` | s | read from `/etc/localtime` (else `/etc/timezone`); `do_change_timezone` | no |
| `networkTime` | b | none: systemd-timedated's `NTP` and `SetNTP` | no |
| `keyboardLayout` | s: `au`, `us+dvorak` | none: `XKBLAYOUT` and `XKBVARIANT` in `/etc/default/keyboard`, then `setupcon --save-only -k` | no |
| `i2c` | b | `get_i2c`, `do_i2c` | yes |
| `spi` | b | `get_spi`, `do_spi` | yes |
| `serial` | s: `off`, `port`, `console` | `get_serial_hw`, `get_serial_cons`, `do_serial_cons` then `do_serial_hw` | yes |
| `camera` | b | `get_camera`, `do_camera` (camera_auto_detect) | yes |
| `ssh` | b | `get_ssh`, `do_ssh` | no |
| `vnc` | b | `get_vnc`, `do_vnc` (wayvnc under labwc; `apt-get install wayvnc` first when it is missing) | no |
| `bootTo` | s: `desktop`, `console` | none: systemd's `GetDefaultTarget` and `SetDefaultTarget` | at the next start |
| `autologin` | s: a person's name, or empty | read from `/etc/systemd/system/getty@tty1.service.d/autologin.conf`; `do_autologin` | at the next start |
| `panelRotation` | s: `0`, `90`, `180`, `270` | none: the option `video=DSI-1:panel_orientation=` on the line of `cmdline.txt` | at the next start |
| `wifiCountry` | s | `get_wifi_country`, `do_wifi_country` | no |

- A new value is checked before anyone is asked for a password and before
  raspi-config runs: the type, then the value. That matters most for the
  hostname and the time zone, which raspi-config puts into a `sed` command
  and a path unchecked. A time zone must be a compiled zone file (`TZif`)
  of `/usr/share/zoneinfo`, not under `posix/` or `right/`.
- A change reads the setting, runs raspi-config only if the value differs,
  and reads it back; if it did not change, the call fails and says so.
- One change runs at a time, in a worker thread; reading runs at once, each
  setting in its own thread, so `GetAll` takes as long as the slowest.
- raspi-config gets no input (a dialog fails instead of waiting) and 15
  minutes (VNC may install a server); then it and what it started are
  killed. It runs as for the person who asked (`SUDO_USER`, `SUDO_UID`),
  as `sudo raspi-config` would, with `LC_ALL=C.UTF-8`.
- A serial port that is off with a console in `cmdline.txt`, as on a fresh
  Raspberry Pi OS, reads as `off`.
- raspi-config's boot options (`do_boot_target`, `do_boot_behaviour`) know no
  desktop but LightDM's and fail without it, so `bootTo` asks systemd for the
  default target, as `systemctl set-default` does. `do_autologin` writes the
  text login's drop-in for whoever it runs for, so it runs with the person to
  be logged in as `SUDO_USER`; mFruit OS's login screen reads the same file
  (`start-greetd` in [desktop/greeter](../../desktop/greeter/README.md)).
  Only a person who can log in is taken: a user ID from 1000 to 60000 and a
  shell, as the login screen lists them.
- raspi-config turns wayvnc on under labwc but does not install it. Raspberry
  Pi's package of it turns itself on when it is installed, so the desktop does
  not depend on it: it is installed when someone turns VNC on.
- `panelRotation` is how a built-in screen on a DSI port, such as the
  Whisplay HAT Plus, is turned before anyone has logged in. The kernel tells
  the boot splash, and the login screen reads the line itself. Display in
  Settings sets it along with the person's own setting. Only that one option
  is added, changed or, for `0`, taken away; the line as it was first stays
  in `cmdline.txt.before-rotation`. It is refused with no such screen.
- `keyboardLayout` is what a keyboard types at the login screen and for who
  has chosen no other: mFruit OS's login screen and its session read
  `/etc/default/keyboard`. Only the layout and its variant change there, and
  only to one of xkb-data's list. raspi-config's `do_configure_keyboard`
  would change the file too, but knows no variants, and sets up the console
  under a desktop that runs. The console's own copy is made anew for the next
  start; where there is no `setupcon` the console keeps its layout.
- The clock goes to systemd-timedated, as with `timedatectl`: `networkTime`
  turns systemd-timesyncd (or another time service it knows) on and off, and
  `SetTime` sets the time by hand, from 2000 to 2099. timedated refuses that
  while `networkTime` is on, and the service says so in plain words. Without
  a time service `networkTime` cannot be read: `GetAll` lists it under its
  errors, as any setting that cannot be read. A Raspberry Pi 4 has no
  battery for its clock: it forgets a time set by hand when it is switched
  off.

## Who may change what

polkit's actions ([`org.mfruitos.system1.policy`](org.mfruitos.system1.policy)):

| Action | For | By default |
|---|---|---|
| `org.mfruitos.system1.set-hostname` | `hostname` | an administrator's password, kept 5 minutes |
| `org.mfruitos.system1.set-timezone` | `timezone` | the same |
| `org.mfruitos.system1.set-time` | `networkTime`, `SetTime` | the same |
| `org.mfruitos.system1.set-keyboard` | `keyboardLayout` | the same |
| `org.mfruitos.system1.raspberry-pi` | the rest of the settings | the same |
| `org.mfruitos.system1.clear-packages` | `ClearPackages` | the same, and of an administrator at the screen too |
| `org.mfruitos.system1.power` | `Reboot`, `PowerOff` | anyone at the screen; others an administrator's password |

[`org.mfruitos.system1.rules`](org.mfruitos.system1.rules) lets an
administrator (a member of `sudo`, as polkit's own rules name them) at the
screen make any of these changes without a password, as Raspberry Pi OS
lets them change the network and as the first user's `sudo` needs none.
Only clearing the downloaded packages asks them too: it cannot be undone.
Anyone else, and an administrator over SSH, is asked for an administrator's
password by their polkit authentication agent: on the desktop, the shell's
password prompt ([`desktop/shell`](../../desktop/shell/README.md)), which
shows the action's message. A prompt they put away fails the call with
`org.mfruitos.System1.Error.Cancelled`. With no agent, or a call
that does not allow interactive authorization, the call fails with
`org.freedesktop.DBus.Error.InteractiveAuthorizationRequired`. An app the
person starts from the desktop counts as at the screen: `mfruitos-core`
starts it in their systemd user manager, in no login session, and polkit
then takes the user's session at the screen (logind's display session).

[`mfruitos-packagekit.conf`](mfruitos-packagekit.conf) is about another
service: only root may call `SetHints` of PackageKit, because Debian Trixie's
PackageKit (1.3.1) can be made to run code as root with that call, by any
program and without a password
([GHSA-rrjq-gjgq-xvgj](https://security-tracker.debian.org/tracker/source-package/packagekit)).
mFruit Store and Software Update do without it. Programs that use PackageKit's
own library, such as `pkcon` and GNOME Software, work for root only. The file
goes once Trixie's PackageKit is fixed.

The service asks polkit about the caller's bus name (`system-bus-name`), so
polkit sees the calling process itself; root needs no asking. `Reboot` and
`PowerOff` then go to systemd-logind as root, which ends the session's apps
first and refuses while an app blocks it (an inhibitor).

`RestartNeeded` lists the settings that take effect after a restart and
were changed since the computer started, each with the value it started
with, so that a setting changed back is no longer listed. It is kept in
`/run/mfruitos-system/restart-needed` (`RuntimeDirectory=`, kept when the
service ends), so it outlives the service and goes with the restart.

`GetThrottled` gives the flags of `vcgencmd get_throttled` as they are; the
interface file says what each means. The kernel's own files no longer have
them: `get_throttled` in sysfs went after Linux 6.6, and `rpi_volt` only knows
the voltage. It fails on a computer that is not a Raspberry Pi.

`ClearPackages` runs `apt-get clean`, which empties `/var/cache/apt/archives`:
the packages apt downloaded and has installed already. No app and none of
anyone's files are touched. apt does not wait here while something is being
installed: the call then fails with apt's own words.

## Keeping the Wi-Fi connection

`mfruitos-wifi-keepalive` is a program of its own, with a service of its own.
Some routers forget a computer that has been quiet for a couple of minutes
(the owner's Raspberry Pi 4 was dropped 10 times in 22 quiet minutes, and not
once with a ping every 45 seconds). So while the computer is on Wi-Fi it sends
one ping to the router every 30 seconds.

- It reads the kernel's IPv4 routes each time (`/proc/net/route`) and pings
  the routers of the default routes over Wi-Fi devices (those with
  `phy80211` in `/sys/class/net/`), each on its own device. On a network cable,
  with Wi-Fi off, or joined to no network, it sends nothing.
- Nothing goes further than the router, and the answer is not waited for: a
  router that does not answer pings still hears them.
- It runs as a user of its own with no capability (`DynamicUser=yes`).
  `net.ipv4.ping_group_range`, which `linux-sysctl-defaults` sets, lets anyone
  ping.
- Its log has one line when it finds a network and one when Wi-Fi goes, and
  nothing in between: `journalctl -u mfruitos-wifi-keepalive`.
- `sudo systemctl disable --now mfruitos-wifi-keepalive` turns it off.

Networks with only IPv6 are left out. The tests give it other files with
`MFRUITOS_WIFI_ROUTES` and `MFRUITOS_WIFI_DEVICES`, and `--interval=SECONDS`.

## Setting up a screen that came back

`mfruitos-screens` is a program of its own too. The kernel asks a screen on
HDMI what it is (its EDID) once, when the hot-plug line comes up. A monitor may
take a second or two longer, and then nobody asks again: it has no sound, no
name and no resolutions of its own, and the desktop does not set it up again.
The owner's monitor stayed black or silent like that until the Raspberry Pi was
restarted.

- While a connected HDMI screen has said nothing (`status` is `connected` and
  `edid` empty in `/sys/class/drm/card*-HDMI-A-*/`), it has the kernel ask
  again, after 2, 2, 4, 8, 16 and then 30 seconds.
- Once the screen answers, it has the kernel say that the screen went and, a
  second later, that it came back. The desktop then sets it up from nothing, as
  when the cable is pulled out and in, and the shell looks after its sound.
- After ten times without an answer (three minutes) it leaves the screen as it
  is. On a port that is still forced on it goes on, once a minute, because the
  kernel says nothing there when a screen comes back.
- The desktop may look a moment before the kernel has the screen's resolutions.
  It then has a screen without any, cannot turn it on, and does not look again.
  So when a screen is connected and nothing draws on any (`enabled` is
  `disabled` for all) for five seconds, it is set up again as well, three
  times at most. `/run/mfruitos-screens/gave-up` says that this was no use,
  until a screen is in use or gone. A screen that was in use since it was
  plugged in is left alone: the desktop turned it off, to rest. That is noted
  in `/run/mfruitos-screens/used-*`.
- A port forced on in `cmdline.txt` (`video=HDMI-A-1:...D`) has a picture as
  the computer starts, for a monitor that sleeps until it gets one. But it
  counts as a screen with nothing plugged in, so a monitor on the other port
  would only be the second, and the desktop hears nothing when its own screen
  goes. So once any screen has said what it is, the program lets go of it:
  from then on, until the next start, a port is on while something is plugged
  in. `/run/mfruitos-screens/let-go` says that it did.
- It ends as soon as every screen is all right. udev starts it when a screen
  comes or goes, and systemd once as the computer starts.
- Only root may write to that file, so it runs as root, in systemd's sandbox,
  without any capability, and off the network.
- `journalctl -u mfruitos-screens` says what it did.
  `sudo systemctl mask mfruitos-screens` turns it off.

The tests give it other files with `MFRUITOS_SCREENS_DRM` and
`MFRUITOS_SCREENS_CMDLINE`, another place to write down that it let go with
`MFRUITOS_SCREENS_LET_GO`, and shorter waits with `--pace=PART`.

## The light of the Whisplay HAT

`mfruitos-light` is the fourth program. It runs only where the Whisplay HAT
Plus has its light: `mfruitos-whisplay-drivers` describes the light to the
kernel, and udev starts the service when it is there. The most important of
these shows:

| Light | When |
|---|---|
| Blinking red | a warning that nobody has put away yet |
| Green | a program takes pictures from a camera |
| Orange | a program records from a microphone |
| Steady blue | files are copied to or from a USB drive or a memory card, or over SSH (`scp`, `sftp`, `rsync`) |
| Off | none of these |

It looks once a second. Copying shows for about three seconds longer than it
takes, as it comes in bursts. What a browser downloads does not count, nor the
card the system runs from.

**Warnings.** It reads what sshd, sudo, su, polkit, `mfruitos-system` and the
login and lock screens wrote to the log; journald says which program wrote each line, so
another program cannot imitate them. It warns of

- five wrong passwords or passcodes within ten minutes, at the screen or over
  SSH;
- a login over SSH from a device that had not logged in here before. It knows a
  device by its key, by its network card on the same network, or else by its
  address, and keeps them in `/var/lib/mfruitos-light/known`. Devices that
  logged in before it first ran are only remembered.

Such a warning is a sign, not proof: somebody who mistypes sets it off, and
there are ways into a computer that leave no line in the log. No light does not
mean that nobody is there.

The desktop reads the warnings from `org.mfruitos.Light1`
([`org.mfruitos.Light1.Warnings`](../dbus/org.mfruitos.Light1.Warnings.xml)),
shows each as a notification, and puts it away when the notification is closed.
Whoever is at the screen may do that; anyone else is asked for an
administrator's password (`org.mfruitos.light1.warnings`). From a terminal:

```sh
busctl call org.mfruitos.Light1 /org/mfruitos/Light1 org.mfruitos.Light1.Warnings GetWarnings
busctl call org.mfruitos.Light1 /org/mfruitos/Light1 org.mfruitos.Light1.Warnings Dismiss t 1
```

- It runs as root, so that no app can turn the light off, in systemd's
  sandbox, without the network. Of root's rights it keeps the two that let it
  see which files other programs have open and how much they copied.
- A restart of the service forgets the warnings that were not put away; the log
  (`journalctl -u mfruitos-light`) still has them.
- `sudo systemctl mask --now mfruitos-light` turns it off.

The tests give it a folder that stands for `/` with `MFRUITOS_LIGHT_ROOT`, and
another `journalctl` with `MFRUITOS_LIGHT_JOURNALCTL`.

## Code

A C program on GLib and GIO, as mFruit OS's services are (the owner's
choice, [decisions](../../docs/decisions.md)). It needs nothing but GLib at
run time, and polkit, raspi-config, timedated and logind on the system bus.

| File | What |
|---|---|
| `src/main.c` | The program (`/usr/libexec/mfruitos-system`): options, the log, the bus name, ending when idle |
| `src/config.c` | What it works with (from the environment), who asked, the errors |
| `src/raspi.c` | Running `raspi-config nonint`, with no input and a time limit |
| `src/settings.c` | The settings: checking, reading and changing them |
| `src/timezone.c` | The time zone: reading it, checking names, the zones to choose from |
| `src/clock.c` | The clock: systemd-timedated's network time and setting the time |
| `src/firmware.c` | What the firmware says about power and heat: `vcgencmd get_throttled` |
| `src/restart.c` | `RestartNeeded` and its file |
| `src/authority.c` | Asking polkit |
| `src/service.c` | D-Bus: the interfaces compiled in, the handlers, the signals, the worker threads |
| `src/keepalive.c` | The other program (`/usr/libexec/mfruitos-wifi-keepalive`), plain C: every 30 seconds, a ping to each router on Wi-Fi |
| `src/wifi.c` | Which routers are on Wi-Fi, and the ping |
| `src/screens_main.c` | The third program (`/usr/libexec/mfruitos-screens`), plain C: a screen that came back without a word, set up again |
| `src/screens.c` | When it asks and what it tells the kernel, and the kernel's files |
| `src/light_main.c` | The fourth program (`/usr/libexec/mfruitos-light`): looking once a second, reading the log, and `org.mfruitos.Light1` |
| `src/light.c` | Which colour shows, the LEDs, and what is in use: microphones, cameras, drives, copying over SSH |
| `src/guard.c` | Which lines of the log are a warning, and the devices that have logged in |
| `src/system.gresource.xml` | The interface files the build compiles in |
| `tests/test-*.c` | Unit tests (GLib's test framework), run by `ctest` |
| `tests/raspi-config.sh` | The stand-in for raspi-config that the tests use |
| `org.mfruitos.System1.service` | D-Bus activation (`/usr/share/dbus-1/system-services/`), as root |
| `org.mfruitos.System1.conf` | The system bus's policy (`/usr/share/dbus-1/system.d/`) |
| `mfruitos-system.service` | The systemd unit: `Type=dbus`, `RuntimeDirectory=mfruitos-system` |
| `mfruitos-wifi-keepalive.service` | The keep-alive's systemd unit, without any rights |
| `mfruitos-screens.service`, `60-mfruitos-screens.rules` | The third program's systemd unit, and udev's rule that starts it |
| `mfruitos-light.service`, `70-mfruitos-whisplay.rules` | The light's systemd unit, and udev's rules that start it and let the desktop read the HAT's button |
| `org.mfruitos.Light1.conf`, `org.mfruitos.light1.policy` | The light's bus policy and polkit action |
| `org.mfruitos.system1.policy`, `org.mfruitos.system1.rules` | polkit's actions and rule |
| `org.mfruitos.packages.rules` | polkit's rule for PackageKit: an administrator at the screen installs, updates and removes signed packages, in mFruit Store and in Settings' Software Update, without a password; anyone else's administrator password for a removal is kept a few minutes |
| `mfruitos-packagekit.conf` | The system bus's rule that only root may give PackageKit hints (`/etc/dbus-1/system.d/`) |

Build it and run its unit tests with CMake (it needs `libglib2.0-dev`):

```sh
cmake -S platform/system -B build/system && cmake --build build/system && ctest --test-dir build/system
```

Under systemd its log goes to the journal with each message's priority;
otherwise each message is a line on stderr. Each change is logged, with who
asked; `--debug` or `MFRUITOS_SYSTEM_DEBUG=1` logs polkit's answers too.
`--idle=SECONDS` sets when it ends (0: never). For tests,
`MFRUITOS_SYSTEM_RASPI_CONFIG` names another raspi-config,
`MFRUITOS_SYSTEM_ROOT` a folder that stands for `/` for the time zone's
files, and `MFRUITOS_SYSTEM_TIMEOUT` the seconds raspi-config may take;
`RUNTIME_DIRECTORY` (from systemd) is where `RestartNeeded` is kept.

## Tests

- `tests/` here: unit tests in C for running raspi-config (with scripts in
  its place: output, failures, environment, no input, the time limit), the
  settings against the stand-in, the time zone, the times the clock takes,
  `RestartNeeded`, and the interfaces compiled in. The package build runs them too.
- [`tests/test_system.py`](../../tests/test_system.py): builds this folder
  (no warnings allowed) and runs the unit tests, checks the bus policy,
  unit and polkit files, then runs the service on a private bus that stands
  for the system bus, started by D-Bus activation and driven with `busctl`
  and GDBus, with the raspi-config stand-in and stand-ins for polkit,
  timedated and logind ([`tests/fakepolkit.py`](../../tests/fakepolkit.py)).
  `MFRUITOS_SYSTEM_BUILD=<folder>` tests a build made elsewhere, such as one
  with `-fsanitize=address,undefined`.
- [`tests/test_light.py`](../../tests/test_light.py): the light's program on a
  private bus, with files for the LEDs and a log that the test writes.
- [`tests/test_system_dpkg.py`](../../tests/test_system_dpkg.py), in the
  session test (CI): the package installed on Raspberry Pi OS Lite, on a
  real system bus with the real polkit and raspi-config: a user who is not
  an administrator is asked for a password (by `pkttyagent`), an
  administrator succeeds.
- [`tests/device/system.sh`](../../tests/device/system.sh): on a Pi, with
  systemd, logind and the real raspi-config: an administrator over SSH
  types their password, at the screen needs none, I2C goes over and back
  with `RestartNeeded` following, and a user who is not an administrator is
  asked for an administrator's password.

## Limits

- A change made with raspi-config itself, not through the service, is not
  in `RestartNeeded`.
- raspi-config can set a Wi-Fi country but not take it away.
