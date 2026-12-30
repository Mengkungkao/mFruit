# Lock Screen: the screen turns off, and a password brings the desktop back

State: approved by the owner on 2026-12-30, with Rest. Rest and the lock are
built; docs/STATUS.md has what is tested.

## Why

Today nothing turns the monitor off, and whoever sits down at the Pi has the
desktop. The owner chose this as the third step for Settings, after General
with Storage and Accessibility, to be shown before it is built.

A Raspberry Pi 4 cannot sleep: `/sys/power/state` is empty, and Raspberry Pi's
kernel is built without suspend and hibernation. mFruit OS builds no kernel of
its own. So there is **Rest**, which is not called Sleep because the Pi stays
on: the monitor turns off and the desktop does as little as it can. Downloads
and music go on, and apps stay open. What it saves is mostly the monitor's
power; the processor already slows down by itself (`ondemand`, 600 MHz).

## What a person sees

- **After a while** without the mouse, the keyboard or touch, the screen fades
  and the monitor turns off. Moving the mouse or pressing a key brings it back.
- **The lock screen** looks like the login screen: the time and date, the
  person's name and picture, a password field, and the on-screen keyboard when
  no keyboard is connected. A wrong password shakes the field. It shows no
  notifications, no window titles and no Restart or Shut Down, which would
  lose work.
- **Lock now:** Super+L, and a Lock button in Control Centre.
- **Rest:** by itself after the time chosen, or at once with the Rest button in
  Control Centre. Any key, the mouse or touch ends it.
- **Videos** keep the screen on, when the app asks for it as Chromium does.

## Settings: the Lock Screen page

| Row | Choices | At first |
|---|---|---|
| Turn Off the Screen | after 1, 2, 5, 10, 30 minutes, 1 hour, Never | 10 minutes |
| Ask for the Password | at once, 1, 5 or 15 minutes after the screen turned off, Never | 5 minutes; Never while the person logs in automatically |
| Lock Now | the keys, Super and L | |

A person without a password is never locked out: Ask for the Password is off
and says why.

## How

- **`mfruitos-lock`**, a small app of our own, shows the lock screen through
  `ext-session-lock-v1`. labwc then shows nothing else on any screen and gives
  it all input. Should the app crash, the screens stay locked, and it is
  started again: the desktop never shows by accident.
- It takes the clock, the password field and the keyboard from the login
  screen. They move to a folder that both use.
- **The password** is checked by PAM with a file of its own, as the person;
  `unix_chkpwd` reads the hash. Nothing of ours runs as root. The password is
  never logged, and is wiped after the check.
- **Idling:** the shell listens to `ext-idle-notify-v1`, which tells it once
  when the time is over. There is no polling. `wlr-output-power-management`
  turns the screens off and on.
- **While it rests** the shell draws nothing: its clock and its figures wait,
  and are right again before the screen shows. Processing and Settings stop
  looking, as they do when minimised. Wi-Fi stays as it is, so that the router
  does not drop the Pi and SSH and RustDesk still reach it.
- The choices are kept in GNOME's own settings (`org.gnome.desktop.session`
  `idle-delay`, `org.gnome.desktop.screensaver` `lock-enabled` and
  `lock-delay`).

## Approaches

| Way | For | Against |
|---|---|---|
| **An app of our own** (proposed) | The same look as the login screen, with its on-screen keyboard | Needs Qt's private Wayland interface, so it is rebuilt when Debian changes its Qt version |
| `gtklock`, from Debian | Exists, and has a module for an on-screen keyboard | Another look and toolkit; only colours and sizes can be changed |
| `swaylock` with `swayidle`, from Raspberry Pi and Debian | Small and well tried | No on-screen keyboard, so a touch screen could not be unlocked |
| A window of the shell over everything | Least work | Not safe: when the shell crashes, the desktop is open |

## What can go wrong

- **Some monitors report themselves unplugged when they are turned off.** The
  shell would then move windows about, as it does for a pulled cable. This is
  tried first, on the owner's monitor, before anything else is built.
- **RustDesk from the phone:** the lock screen has to show there and take the
  password. A virtual screen, used with no monitor, is never turned off.
- **The two seconds before the lock shows** after waking must not show the
  desktop: the lock goes up before the screen turns on.

## Order

1. Try turning the owner's monitor off and on from the Pi.
2. Rest: turning off the screen, its button, and its row in Settings.
3. The lock app, Super+L and the button.
4. The password's row, and the lock after the screen turned off.

## Tests

The password check against a stand-in for PAM; the page and the lock screen in
QML; in CI's session test: idle for a short time, the screen off and back on,
locked by Super+L, a wrong and a right password, and the lock app killed while
it is locked, after which the desktop must not show.

## Afterwards, on its own: a faster start

Measured on the owner's Pi 4B on 2026-12-30 with `systemd-analyze`: 2.9 s for
the kernel and 18.3 s for the services, 21.2 s together. What of that a person
waits for is not measured yet.
