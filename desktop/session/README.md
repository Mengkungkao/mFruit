# mFruit OS desktop session

`mfruitos-session` and the configuration it runs: the
[labwc](https://labwc.github.io/) Wayland compositor with the mFruit OS
settings, and the shell as a systemd user service.

| File | Installed as |
|---|---|
| `mfruitos-session` | `/usr/bin/mfruitos-session`: the session's environment and keyboard layout, the VT cleared and its cursor hidden, then `labwc --merge-config`, printing to the journal (`journalctl -t labwc`) |
| `labwc/rc.xml` | `/etc/xdg/labwc/rc.xml`: the mFruit theme and Inter, title bar buttons, apps open maximised, the keys below |
| `labwc/menu.xml` | `/etc/xdg/labwc/menu.xml`: the window menu, and Log Out |
| `labwc/environment` | `/etc/xdg/labwc/environment`: Qt apps follow the GTK theme; the Adwaita pointer |
| `labwc/autostart`, `labwc/shutdown` | `/etc/xdg/labwc/`: start and stop `mfruitos-session.target` |
| `systemd/mfruitos-session.target` | `/usr/lib/systemd/user/`: binds `graphical-session.target` and wants `mfruitos-splash.service`, `mfruit-shell.service` and the on-screen keyboard's `app-squeekboard@autostart.service` |
| `systemd/mfruitos-splash.service` | `/usr/lib/systemd/user/`: swaybg shows the picture of the wallpaper the shell kept, until the shell draws |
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
4. The target pulls in `graphical-session.target`, `mfruitos-splash.service`
   and `mfruit-shell.service`. The splash first: swaybg shows the picture of
   the wallpaper that the shell kept last time
   (`~/.cache/mfruitos/wallpaper.png`), a fraction of a second after labwc
   is up, where the screen stayed black for the second the shell takes to
   start. The shell's background lands over it, and the shell then stops the
   splash. Before the first session there is no picture, and no splash. The
   shell draws as layer-shell surfaces, so it stays out of the window stack
   and the window switcher.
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

## The shell comes back

`mfruit-shell.service` has `Restart=on-failure` and counts a plain kill as a
failure too, so systemd starts a new shell half a second after one crashes or
is killed. On a Raspberry Pi 4B the new shell has drawn its background about a
second after the kill.
Apps keep running: labwc, not the shell, holds their windows, and apps do not
run inside the shell's service.

## Apps open maximised

A window rule maximises every window of type `normal` when it first maps.
They stay normal windows: the title bar's middle button or a double click on
it restores them, and they can be moved and resized. Windows
with a parent or a fixed size (dialogs) keep their size.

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
| Super+N | Notification Centre (`ToggleNotifications`) |
| Super+D | Moves every window out of the way to show the home screen, and back |
| Super+Escape | labwc's menu with Log Out, which works without the shell |

While the shell is not running (for the second it takes to come back),
Alt+Tab, Super+Tab, Super+S and Super+N do nothing.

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
  <windowRule identifier="*" type="normal">
    <action name="UnMaximize" />
  </windowRule>
</windowRules>
```

Raspberry Pi OS with Desktop ships its own files in `/etc/xdg/labwc/`, so
this package installs on Raspberry Pi OS Lite, which mFruit OS is made from,
and not alongside that desktop.
