# mfruitos-desktop-theme

The mFruit OS look for apps that are not written with the MFruit module:
labwc's title bars and menus, GTK 3 (and Qt, through Qt's GTK platform
theme), icons and fonts, in light and dark and nine accent colours, and five
wallpapers. Its code is in
[desktop/themes/system](../../desktop/themes/system/README.md): `system/`
here is a link to it, and `MFruit/` a link to the MFruit module, whose
colour tokens the build turns into the themes.

| Installs | What |
|---|---|
| `/usr/share/themes/mFruit/`, `/usr/share/themes/mFruit-Dark/`, and the same for each accent (`mFruit-Blue`, `mFruit-Blue-Dark` …) and with more contrast (`mFruit-Contrast`, `mFruit-Blue-Contrast-Dark` …) | labwc's `themerc` and the GTK 3 theme |
| `/usr/share/backgrounds/mfruitos/` | The wallpapers Citrus, Dusk, Hills, Orchard and Stone, light and dark |
| `/usr/share/icons/mFruit/` | The icon theme, over Adwaita |
| `/usr/share/glib-2.0/schemas/10_mfruitos-desktop-theme.gschema.override` | The GTK theme, icons, pointer, font and accent by default |
| `/usr/share/fontconfig/conf.avail/56-mfruitos-inter.conf`, linked from `/etc/fonts/conf.d/` | Inter first for `sans-serif` |

The build runs `generate.py` with Python's standard library only. The package
is `Architecture: all`.

## Tests

- `tests/test_desktop_theme.py`: the generated files match the tokens; with
  GTK 3 and a Wayland compositor, GTK widgets drawn with the theme have the
  mFruit accent, and Qt's GTK platform theme gives Qt apps the accent as
  their highlight colour.
- `tests/session/run.sh` (CI): the same on Raspberry Pi OS Lite with the
  installed package and the GSettings defaults, and `fc-match sans-serif`.
