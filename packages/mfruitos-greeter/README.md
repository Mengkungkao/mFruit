# mfruitos-greeter

The mFruit OS login screen, for greetd. Its code is in
[desktop/greeter](../../desktop/greeter/README.md) and `desktop/common`;
`greeter/` and `common/` here are links to them.

| Installs | What |
|---|---|
| `/usr/lib/aarch64-linux-gnu/qt6/qml/MFruit/Greeter/` | The QML module `MFruit.Greeter`: the greetd client, the people who can log in, Restart and Shut Down, and the login screen |
| `/usr/share/mfruitos-greeter/Main.qml`, `/usr/bin/mfruitos-greeter` | The login screen's window, and its launcher |
| `/usr/libexec/mfruitos-greeter/greeter-session` | What greetd runs: the greeter inside cage, with the keyboard layout of `/etc/default/keyboard` |
| `/etc/greetd/mfruitos.toml`, `/usr/lib/systemd/system/greetd.service.d/mfruitos-greeter.conf` | greetd's configuration for it (on VT 1, where the boot splash is), and the drop-in that makes greetd read that file instead of `/etc/greetd/config.toml` and stop the text login on tty1 (`Conflicts=getty@tty1.service`) |
| `/etc/pam.d/mfruitos-login`, `/etc/pam.d/mfruitos-greeter` | PAM for logging in and for the login screen, which `mfruitos.toml` names in place of greetd's own: made from LightDM's, without `pam_motd`, so the login message and its one-time welcome wait for a console or SSH login |
| `/usr/libexec/mfruitos-greeter/start-greetd` | What the drop-in runs: greetd, logging in automatically whom raspi-config's drop-in for tty1 names |
| `/usr/libexec/mfruitos-greeter/plymouth-quit`, `/usr/lib/systemd/system/plymouth-quit.service.d/mfruitos-greeter.conf` | What `plymouth-quit.service` runs instead of `plymouth quit`: with greetd starting, the splash quits with `--retain-splash`, and its last picture stays until the login screen draws |
| `/usr/lib/systemd/system/mfruitos-boot-to-desktop.service` | Makes the graphical target the default once, after Raspberry Pi's first-boot setup (enabled, not started on installation) |

It depends on greetd, cage, `mfruitos-session` (what it starts), and
`mfruitos-theme` and the Qt Quick modules it uses. The module is C++, so the
package is `Architecture: any`; the build uses CMake and Qt 6.8. `MFruit/`
here is a link to the MFruit module, which the greeter imports: the build
lints every QML file against it with `qmllint` and fails on any warning, but
does not install it (`mfruitos-theme` does).

Purging it removes `/var/lib/mfruitos-greeter/`, so a new installation makes
the graphical target the default again.

## Tests

- `tests/test_greeter.py`: the login screen against a stand-in greetd
  (`tests/fake_greetd.py`): the list of people, a wrong password and then the
  right one, the person who logged in last, PAM's messages, the name field
  when nobody is listed, greetd unreachable; the on-screen keyboard, with and
  without a keyboard connected and on a small screen; greetd's configuration and automatic login; the
  keyboard layout; VT 1 and the text login stopped; `plymouth-quit` with a
  stand-in `systemctl` and `plymouth`; the PAM files. It needs the module
  built (`$MFRUITOS_GREETER_IMPORT`) or installed. In the session test it
  also runs the installed PAM files with `tests/pam_probe.py`, as root.
- `tests/test_session.py`: `boot-to-desktop`, with a stand-in `systemctl`.
- `tests/session/run.sh` (CI): the packages installed on Raspberry Pi OS
  Lite, the login screen in cage, and `tests/test_greeter.py` against the
  installed module and PAM files: logins and the login screen go as with
  greetd's own files, without running the login message.
