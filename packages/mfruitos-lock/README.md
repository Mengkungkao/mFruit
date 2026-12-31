# mfruitos-lock

The lock screen. Its code is in [desktop/lock](../../desktop/lock/README.md);
`lock/` here is a link to it, `common/` a link to what it shares with the login
screen and the apps, and `MFruit/` a link to the MFruit module, which the
build's `qmllint` and QML tests need (the package does not install it:
`mfruitos-theme` does).

| Installs | What |
|---|---|
| `/usr/bin/mfruit-lock` | The lock screen, a C++ program with its QML views (the module `MFruit.Lock`) built in |
| `/usr/lib/systemd/user/mfruitos-lock.service` | What starts it, and starts it again until the password was right |
| `/etc/pam.d/mfruitos-lock` | How PAM checks the password: `common-auth`, and nothing else |
| `/usr/share/man/man1/mfruit-lock.1.gz` | Its manual page |

It runs as the person who is logged in, and has no polkit action. PAM reads
the password's hash through its own `unix_chkpwd`.

It uses QtWaylandClient's private interface, so it depends on the very version
of Qt it was built with: when Debian updates Qt, it has to be built again.

## Tests

- The build's tests (`ctest`): checking a password, who has one, PAM with
  files of the test's own, `qmllint` with no warning allowed, and the lock
  screen driven with the keyboard and the mouse, off screen.
- `tests/test_lock.py`: the files around it.
- `tests/session/run.sh` (CI): installed on Raspberry Pi OS Lite, in labwc:
  locked with Super+L and by the screen turning off, a wrong and a right
  password, and the lock screen killed while it is locked
  (`tests/test_session_dpkg.py`).
