# Settings: the Appearance page

Prompt 06, task 4, fifth page. The owner approved the approach, the nine
accent colours, the six wallpapers and GNOME's settings as the place to keep
them on 2026-12-25, from a mock-up.

## Why

Someone at a mFruit OS desktop can choose light or dark, the accent colour
and the wallpaper from Settings. Until now Control Centre had Dark Mode, the
accent was always orange, and the wallpaper was always a gradient into it.

## What the person sees

- **Light and Dark:** two small pictures of the desktop, one light and one
  dark, with the wallpaper and the accent in use. It is the same setting as
  Control Centre's Dark Mode: each follows the other.
- **Accent Colour:** nine circles: blue, teal, green, yellow, orange (as
  before, and by default), red, pink, purple, slate.
- **Wallpaper:** *Accent*, the gradient there was, which follows the accent;
  five original drawings, Citrus, Dusk, Hills, Orchard and Stone, each with a
  light and a dark version; and the person's own picture, once there is one.
- **Choose a Picture…** opens the desktop's file chooser, so any folder or
  USB stick will do.

Everything applies at once: nothing here can leave the screen unreadable, so
nothing is asked.

## How

- **Kept in GSettings**, in GNOME's schemas, where Dark Mode already was:
  `org.gnome.desktop.interface` `color-scheme` and `accent-color`, and
  `org.gnome.desktop.background` `picture-uri` and `picture-uri-dark` (both
  empty: the gradient). Other apps that follow GNOME's settings follow them.
- **Settings writes the choice; the shell applies it.** The shell follows
  GSettings' change signals: it draws itself and the wallpaper, sets
  `gtk-theme` for GTK 3 and Qt apps, and names the theme for labwc's title
  bars and menus. So a change made with `gsettings set` reaches everything as
  well. `color-scheme` alone says light or dark; `gtk-theme` follows it.
- **The colours are design tokens** (`Theme.accent`, `lightAccents`,
  `darkAccents`): for each accent one for light and one for dark, dark or
  bright enough to be read as text on every background (4.5:1), and the text
  on it. So yellow is a dark gold in light mode.
- **Themes for GTK and labwc**, one for each accent, light and dark
  (`mFruit-Blue`, `mFruit-Blue-Dark`), made from the same tokens. Orange
  keeps the names `mFruit` and `mFruit-Dark`. A new name is what makes GTK
  apps that are open change at once.
- **The drawings** are SVG, sharp at any size, in
  `/usr/share/backgrounds/mfruitos/` as `NAME-light.svg` and `NAME-dark.svg`.
  Settings lists what is there.
- **The person's own picture** is copied into
  `~/.local/share/mfruitos/wallpapers/`, turned upright and made no larger
  than the screens need, so it stays when a USB stick goes, and a large photo
  does not slow a Raspberry Pi. The shell decodes it at the screen's size, and
  smaller for the blur under its panels.
- Over a picture, the names on the home screen are white with a soft shadow.
- A picture that cannot be read leaves the gradient.

## Not in it

Dark at sunset, several wallpapers that change by themselves, one for each
screen. The login screen and the orange folders stay as they are. Chromium
and Thonny keep accents of their own.

## Approaches

1. **GNOME's GSettings keys** (chosen): Dark Mode is there already, and other
   apps read them. It limits the accents to GNOME's nine names.
2. `mfruitos-core`'s settings store: any colour, but no other app reads it,
   the desktop does not install it yet, and Dark Mode would be in one place
   and the accent in another.
