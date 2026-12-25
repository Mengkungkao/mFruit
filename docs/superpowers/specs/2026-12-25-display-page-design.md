# Settings: the Display page

Prompt 06, task 4, fourth page. The owner approved the approach, the
countdown and `kanshi` on 2026-12-25.

## Why

Someone at a mFruit OS desktop can change the resolution, refresh rate, scale
and rotation of each screen from Settings, and the choice is there again at
the next login. Until now labwc chose each screen's preferred mode at every
login and nothing was kept. The phase check of Prompt 06 changes the display
scale this way.

## What the person sees

```
DELL U2415
  Resolution       1920 × 1080   ›
  Refresh Rate     60 Hz         ›
  Scale            100%          ›
  Rotation         Standard      ›
```

- **One group for each screen**, by its own name, or its plug ("HDMI 1") when
  it has none. Two of the same name have the plug beside it.
- **A row opens a sheet** with the choices and a checkmark on the one in use.
  A row with only one choice opens nothing.
- **Resolution:** what the screen reports, the largest first, its own one
  marked Recommended. Those under 640 × 480 are left out unless in use.
- **Scale:** 100% to 300%, only where the desktop keeps at least 800 × 480 to
  draw on. A resolution too small for the scale in use lowers the scale.
- **Rotation:** Standard, 90°, 180°, 270°.
- **The list of pages** shows the resolution beside Display, or how many
  screens there are.

### A setting that leaves the screen unreadable

After a change of resolution, refresh rate or rotation the page asks "Keep
This Resolution?" and counts down from 20 seconds. Go Back, Escape, closing
Settings, or doing nothing brings the old setting back. Only Keep saves it, so
a restart undoes it as well. Enter means Keep only after the first second: the
Enter that chose the setting must not answer the question too.

Scale is applied and saved at once: every scale offered stays readable.

## How

- Settings speaks `wlr-output-management-unstable-v1` to labwc, over a Wayland
  connection of its own, so that the tests can put a stand-in in labwc's place
  with no window on a real desktop. It follows events; nothing is polled.
- What is kept goes to `~/.config/mfruitos/displays.conf`, in `kanshi`'s
  format: one profile for each set of screens that was ever set up together.
  Settings replaces the profile of the set there is now and leaves the others.
- `mfruitos-displays.service` (mfruitos-session) runs `kanshi` on that file,
  at login and when a screen is plugged in. It does not start without the
  file. Settings asks systemd to reload or start it after saving.
- A screen is named in the file by make, model and serial number, so it keeps
  its settings on the other plug; by its plug when it does not say what it is
  or when two say the same.
- The person's own `~/.config/kanshi/config` is neither read nor written.

## Not in it

Mirroring, arranging two screens, turning one off, custom modes, variable
refresh rate. The login screen: it stays at the screen's own mode, and
upright, so it is sideways on a rotated screen.

## Approaches

1. **Settings applies, `kanshi` restores** (chosen): `kanshi` is small, in
   Debian, and what Raspberry Pi OS uses.
2. The shell restores the settings: no new package, but it means writing
   `kanshi` again.
3. Running `wlr-randr`: Settings starts no programs.
