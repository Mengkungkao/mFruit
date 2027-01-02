# mFruit OS lock screen

`mfruit-lock` locks the desktop until the person's password or passcode is
typed. It shows the time on the person's wallpaper first; a swipe up, a press
or a key blurs the wallpaper and brings what is typed into, which is the login
screen's ([greeter](../greeter/README.md)): the same clock, password field,
passcode and on-screen keyboard, from
[`desktop/common/qml/login`](../common/qml/login)
([design](../../docs/superpowers/specs/2027-01-02-lock-screen-design.md)).

| File | What |
|---|---|
| `src/main.cpp` | The program, and what its exit status means |
| `src/sessionlock.*` | The lock, through the compositor (`ext-session-lock-v1`), with one window for each screen |
| `src/passwordcheck.*`, `src/secret.h` | One password at a time, on a thread of its own, wiped after it |
| `src/pam.*` | The question to PAM |
| `src/passcode.*` | The passcode: whether there is one, and the question to `mfruitos-system` (`org.mfruitos.System1.Passcode`) |
| `qml/LockScreen.qml` | What a screen shows; `LockBackdrop.qml` is the wallpaper, sharp and blurred, `LockWindow.qml` its window, and `Look.qml` the colours and the person's choices |
| `pam/mfruitos-lock` | `/etc/pam.d/mfruitos-lock` |
| `systemd/mfruitos-lock.service` | The person's service that starts it, and again after anything but a right password |
| `protocols/` | `ext-session-lock-v1.xml`, from [wayland-protocols](https://gitlab.freedesktop.org/wayland/wayland-protocols), under its own licence (MIT) |

## What locks

- Super+L ([labwc's keys](../session/labwc/rc.xml)), which asks systemd and
  needs no shell.
- Lock in Control Centre, and the shell once the screen has been off for as
  long as Settings' Lock Screen page says (the shell's `Locker`).
- `systemctl --user start mfruitos-lock.service`.

A person without a password could not unlock, so nothing locks for them: a
notification says so.

## The passcode

Who chose one on Settings' Lock Screen page gets six dots in place of the
password field (`PasscodePane.qml`), with number buttons when there is a touch
screen or no keyboard. The sixth digit submits. The lock screen runs as the
person, so it does not read the passcode's file: it asks `mfruitos-system`.
After ten wrong ones in a row only the password works, until it was right
once ([design](../../docs/superpowers/specs/2027-01-01-passcode-design.md)).

From the fourth wrong passcode or password in a row on, the next one waits: the
pane says "Locked" and how long still (`WaitPane.qml` and `TryWait`, in
[desktop/common](../common)), and the other of the two works meanwhile
([design](../../docs/superpowers/specs/2027-01-02-wrong-tries-design.md)).

## What keeps it locked

The compositor holds the lock and shows nothing else, on screens that come
later too. Only `unlock_and_destroy`, which is sent once PAM has said yes, ends
it. If the program crashes or is killed, the screens stay black and locked and
systemd starts it again within a moment; its new lock replaces the old one.

Should it not start at all, another terminal (Ctrl+Alt+F2) or SSH still logs
in; `loginctl terminate-session` ends the desktop from there.

## Qt's private interface

Qt has no public way to make a lock surface, so `sessionlock.*` uses the one
Qt's own shells are made with. Two things to know when Qt changes:

- Qt commits a new window's surface once with no picture, right after it asked
  for its role. The protocol takes that for a fault, so `LockSurface` takes its
  role in the next turn of the event loop.
- A picture has to have just the size that was last acknowledged, so a new
  size waits until none is being drawn (`applyConfigureWhenPossible`).

## Build and test

```sh
cmake -S desktop/lock -B build/lock -DMFRUITOS_QML_IMPORT_PATH=$PWD/desktop/themes
cmake --build build/lock && ctest --test-dir build/lock
```

It needs a compositor to run in, and it does lock: try it in a session of its
own.
