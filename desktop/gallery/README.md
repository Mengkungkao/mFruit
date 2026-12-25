# mFruit Gallery

Every design token and component of the
[MFruit module](../themes/MFruit/README.md) on one scrolling page. The
sidebar jumps to a section and switches between light and dark, Reduce Motion
on and off, and the frame rate on and off; it is made of the components too.

| Group | Sections (`--section` and picture names) |
|---|---|
| Tokens | `colours`, `type`, `spacing`, `radii`, `materials`, `motion` |
| Components | `app-icons` (with the squircle and every glyph), `toggles`, `sliders`, `segmented-controls`, `lists`, `sheets`, `alerts`, `search-fields`, `banners`, `control-centre` |

A section's name on the command line is its title in lower case with hyphens
for spaces; `--section "Control Centre"` works too. The component sections
can be used: the sheet and the alert open and close, a banner arrives and
leaves, the search field filters a list, and the moon in Control Centre
switches the Gallery to dark.

It is QML only, run by Qt's `qml` tool. `mfruitos-theme` installs it as
`mfruit-gallery`; from this repository, with Qt 6.8 installed:

```sh
/usr/lib/qt6/bin/qml -I desktop/themes desktop/gallery/Main.qml -- --fps
```

Options, after `--` when run with `qml` ([mfruit-gallery(1)](mfruit-gallery.1)):

| Option | Does |
|---|---|
| `--scheme light` or `dark` | Start in this scheme instead of the system's |
| `--accent NAME` | Start with this accent colour (blue, teal, green, yellow, orange, red, pink, purple or slate) instead of orange |
| `--reduce-motion` | Start with Reduce Motion on |
| `--section NAME` | Start at a section |
| `--fps` | Show the frame rate |
| `--bench SECONDS` | Scroll the whole page up and down without stopping, in light and then in dark, after two seconds that are not counted; print a `BENCH` line of JSON for each (frames, average rate, frame times at the 50th, 95th and 99th percentile, how many took over 25 ms, the platform and graphics API), then quit |
| `--shots DIR` | Save a picture of every section in light and dark as `DIR/<scheme>-<section>.png`, then quit |
| `--tokens` | Print every token value as a `TOKENS` line of JSON, then quit |

A run with `--bench`, `--shots` or `--tokens` always ends: with status 1 when
the module fails to load, 2 when it takes far longer than it should (for
`--shots`, five seconds for each picture).

To keep scrolling cheap, only the sections near the screen are drawn. The
sections that need a wallpaper (materials, banners, Control Centre) blur
their sample wallpaper once, as the shell does.

`tests/device/gallery.sh` runs `--bench` and `--shots` on a Raspberry Pi and
checks the frame rate.
