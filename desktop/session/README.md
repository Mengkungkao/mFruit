# mFruit OS desktop session

`mfruitos-session` and the configuration it runs: the
[labwc](https://labwc.github.io/) Wayland compositor with the mFruit OS
settings, and the shell as a systemd user service.

| File | Installed as |
|---|---|
| `mfruitos-session` | `/usr/bin/mfruitos-session`: the session's environment and keyboard layout, the VT cleared and its cursor hidden, then `labwc --merge-config`, printing to the journal (`journalctl -t labwc`) |
| `labwc/rc.xml` | `/etc/xdg/labwc/rc.xml`: the mFruit theme and Inter, title bar buttons, how windows open, the keys below |
| `labwc/menu.xml` | `/etc/xdg/labwc/menu.xml`: the window menu, and Log Out |
| `labwc/environment` | `/etc/xdg/labwc/environment`: Qt apps follow the GTK theme; the Adwaita pointer |
| `labwc/autostart`, `labwc/shutdown` | `/etc/xdg/labwc/`: start and stop `mfruitos-session.target` |
| `systemd/mfruitos-session.target` | `/usr/lib/systemd/user/`: binds `graphical-session.target` and wants `mfruit-shell.service`, the on-screen keyboard's `app-squeekboard@autostart.service`, `mfruitos-displays.service` and `mfruitos-user-folders.service` |
| `systemd/mfruitos-displays.service` | `/usr/lib/systemd/user/`: puts the screens back as Settings set them, with `kanshi` |
| `systemd/mfruitos-user-folders.service` | `/usr/lib/systemd/user/`: makes Desktop, Downloads, Pictures and the others at the first login, with `xdg-user-dirs-update` |
| `systemd/xdg-desktop-portal-rewrite-launchers.service.d/mfruitos.conf` | `/usr/lib/systemd/user/`: the desktop comes up beside that service, not after it |
| `systemd/mfruitos-preload.service`, `preload` | `/usr/lib/systemd/system/`, `/usr/libexec/mfruitos-session/`: beside the login screen, reads the files the desktop starts from into memory |
| `mfruitos.desktop` | `/usr/share/wayland-sessions/`: the session, for display managers that list sessions |

## How it starts

1. greetd runs `mfruitos-session` for the person who logged in, in a logind
   session with the systemd user manager and its D-Bus session bus.
2. `mfruitos-session` sets `XDG_CURRENT_DESKTOP=mFruit:wlroots`, takes the
   keyboard layout from `/etc/default/keyboard` (the file `raspi-config` and
   Imager write) and runs labwc. greetd gives the session its VT as the
   terminal, in text mode, and the console shows there until labwc draws:
   `mfruitos-session` clears it and hides its cursor, and labwc and the
   programs it starts print to the journal, not onto the screen.
3. labwc hands `WAYLAND_DISPLAY` and its other variables to systemd and
   D-Bus, then runs `autostart`, which starts `mfruitos-session.target`.
4. The target pulls in `graphical-session.target` and `mfruit-shell.service`.
   The screen stays black, as the login screen left it, until the shell
   brings the whole desktop in at once. The shell draws as layer-shell
   surfaces, so it stays out of the window stack and the window switcher.
   The target also wants `app-squeekboard@autostart.service`, Raspberry Pi's
   on-screen keyboard as `raspi-config`'s Onscreen Keyboard option sets it
   (Display Options, or `raspi-config nonint do_squeekboard S1|S2|S3`): the
   option writes `/etc/xdg/autostart/squeekboard.desktop` to start it always
   (`sbout`) or only with a touch screen (`sbtest`), or removes it, and
   systemd's XDG autostart generator makes the unit from that file. labwc's
   `autostart` runs no XDG autostart files, so the unit is asked for by
   name; with the option off there is no unit and nothing starts. The status
   bar's Keyboard button shows and hides it, and starts it if it isn't
   running.
5. Log Out (in Control Centre, or Super+Escape) ends labwc; `shutdown` first stops
   `graphical-session.target`, and the shell with it, then takes
   `QT_QPA_PLATFORMTHEME` back out of systemd (labwc takes back its own
   variables).

## The screens as they were set

labwc starts each screen at its own preferred resolution, at 100% and
upright, and keeps nothing. Settings' Display page has labwc change them and
writes what is kept to `~/.config/mfruitos/displays.conf`: a
[kanshi](https://git.sr.ht/~emersion/kanshi) profile for each set of screens
that was ever set up. `mfruitos-displays.service` runs `kanshi` on that file,
so the settings are there again at the next login and when a screen is
plugged in. Without the file it does not start (`ConditionPathExists`), and
Settings starts it with the first setting it saves. Remove the file to go
back to labwc's own choice.

A person's own `~/.config/kanshi/config` is neither read nor changed. Do not
run a second `kanshi` beside this one: they would both set the screens.

## The person's folders

`mfruitos-user-folders.service` runs `xdg-user-dirs-update` at each login. The
first time it makes Desktop, Downloads, Documents, Pictures, Music, Videos,
Public and Templates in the home folder, named in the person's language, and
notes them in `~/.config/user-dirs.dirs`; after that it leaves alone what is
there, and a folder that was removed stays away. Other desktops do this from
`/etc/xdg/autostart/xdg-user-dirs.desktop`. labwc runs no such files, and
systemd's generator leaves that one out, for its
`X-GNOME-Autostart-Phase=Initialization`. Without the folders, the file
manager said “The specified directory '/home/…/Desktop' is not valid”.

## Ready before the login

Read from an SD card, the desktop takes about twice as long to start the
first time after the computer has. On a Raspberry Pi 4B on 2026-12-24 and 25,
from the login to the shell's first picture: 3.6 and 3.9 seconds the first
time, 2.0 seconds at a later login, with the files still in memory.

So `mfruitos-preload.service` starts with the login screen and reads those
files while someone types their password: labwc, the shell and what they
load, and the installed apps' icons (`preload --list` prints them). It gives
way to everything else (`IOSchedulingClass=idle`, `CPUSchedulingPolicy=idle`)
and runs as nobody (`DynamicUser=yes`). It keeps nothing: the kernel holds
what was read for as long as it has memory to spare. On a computer that boots
to the console it does not run.

## The shell comes back

`mfruit-shell.service` has `Restart=on-failure` and counts a plain kill as a
failure too, so systemd starts a new shell half a second after one crashes or
is killed. On a Raspberry Pi 4B the new shell has drawn its background about a
second after the kill.
Apps keep running: labwc, not the shell, holds their windows, and apps do not
run inside the shell's service.

## Windows

As on a Mac when the screen is a monitor, as on an iPad when it is a
built-in one:

| | Monitor (HDMI) | Built-in screen (`DSI-1`, `DSI-2`, `eDP-1`, `LVDS-1`) |
|---|---|---|
| An app opens | as a window at its own size, or in full screen if it was left so | in full screen |
| Settings, dialogs, windows of a fixed size | at their own size | at their own size |

The title bar has round buttons at its left: close, minimise, full screen.
Full screen is labwc's maximised state: the window fills the room under the
status bar and has no title bar (`maximizedDecoration` is `none`), and its
buttons are in the status bar, which the shell draws. That leaves an app that
covers everything, such as a video, a state of its own.

For half the screen, drag a window to the left or right edge (a corner gives
a quarter, the top full screen), right-click the full-screen button, or press
Super+Left or Super+Right. Super+Up is full screen, Super+Down a window again.

The rules in `rc.xml` that open an app in full screen ask for the built-in
screens by name, as labwc cannot ask what kind a screen is. Some X11 apps
name no type for their windows, which labwc then does not count as normal:
the terminals and Thonny have rules of their own, by window class, which
leave their dialogs alone. On a monitor, the shell opens an app as it was
left.

## Keys

labwc's own keys (Alt+F4, Super+arrows and the rest) stay, and the session
adds the shell's. Each calls a method of `org.mfruitos.Shell` (session bus)
with `busctl`:

| Key | Does |
|---|---|
| Super, pressed and released on its own | Opens or closes the shell's app search (`ToggleSearch`). labwc skips it when another key is pressed in between, so Super+key shortcuts still work |
| Alt+Tab, Alt+Shift+Tab | The shell's app switcher (`NextWindow`, `PreviousWindow`), in place of labwc's own: let go of Alt to switch |
| Super+Tab | The app switcher with no Alt to hold (`ToggleSwitcher`): it stays until a window is chosen |
| Super+S | Control Centre (`ToggleControlCentre`) |
| Super+L | The lock screen (`mfruitos-lock.service`; needs no shell) |
| Super+P | How several screens work together, in Control Centre (`ToggleScreens`) |
| Super+N | Notification Centre (`ToggleNotifications`) |
| Super+D | Moves every window out of the way to show the home screen, and back |
| Ctrl+Shift+Escape | Processing, to see what is busy and end an app that hangs. `mfruitos-core` starts it (`org.mfruitos.Core1.Apps`), so it works without the shell |
| Super with + or -, or with the mouse wheel | Everything on the screen larger or smaller, following the pointer; Super+0 turns that off and on again. labwc does it itself (`<magnifier>`) |
| Super+Escape | labwc's menu with Log Out, which works without the shell |

While the shell is not running (for the second it takes to come back),
Alt+Tab, Super+Tab, Super+S, Super+P and Super+N do nothing.

## Your own settings

labwc runs with `--merge-config`, so files in `~/.config/labwc/` add to
these and win where they differ. Dark Mode in Control Centre writes
`<theme><name>mFruit-Dark</name></theme>` (or `mFruit`) into your `rc.xml`
for the dark title bars, and leaves the file alone if it names another
theme. Window rules add
up rather than replace each other: to have apps open at their own size, add a
rule that undoes the maximise:

```xml
<windowRules>
  <windowRule identifier="*">
    <action name="UnMaximize" />
  </windowRule>
</windowRules>
```

Raspberry Pi OS with Desktop ships its own files in `/etc/xdg/labwc/`, so
this package installs on Raspberry Pi OS Lite, which mFruit OS is made from,
and not alongside that desktop.
