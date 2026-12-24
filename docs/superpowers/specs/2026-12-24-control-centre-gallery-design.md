# Control Centre laid out as in the Gallery

Approved by the owner on 2026-12-24: "go ahead, leave out brightness on
screens without it".

## Intent

The owner wants the desktop's Control Centre to look like the one on the
Gallery's Control Centre page. That one is compact and iOS-like: two wide
tiles, two round buttons and tall sliders that fill from the bottom. The
current panel has four wide tiles, a flat volume bar, a Mute tile and a
power row, and it cuts "Do Not Disturb" to "Do Not Di…".

## Layout (mfruitos-shell 0.11)

```
┌──────────────┐ ┌──────┐ ┌──────┐ ┌──────┐
│ ◉ Wi-Fi      │ │ moon │ │      │ │      │
│   Home       │ └──────┘ │      │ │      │
└──────────────┘ ┌──────┐ │██████│ │      │
┌──────────────┐ │ bell │ │██████│ │██████│
│ ◉ Bluetooth  │ └──────┘ │█sun██│ │█spkr█│
└──────────────┘          └──────┘ └──────┘
┌──────────────────────────────────────────┐
│  Log Out…       Restart…      Shut Down… │
└──────────────────────────────────────────┘
```

- **Wi-Fi and Bluetooth:** wide tiles, stacked on the left, as now.
- **Dark Mode:** the moon button, as in the Gallery.
- **Do Not Disturb:** the bell button. When on, it shows a bell with a line
  through it (a new `bellSlash` glyph). The status bar shows that glyph for
  Do Not Disturb instead of the moon, so the moon only means Dark Mode.
- **Brightness:** a tall slider with the sun, only when the screen has a
  backlight (`/sys/class/backlight`). It is set through systemd-logind's
  `Session.SetBrightness`, so no root is needed, and follows the kernel's
  change notification on `actual_brightness`, so nothing is polled. Its
  lowest setting is 5% of the backlight's maximum, never off. With no
  backlight (HDMI monitors, the owner's Pi), the column is left out and
  Control Centre is one column narrower.
- **Volume:** a tall slider with the speaker. It shows empty while muted.
  A tap on its speaker, or Space, mutes and unmutes, and the speaker shows a
  line through it while muted. Dragging while muted unmutes. The Mute tile
  goes.
- **Power row:** Log Out, Restart and Shut Down, under the tiles, as wide as
  them.
- **Placement and keyboard:** Control Centre stays at the top right under the
  status bar, with the same material. The Tab order is Wi-Fi, Bluetooth,
  Dark Mode, Do Not Disturb, brightness, volume, then the power buttons.
  This keeps the session tests' key presses valid. Space switches, and the
  arrow keys move a slider.

## Theme (mfruitos-theme 0.7)

- **`bellSlash`:** a new glyph.
- **`ControlCentreTile`, slider kind:** it emits `glyphTapped` on a tap on its
  glyph or on Space. It exposes `dragging`, so a binding can follow its
  source except while it is being dragged.
- **Dependency:** the shell then needs `mfruitos-theme (>= 0.7)`.

## Approaches considered

On a screen with no brightness control:

- **A. Leave out the brightness slider.** This is the owner's choice: no
  control that does nothing.
- **B. Show it greyed out**, so it always matches the Gallery.

For the mute tap, a `TapHandler` laid over the slider in the shell was
rejected. It depends on how handlers in separate items share a press. A
signal on the theme's tile is plainer, and the theme needs a release anyway
for the new glyph.

## Non-goals

- Brightness for HDMI monitors through DDC/CI.
- The Gallery page itself.
- Any other change to the status bar.

## Left to the builder

- The glyph's drawing.
- The brightness device's order of preference: firmware, platform, then raw,
  as systemd-backlight does.
- The test stand-ins: `MFRUIT_SHELL_BACKLIGHT` points at a made-up class
  directory, as `MFRUIT_SHELL_HWMON` does for the power alarms.
