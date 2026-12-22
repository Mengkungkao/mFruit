# mfruitos-greeter

The mFruit OS login screen, for greetd. Its code is in
[desktop/greeter](../../desktop/greeter/README.md); `greeter/` here is a link
to it.

| Installs | What |
|---|---|
| `/usr/lib/aarch64-linux-gnu/qt6/qml/MFruit/Greeter/` | The QML module `MFruit.Greeter`: the greetd client, the people who can log in, Restart and Shut Down, and the login screen |
| `/usr/share/mfruitos-greeter/Main.qml`, `/usr/bin/mfruitos-greeter` | The login screen's window, and its launcher |
| `/usr/libexec/mfruitos-greeter/greeter-session` | What greetd runs: the greeter inside cage, with the keyboard layout of `/etc/default/keyboard` |
| `/etc/greetd/mfruitos.toml`, `/usr/lib/systemd/system/greetd.service.d/mfruitos-greeter.conf` | greetd's configuration for it, and the drop-in that makes greetd read that file instead of `/etc/greetd/config.toml` |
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
  when nobody is listed, greetd unreachable; greetd's configuration; the
  keyboard layout. It needs the module built (`$MFRUITOS_GREETER_IMPORT`) or
  installed.
- `tests/test_session.py`: `boot-to-desktop`, with a stand-in `systemctl`.
- `tests/session/run.sh` (CI): the packages installed on Raspberry Pi OS
  Lite, the login screen in cage, and `tests/test_greeter.py` against the
  installed module.
