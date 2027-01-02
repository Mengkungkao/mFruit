# mFruit OS login screen

`mfruitos-greeter`: the time and date, the people who can log in, a password
field, and Restart and Shut Down, in the MFruit design (dark). It is a
[greetd](https://git.sr.ht/~kennylevinsen/greetd) greeter.

| File | What |
|---|---|
| `src/` | The QML module `MFruit.Greeter`, in C++: `GreetdClient` (greetd's JSON protocol on its socket), `UserModel` (the people who can log in, from the password database and `/etc/login.defs`) `Power` (Restart and Shut Down through systemd-logind) and `Keyboards` (whether a keyboard is connected, from [`desktop/common`](../common/keyboards.h), as the shell has it) |
| `qml/LoginScreen.qml` | The login screen, also in `MFruit.Greeter`, with `ClockFace.qml`, `EntryPlaces.qml`, `PasswordField.qml` and `ScreenKeyboard.qml` from [`desktop/common/qml/login`](../common/qml/login), which the lock screen has too |
| `Main.qml` | The window, run by Qt's `qml` tool; `mfruitos-greeter` starts it |
| `greeter-session` | What greetd runs as `_greetd`: the keyboard layout from `/etc/default/keyboard`, the VT cleared and its cursor hidden, then `cage -s -d -- mfruitos-greeter`, printing to the journal (`journalctl -t mfruitos-greeter`) |
| `greetd/`, `start-greetd` | `/etc/greetd/mfruitos.toml` (VT 1) and the drop-in that makes `greetd.service` run `start-greetd`, which starts greetd with it, and stop the text login on tty1 |
| `pam/mfruitos-login`, `pam/mfruitos-greeter` | `/etc/pam.d/` files that `mfruitos.toml` names: PAM for the people who log in (with a password or automatically) and for the login screen itself, made from LightDM's, the login of Raspberry Pi OS's desktop. greetd's own files include `/etc/pam.d/login`, whose `pam_motd` would run the login message where nobody sees it, using up the one-time welcome after the first boot. The login screen's file lets only `_greetd` through |
| `plymouth/`, `plymouth-quit` | A drop-in for `plymouth-quit.service` that runs `plymouth-quit`: when greetd is starting, greetd's VT is cleared and its cursor hidden under the splash, and the splash quits with `--retain-splash`, so its last picture stays until greetd starts the login screen |
| `systemd/mfruitos-login-generator` | A systemd generator: the login screen does not wait for the network ([below](#not-waiting-for-the-network)) |
| `systemd/mfruitos-boot-to-desktop.service`, `boot-to-desktop` | Make the graphical target the default once, after Raspberry Pi's first-boot setup |

## How a login goes

1. At boot, greetd (`display-manager.service`) runs `greeter-session` as
   `_greetd` on virtual terminal 1, where the boot splash is. It starts
   cage, a Wayland compositor that shows one app on the whole screen and
   nothing else, with the greeter in it. No text shows in between: greetd
   conflicts with `getty@tty1.service`, so the text login does not start on
   tty1 (as GDM does), and the splash keeps its last picture on the screen
   until greetd starts the login screen. greetd then puts the VT back in
   text mode, and the console shows until cage draws: `plymouth-quit`
   clears it and hides its cursor while the splash still hides it, and what
   cage and the greeter print goes to the journal, so that moment is black.
   Ctrl+Alt+F2 to F6 still give text consoles, and SSH is not touched. On a boot to the console (`multi-user.target`) greetd does
   not start and tty1 has its text login as before.
2. The greeter asks greetd to log the chosen person in
   (`create_session`). PAM's questions come back: the password typed is the
   answer to the first secret one, and PAM's other messages are shown.
3. When PAM accepts, the greeter asks greetd to start `mfruitos-session`
   (`start_session`) with `XDG_SESSION_TYPE=wayland`,
   `XDG_SESSION_DESKTOP=mfruitos` and `XDG_CURRENT_DESKTOP=mFruit:wlroots`,
   Meanwhile the clock, the password field and Restart and Shut Down fade,
   and an indicator (the theme's `ActivityIndicator`) turns where the field
   was. greetd is ready within a moment, but the indicator turns for 0.3 s
   at least, so it is seen; then the screen fades to black and the greeter
   quits. greetd starts the session once cage has gone: the VT is black
   until labwc draws, then the wallpaper comes up.
4. A wrong password shakes the field (not with Reduce Motion) and says so.

Who chose a passcode on Settings' Lock Screen page gets six dots in place of
the password field, with number buttons when there is a touch screen or no
keyboard connected. The dots turn into the password field when that is asked
for, and back. The sixth digit submits. To greetd it is what was typed:
`/etc/pam.d/mfruitos-login` has `mfruitos-system`'s
`/usr/libexec/mfruitos-passcode` check it before the password is looked at.
After ten wrong ones in a row only the password works, until it was right
once ([design](../../docs/superpowers/specs/2027-01-01-passcode-design.md)).

Either opens the saved passwords (`gnome-keyring`) too, for who set the passcode
with `mfruitos-system` 0.22 or later: the PAM file's last line has it hand over
their key once the session's `gnome-keyring` runs.

From the fourth wrong passcode or password in a row on, the next one waits: the
pane says "Locked" and how long still (`WaitPane.qml` and `TryWait`, in
[desktop/common](../common)), and the other of the two works meanwhile
([design](../../docs/superpowers/specs/2027-01-02-wrong-tries-design.md)).

The person who logged in last comes first next time
(`/var/lib/greetd/.config/mfruitos-greeter.conf`).

## Not waiting for the network

`greetd.service` waits for `systemd-user-sessions.service`, which lets people
log in, and that one waits for `network.target`: on a Raspberry Pi 4 about
three seconds, until NetworkManager runs. The wait is for people and home
folders that come over the network. systemd has waits for just those
(`nss-user-lookup.target` and `remote-fs.target`), and they stay.

A drop-in cannot take an `After=` back, so `mfruitos-login-generator` puts a
copy of the installed unit without that name in
`/run/systemd/generator.early/`, at each boot. It makes nothing when the unit
is missing, reads differently, or somebody has one of their own in
`/etc/systemd/system`; the boot then goes as systemd has it. To see whether it
did: `systemctl cat systemd-user-sessions`. To turn it off:

```sh
sudo mkdir -p /etc/systemd/system-generators
sudo ln -s /dev/null /etc/systemd/system-generators/mfruitos-login-generator
```

As the order holds both ways, sessions and the network now also end side by
side when the computer shuts down.

## Logging in automatically

Settings (the Raspberry Pi page) and `raspi-config` keep who is logged in
without a password in one file, the drop-in that raspi-config writes for the
text login on tty1: `/etc/systemd/system/getty@tty1.service.d/autologin.conf`.
`start-greetd` reads it whenever greetd starts. When it names someone who can
log in (a user ID from 1000 to 60000 and a shell), greetd gets a
configuration in `/run/mfruitos-greeter/` that is `mfruitos.toml` with an
`[initial_session]`: greetd runs `mfruitos-session` as them, once per boot,
and logging out shows the login screen. In every other case, and if anything
goes wrong on the way, greetd reads `mfruitos.toml` and the login screen
shows. An `[initial_session]` of your own in `mfruitos.toml` is left alone.

## Several screens

cage stretches the one window it shows over all screens, side by side. The
login screen takes the place of the first one in it, the one that was there
first, and the others stay black. A screen that is connected but has no
picture size, such as a monitor that is still waking up, does not count. Nor
does an HDMI port that has not said what is plugged into it, as long as there
is another screen: `cmdline.txt` can force a port on (`video=HDMI-A-1:...D`),
and it then counts as connected with no cable in it. When the first is
unplugged, the login screen moves to the next. Which screen is
the main one in the desktop is each person's own choice, which the login
screen cannot know before they log in.

## A built-in screen, turned

A panel on a DSI port, such as the Whisplay HAT Plus, is turned here as it was
set in Settings (Display). A person's own settings are not there before they
log in, so Settings has `mfruitos-system` write it to the line of
`/boot/firmware/cmdline.txt` (`video=DSI-1:panel_orientation=right_side_up`
for 270°), where the kernel finds it for the boot splash.
`mfruitos-greeter` reads the same line and starts kanshi with it: cage itself
cannot turn a screen.

Nor does cage know which screen a touchscreen belongs to. It spreads the panel
over all screens, so a touch landed elsewhere as soon as there was a second
one, or a turned one. `PanelTouch` puts each touch where the finger is, and
passes it on as the mouse; a second finger takes over from the first. A
touchscreen that is not built in is left as cage has it.

## Where things are

What is typed is at the same place as on the lock screen: both take it from
`EntryPlaces.qml`. With the number buttons the person's name is over the dots,
where the lock screen says what to enter, and the time is small, at the top
right. At a monitor with a keyboard the picture, the name and the field are
near the bottom, under a large clock.

**Change User**, at the top left, lists everyone who can log in, and last
**Other User**, for somebody who is not in the list: their name is typed.

## The on-screen keyboard

`ScreenKeyboard.qml` comes up from the bottom edge when a field is pressed
and no keyboard is connected, and with the button at the bottom left,
always; connecting a keyboard hides it. It is the same rule as on the
desktop, but not the same keyboard: squeekboard needs a compositor with
panels and input methods, and cage shows one app and nothing else.

It types straight into the field, so it does not follow the keyboard layout:
it has the 95 characters of a US keyboard, on three pages. A password with
another character needs a real keyboard. What does not fit above it makes
room: at a monitor the clock, and on a small one the person's picture.

On a small screen the round button is about 3 mm across, so it is pressed by
a finger beside it too, and one that slips off it; no press falls between two
keys. The button turns from the press until the password has been checked.

## Booting to it

Raspberry Pi's first-boot user setup (`userconf`, run by cloud-init for
Imager's settings or by `userconfig.service` on the console) makes the
console the default target unless lightdm is enabled, and mFruit OS does not
use lightdm. So `mfruitos-boot-to-desktop.service` runs at each boot until it
has, once, after that setup: it makes `graphical.target` the default, starts
it, and leaves `/var/lib/mfruitos-greeter/boot-to-desktop`.

After that, `raspi-config`'s console boot option (B1 or B2) stays. Its
desktop options (B3, B4) ask for lightdm and do nothing; to boot to the
login screen again choose Start To on Settings' Raspberry Pi page, or run
`sudo systemctl set-default graphical.target`.

## Build and run from here

The module is C++ and QML, built with CMake against Qt 6.8:

```sh
cmake -S desktop/greeter -B build/greeter && cmake --build build/greeter
```

`build/greeter/qml/` then holds `MFruit/Greeter`. With
`-DMFRUITOS_QML_IMPORT_PATH=desktop/themes` (the directory that holds the
MFruit module), `ctest` in the build directory lints every QML file and fails
on any warning; the package build does that. The tests drive the login
screen with a stand-in greetd; see [tests/test_greeter.py](../../tests/test_greeter.py).
