# Two screens: Extend, Duplicate, or one of them

The owner asked for it on 2026-12-29: choose how two monitors work together,
as on a MacBook, always with the home screen on them, easy, smooth and fast.
They approved the design below, after the fix for a screen that comes back
(`2026-12-29-screen-comes-back-design.md`).

## What the person sees

- **Settings, Display**, with two screens connected: four pictures at the top,
  *Extend*, *Duplicate*, *"ARZOPA" Only*, *"TV" Only*, the one in use marked.
  Under them, while the desktop is extended, the **arrangement**: the screens
  drawn to size, dragged to where they stand, or moved with the arrow keys.
  Each screen's own settings follow, and which one is the **main** screen.
- **Control Centre** has a **Screens** tile while two are connected, with the
  same four pictures in a row: one tap, no list to open first. **Super+P**
  opens it there. The pictures of one alone have its number: 1 for HDMI 1.
- **The home screen** is on every screen that is on. Search, Notification
  Centre, banners and the password prompt open on the main one.
- **A new screen** extends the desktop. What was chosen for these two screens
  comes back whenever they are connected together.
- **After a switch** a question: keep it? With no answer it goes back in 20
  seconds, so nobody is left with a screen they cannot see.
- **The only screen in use is unplugged:** the other one turns on.
- **A virtual screen** (labwc makes one when no screen is on, if
  `LABWC_FALLBACK_OUTPUT` says so) does not count while a real one is
  connected, even one that is off: else it would keep the other one from
  turning on.

## Approaches for Duplicate

- **A. The compositor draws one place on both (chosen).** labwc puts each
  output where it is asked to, so two of the same size at 0,0 show the same
  part of the desktop. No copying, no program more; the pointer, videos and
  windows are on both at once. `tests/test_two_screens_dpkg.py` proves it.
- B. `wl-mirror`, a program that shows a copy in a window on the other
  screen: a frame behind, slower on a Pi, and one more program to look after.

## Decisions

- **The size in Duplicate** is one that both report: a screen's own preferred
  size if the other has it too, the larger of those, or else the largest they
  share. Both get the same scale, so nothing is cut off. With no size of 800
  by 480 or more in common, Duplicate cannot be chosen, and says why.
- **Where it is kept:** `~/.config/mfruitos/displays.conf`, which kanshi reads
  already. kanshi takes the first profile that has exactly the screens that
  are connected, so for a pair the file holds the choice in use and, after
  it, the last extended layout, for when Extend is chosen again. It also has
  a profile for each screen alone: that is what turns the other one on when
  the only one in use is unplugged, and it keeps each screen's own settings.
- **labwc moves a screen aside** that is already where it should be: it had
  chosen that place itself, so the next one it is asked to put somewhere
  pushes it to the right, and it still says that all went well. The first
  Duplicate after a login was an extended desktop because of it. So those
  that move are sent such that labwc takes them first, and where they landed
  is checked; if one is elsewhere, all are sent again. kanshi sends once: when
  a screen is plugged in, the shell puts right what is not where it was kept.
- **With no saved file** kanshi does not run. The shell then turns the others
  on itself when the only one in use has gone. One that was turned off and is
  still connected stays off.
- **The main screen** is named in `~/.config/mfruitos/main-screen`, by what
  the screen says of itself, else by its plug. Not connected, or none
  chosen: the first by plug, HDMI 1. It is not the one at 0,0: positions left
  of that are trouble for X11 apps, so all of them stay at 0 or more.
- **One piece of code.** `DisplaySettings` moves to `desktop/common`, as the
  sound did: Settings and the shell each have one, and each asks its own
  question.
- **The shell while duplicating** draws its surfaces once, on the main screen:
  on both, each screen would show two bars on top of each other. The other
  screen gets an empty surface that only reserves the status bar's room,
  as labwc may put a window on either.

## Not in this

- More than two arrangements for three screens: Extend, Duplicate and Only
  work with any number, but it is tested with two, the Pi 4B's ports.
- Its own wallpaper or its own dock settings for each screen.
- Colour profiles, and brightness of a monitor over its cable.

## How it is tested

- `tst_displaylogic`: what each choice does to the screens, the file, moving
  a screen beside another.
- `tst_display`: against the tests' own compositor and the real kanshi.
- The Settings page and Control Centre with the mouse and the keyboard (Qt
  Quick Test).
- `tests/test_two_screens_dpkg.py`: the installed desktop with two headless
  screens, each screen's picture.
- On a Pi with two monitors, with the owner: how long a switch takes, and
  how it runs.
