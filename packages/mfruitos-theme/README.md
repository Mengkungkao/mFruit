# mfruitos-theme

The mFruit OS design tokens and components for Qt Quick, and the Gallery
that shows them.

| Installs | From |
|---|---|
| The QML module `MFruit`, in `/usr/lib/aarch64-linux-gnu/qt6/qml/MFruit/` | [desktop/themes/MFruit](../../desktop/themes/MFruit/README.md) |
| The Gallery, in `/usr/share/mfruitos-theme/gallery/`, and `mfruit-gallery` | [desktop/gallery](../../desktop/gallery/README.md) |

`MFruit/` and `gallery/` here are links to those folders; `build/package.sh`
copies the files they point to into the source package.

The module is QML only, but Qt looks for QML modules only in its
architecture-specific directory, so the package is `Architecture: any`.
Lintian notes that with an info tag, `package-contains-no-arch-dependent-files`.

It depends on Inter (`fonts-inter`) and on the Qt Quick modules it imports:
QtQuick, QtQuick.Effects (the blur, once), QtQuick.Shapes (the rounded
materials, the squircles and the glyphs), QtQuick.Templates (the controls'
behaviour, without a style) and QtQuick.Window; and, for the Gallery, Qt's `qml` tool and
Qt's Wayland platform. The build runs `qmllint` on every file and fails on any
warning, including an import it cannot find.

## Tests

- `tests/test_theme.py`: the token lists, then, with Qt's `qml` tool, the
  values (contrast in light and dark, the 4-pixel grid, the type scale, the
  materials) and Qt's SpringAnimation with each spring preset, with and
  without Reduce Motion. Then each component, driven by
  `tests/qml/components-probe.qml`: its shape, its keys and pointer, its
  signals and Reduce Motion; and that each one has a Gallery page.
- `tests/test_theme_dpkg.py`: installs the package with apt, runs the
  installed Gallery, and takes its pictures with OpenGL on a virtual screen:
  the palette, the blurred wallpaper under the materials, the squircles, and
  the sidebar.
  `make pkgtest` runs both, and saves the pictures in `build/out/pkgtest/gallery/`.
- `tests/device/gallery.sh <user>@<address> [<.deb>]`: on a Raspberry Pi, the
  frame rate while scrolling through every section in light and dark, and the
  pictures.
