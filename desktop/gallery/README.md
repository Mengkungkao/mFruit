# mFruit Gallery

Every design token of the [MFruit module](../themes/MFruit/README.md) on one
scrolling page: colours, type, spacing, radii, the three materials and the
spring presets, moving. The sidebar jumps to a section and switches between
light and dark, Reduce Motion on and off, and the frame rate on and off. As
components arrive, each gets a section here.

It is QML only, run by Qt's `qml` tool. `mfruitos-theme` installs it as
`mfruit-gallery`; from this repository, with Qt 6.8 installed:

```sh
/usr/lib/qt6/bin/qml -I desktop/themes desktop/gallery/Main.qml -- --fps
```

Options, after `--` when run with `qml` ([mfruit-gallery(1)](mfruit-gallery.1)):

| Option | Does |
|---|---|
| `--scheme light` or `dark` | Start in this scheme instead of the system's |
| `--reduce-motion` | Start with Reduce Motion on |
| `--section NAME` | Start at a section |
| `--fps` | Show the frame rate |
| `--bench SECONDS` | Scroll the whole page up and down without stopping, in light and then in dark, after two seconds that are not counted; print a `BENCH` line of JSON for each (frames, average rate, frame times at the 50th, 95th and 99th percentile, how many took over 25 ms, the platform and graphics API), then quit |
| `--shots DIR` | Save a picture of every section in light and dark as `DIR/<scheme>-<section>.png`, then quit |
| `--tokens` | Print every token value as a `TOKENS` line of JSON, then quit |

A run with `--bench`, `--shots` or `--tokens` always ends: with status 1 when
the module fails to load, 2 when it takes far longer than it should.

To keep scrolling cheap, only the sections near the screen are drawn. The
materials section blurs its sample wallpaper once, as the shell does.

`tests/device/gallery.sh` runs `--bench` and `--shots` on a Raspberry Pi and
checks the frame rate.
