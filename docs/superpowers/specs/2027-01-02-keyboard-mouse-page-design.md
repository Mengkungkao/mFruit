# Keyboard & Mouse: a page of Settings

Approved by the owner on 2027-01-02.

## Why

How fast the pointer goes, which way the wheel scrolls and which keyboard is
plugged in are what people change first on a new computer. On mFruit OS they
need a terminal. The page puts them in one place, and each takes effect at
once.

## What is there

| Group | Settings |
|---|---|
| Mouse | Pointer Speed, Scroll Speed, Natural Scrolling, Main Button, Double-Click Speed, a place to try a double-click |
| Trackpad, only when one is connected | Tap to Click, Natural Scrolling |
| Keyboard | Layout, Key Repeat, Delay Until Repeat, Caps Lock Key, Swap Control and Command, a field to try it in |
| | Restore Defaults (not the layout) |

Left out: keyboard shortcuts, settings for each mouse, and switching between
languages while typing.

## Approaches

- **A. GNOME's settings, applied by the shell (chosen).** As on the
  Accessibility page: Settings writes `org.gnome.desktop.peripherals.*` and
  `org.gnome.desktop.input-sources`, and the shell writes the person's own
  labwc files and has labwc read them again. GTK apps and the on-screen
  keyboard follow the same settings by themselves.
- B. Settings writes labwc's files itself: nothing would follow a change made
  elsewhere, and two programs would write the same files.
- C. raspi-config for the layout: it knows no variants ("English (Dvorak)"),
  changes the console under a running desktop, and needs an administrator for
  the person's own desktop.

## How

- `InputChoices` and `KeyboardLayouts` in `desktop/common`; `InputSettings` in
  the shell. Scroll speed has no key of GNOME's, so it is mFruit OS's own:
  `org.mfruitos.desktop.input scroll-speed`.
- labwc takes the last `<device>` of a category whole, so the shell writes all
  of a category's values. Files are left alone until something is chosen.
- The session's rc.xml gets GNOME's own defaults for key repeat and
  double-click, so that the page shows what is so.
- labwc reads its environment file and sets the layout again on SIGHUP
  (since 0.7.1): nobody has to log out.
- The login screen and new sessions read `/etc/default/keyboard`. mfruitos-system
  has a new setting for it, `keyboardLayout`, behind polkit: layout and variant
  change there, the other lines stay. The page sets it with the desktop's. If
  that is refused, the desktop keeps the new layout and the page has a row that
  says which one the login screen uses, to try again.
- **A layout that cannot type Latin letters** (Russian, Greek, Arabic) would
  lock out a person whose password has them. There the desktop gets
  "English (US)" beside it, with Super and Space to switch, which the page
  says, and the login screen keeps the layout it has.
