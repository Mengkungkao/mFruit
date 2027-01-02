# Startup Apps page (Settings) and the shell that opens them

Approved by the owner on 2027-01-02.

## What it is for

Having the apps one always uses open by themselves after logging in, and
seeing and stopping those that do so without being asked. Until now nothing
in mFruit OS opened apps at login.

## The page

Settings, General, Startup Apps:

- **Open at Login**: a row for each app, with its icon, its name and a
  switch. Off, it stays in the list. "Added by the app" is under one that put
  itself there. A tap on the name offers to take it out of the list.
- **Add App…**: the installed apps, with a search field.

An app that is not installed any more is not listed. Each person has a list
of their own, and no password is asked for.

## Where the list is

The standard place: `~/.config/autostart/*.desktop` (the freedesktop.org
Desktop Application Autostart Specification), where apps add themselves too.

| In the file | Means |
|---|---|
| `Hidden=true`, or `X-GNOME-Autostart-enabled=false` | It is off |
| `X-mFruit-Added=true` | The person added it here. It opens as the app is installed now, whatever the copy says |
| `X-mFruit-Choice=on` or `off` | What the person last chose here. Without it, or when it is off and the file says on, the app did it by itself |

## Opening them

The shell does (`StartupApps`), through the launcher the home screen uses, so
each gets its own scope in systemd, and an app is known as running.

- Not before the desktop is drawn, then one each second and a half.
- Once a login. The shell may crash and come back: a mark in its service's
  runtime folder says they were opened. systemd keeps that folder over a
  restart and removes it when the session ends.
- A notification tells once of an app that added itself, or turned itself on
  again; a tap on it opens the page.

## Why not systemd's own way

`xdg-desktop-autostart.target` would also start what is in
`/etc/xdg/autostart`: a second password prompt (lxpolkit), keyrings, and the
on-screen keyboard that the session starts itself. It would open everything
at once, too, before the desktop is there.

## Left out

Opening an app without its window, an order or a delay for each app, and
opening the windows again that were open at log out.
