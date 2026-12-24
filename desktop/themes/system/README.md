# The mFruit OS look for other people's apps

The themes that make apps not written with the MFruit module match mFruit OS,
in light (`mFruit`) and dark (`mFruit-Dark`). `generate.py` makes them from
the colour tokens in [../MFruit/Theme.qml](../MFruit/README.md), so the title
bars, menus and widgets have the shell's colours.

| Part | Installed as | What |
|---|---|---|
| labwc theme | `/usr/share/themes/mFruit{,-Dark}/labwc/themerc` | Title bars, borders, buttons, shadows, menus, the window switcher and snapping overlay. Corners, fonts and button order are in the session's `rc.xml`. |
| GTK 3 theme | `/usr/share/themes/mFruit{,-Dark}/gtk-3.0/` | GTK's own Adwaita (light or dark), with the mFruit accent on selections, default buttons, switches, check boxes, sliders, progress bars, focused fields, links, menus and tabs (`gtk-3.0/mfruit.css`). The file manager, PCManFM, is laid out as the shell's panels are (`gtk-3.0/pcmanfm.css`): the names in those rules are PCManFM's, so other apps are left alone. `mFruit/gtk-3.0/gtk-dark.css` is the dark one, for apps that prefer dark. |
| Qt | (nothing of its own) | The session sets `QT_QPA_PLATFORMTHEME=gtk3`: Qt 6 apps take their palette (the accent as the highlight), fonts and file dialogs from the GTK theme. Qt 5 apps get the fonts and dialogs. |
| Icon theme | `/usr/share/icons/mFruit/` | Original folder icons (with a glyph for home, desktop, documents, downloads, music, pictures, videos, templates, public, network), the bin, kinds of file and drives, and app icons for the file manager (`system-file-manager`, which PCManFM names and Adwaita no longer draws), htop (`htop`, shown as Processing) and Zutty (`zutty`, shown as Command), as SVG; and the file manager's toolbar in one colour (`fm-new-symbolic`, `fm-icons-symbolic`, `fm-details-symbolic`). Everything else from Adwaita. |
| GSettings defaults | `/usr/share/glib-2.0/schemas/10_mfruitos-desktop-theme.gschema.override` (`mfruitos.gschema.override`) | GTK theme `mFruit`, icons `mFruit`, the Adwaita pointer at 24 pixels, Inter 11, title bar buttons on the right |
| fontconfig | `/usr/share/fontconfig/conf.avail/56-mfruitos-inter.conf`, linked from `/etc/fonts/conf.d/` | Inter first for `sans-serif`, so Tk apps such as Thonny and web pages use it |

GTK 4 and libadwaita apps keep their own look, but follow GNOME's
`color-scheme`. Dark Mode in the shell's Control Centre chooses dark for the
whole desktop: it sets `color-scheme` to `prefer-dark` and `gtk-theme` to
`mFruit-Dark` in GSettings, and writes `<theme><name>mFruit-Dark</name></theme>`
into `~/.config/labwc/rc.xml` for the title bars (and back to `mFruit` for
light).

```sh
python3 desktop/themes/system/generate.py OUT   # writes OUT/share/themes and OUT/share/icons
```
