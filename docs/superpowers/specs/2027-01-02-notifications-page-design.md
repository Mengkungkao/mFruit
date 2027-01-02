# Notifications page (Settings)

Approved by the owner on 2027-01-02.

## What it is for

Deciding what may interrupt: when it is quiet, how long a banner stays, and
which app may show one. Until now there was only the Do Not Disturb button
in Control Centre.

## The page

- **Do Not Disturb**: the same switch as Control Centre's.
- **Turn On by Itself**, with *From* and *To* (22:00 and 07:00 at first; they
  may run past midnight).
- **Show Banners For**: 5 seconds, 10 seconds, or until closed. **Show One to
  Try It** sends one.
- **Apps**: each app that has sent a notification, with one choice: *Banners*
  (as always), *Quietly* (straight to Notification Centre), *Off* (nothing).

One column, with rows of the usual size, so it works at 480 pixels too.

## Where the choices are

GNOME's settings (GSettings), which other desktops' tools read too, through
`NotificationChoices` (`desktop/common`), shared by Settings and the shell:

| Choice | Key |
|---|---|
| Do Not Disturb | `org.gnome.desktop.notifications show-banners`, false is on |
| The apps known | `org.gnome.desktop.notifications application-children` |
| An app's choice | `org.gnome.desktop.notifications.application`, `enable` and `show-banners` |
| Quiet hours | `org.mfruitos.desktop.notifications quiet-hours`, `quiet-from`, `quiet-to` (minutes after midnight) |
| Banner time | `org.mfruitos.desktop.notifications banner-seconds` (5, 10, or 0 for until closed) |

What was set before (`shell.ini`) is taken over once. Without the schemas the
shell keeps Do Not Disturb in `shell.ini`, as before.

## Rules

- An app is the one its `desktop-entry` hint names, or the installed app with
  the name it gives, or else that name. At most 100 are kept.
- *Off*: the app is told the notification was closed; nothing is shown or kept.
  *Quietly* holds for an urgent one too: the person chose it for that app.
- The shell's own messages and the security warnings do not come over D-Bus
  and go by no app's choice, whatever name an app gives itself.
- An app that names a banner time keeps it, unless the person chose longer.
- Quiet hours turn Do Not Disturb on at *From* and off at *To*, once each. In
  between it is the person's: switched off at 23:00, it stays off, also after a
  restart. It is not switched off at *To* if it was on before *From*.
- A computer that was off, or whose clock was wrong until the network set it,
  catches up with the last of the two times gone by. When both are the same,
  nothing happens.
- No timer of its own: the clock of the status bar already wakes once a
  minute, and when the clock is set (`WallClock`).

## Left out

Sounds for notifications, and notifications on the lock screen.
