# Settings: Accessibility

The second part of what the owner approved on 2026-12-30 (see
[General](2026-12-30-settings-general-design.md)): text size, zoom, stronger
contrast, a bigger pointer, less motion and the on-screen keyboard, on one
page in the list, after General.

## What the person sees

- **Text Size**: a slider with five stops, from 100% to 150%, with a line of
  text that shows the size. Settings, mFruit Store and the apps that follow
  GNOME's text size change at once. The status bar and the dock do not; the
  page says so, and that Display has a scale for everything.
- **Zoom**: hold Super and press + or -, or turn the mouse wheel; Super+0
  turns it off and on again. The page says so, and has one choice: the whole
  screen, or the part around the pointer.
- **Increase Contrast**: darker text, or lighter in dark mode, clearer lines
  and edges, and nothing see-through. For the desktop, mFruit OS's apps,
  window title bars and GTK apps.
- **Reduce Motion**: nothing slides or bounces; things fade.
- **Pointer Size**: four sizes, drawn on the page.
- **On-Screen Keyboard**: open for every text field, also with a keyboard
  connected. Otherwise it opens by itself only when none is.

Every choice works at once, without logging out, and is kept.

## Where the choices are kept

In GNOME's settings (GSettings), which other apps read too, as for
Appearance:

| Choice | Key |
|---|---|
| Text Size | `org.gnome.desktop.interface text-scaling-factor` |
| Pointer Size | `org.gnome.desktop.interface cursor-size` |
| Reduce Motion | `org.gnome.desktop.interface enable-animations` |
| Increase Contrast | `org.gnome.desktop.a11y.interface high-contrast` |
| Zoom around the pointer | `org.gnome.desktop.a11y.magnifier lens-mode` |

The keyboard's is `screen-keyboard-always` in a schema of mFruit OS's own,
`org.mfruitos.desktop.a11y` (from `mfruitos-shell`): GNOME's key for it,
`screen-keyboard-enabled`, is what the shell switches as keyboards come and
go. `mfruitos-core` could keep it, but would then have to run in every session
for this one value.

`AccessChoices` (desktop/common) reads, writes and announces them.
Settings, the Store and the shell build it in.

## Who applies them

- **The theme** gets `textScale` and `highContrast` beside `reduceMotion`.
  Each app sets them; the shell sets all but the first.
- **The shell** does what the compositor needs, as it does for dark mode, in
  the person's own files, and has labwc read them again: the pointer's size in
  `~/.config/labwc/environment`, how zoom looks and the theme's name in
  `~/.config/labwc/rc.xml`. What else is in those files stays.
- **labwc** has the zoom itself. `mfruitos-session` gives it the shortcuts and
  the whole screen as the place.
- **`mfruitos-desktop-theme`** has each theme with more contrast too:
  `mFruit-Contrast`, `mFruit-Blue-Contrast-Dark` and so on, from the same
  tokens.

## Approaches

- **A. GNOME's keys, applied by the shell (chosen).** Apps that know them
  follow by themselves, `gsettings set` works, and nothing new has to run.
- B. A service of its own for accessibility: one more process that runs all
  the time, for settings that change twice a year.
- C. Settings writes labwc's files itself: then a change made elsewhere does
  nothing, and two programs write one file.

For zoom, drawing it in the shell was not considered further: it would have to
read the screen for each frame, and labwc does it on the graphics chip.

## Left out

- **A screen reader:** a project of its own. The tabs of our apps can be
  pressed by one now (they could not).
- **Sticky Keys:** labwc does not have it.
- **A switch for zoom on the page:** labwc turns it on by a shortcut only, and
  does not say whether it is on. The shortcuts are always there.
- **The login screen:** it has nobody's settings yet.

## Tests

- C++: the choices against the tests' own GSettings; the shell's edits of both
  labwc files (none there, ours, somebody else's lines and comments); the
  keyboard's rule with the choice on and off.
- QML: the page by keyboard and mouse; Settings and the Store at 150% with
  nothing cut off or on top of another.
- Python: every contrast colour against every background (7:1 for text, 3:1
  for lines), the generated themes, and labwc's file.
- Session test in CI: a choice made with `gsettings` reaches labwc and the
  shell; Super and + makes the picture larger.
- On the Pi, with the owner: how smooth zoom is, and each choice by eye.
