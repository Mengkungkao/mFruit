# mfruitos-session

The mFruit OS desktop session: labwc with the mFruit OS configuration, and
the shell as a systemd user service. Its files are in
[desktop/session](../../desktop/session/README.md); `session/` here is a link
to it.

| Installs | What |
|---|---|
| `/usr/bin/mfruitos-session` | What greetd runs at login: the environment and keyboard layout, then `labwc --merge-config` |
| `/etc/xdg/labwc/rc.xml`, `menu.xml`, `environment`, `autostart`, `shutdown` | labwc's configuration for mFruit OS (conffiles) |
| `/usr/lib/systemd/user/mfruitos-session.target` | Binds `graphical-session.target` and wants `mfruit-shell.service` |
| `/usr/lib/systemd/user/mfruitos-displays.service` | Puts the screens back as Settings set them, with `kanshi` |
| `/usr/lib/systemd/user/mfruitos-user-folders.service` | Makes Desktop, Downloads, Pictures and the others in the home folder at the first login, with `xdg-user-dirs-update` |
| `/usr/lib/systemd/user/xdg-desktop-portal-rewrite-launchers.service.d/mfruitos.conf` | The desktop does not wait for the portal's launchers |
| `/usr/share/wayland-sessions/mfruitos.desktop` | The session, for display managers that list sessions |

It depends on labwc, Xwayland (for X11 apps), `dbus-user-session` (the
session bus that labwc hands its variables to), `kanshi` (which puts the
screens back as Settings set them), `xdg-user-dirs` (which makes the person's
folders), the shell (`mfruitos-shell`),
the themes (`mfruitos-desktop-theme`) and Qt's GTK platform themes, for Qt 5
and Qt 6 apps.

Raspberry Pi OS with Desktop has its own `/etc/xdg/labwc/` files, so this
package does not install alongside it.

## Tests

- `tests/test_session.py`: the configuration (the maximise rule, the theme,
  the menu, the units), and `mfruitos-session` with a stand-in labwc.
- `tests/session/run.sh` (CI): installed on Raspberry Pi OS Lite, a real
  labwc (with no screen) runs the session with the shell: the shell is a
  layer-shell surface, a new app's window opens maximised with the mFruit
  title bar, and a picture is saved.
