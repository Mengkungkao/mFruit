# mfruitos-browser

Browser, mFruit OS's own web browser. Its code is in
[applications/mfruit-browser](../../applications/mfruit-browser/README.md);
`mfruit-browser/` here is a link to it.

| Installs | What |
|---|---|
| `/usr/bin/mfruit-browser` | The app, a C program on GTK 4, libadwaita and WebKitGTK, with its style built in |
| `/usr/share/applications/org.mfruitos.Browser.desktop` | Its desktop file: the home screen and search show it as Browser |
| `/usr/share/icons/hicolor/scalable/apps/org.mfruitos.Browser.svg` | Its icon, drawn for mFruit OS |
| `/usr/share/man/man1/mfruit-browser.1.gz` | Its manual page |

It depends on WebKitGTK and, for the films and the sound of websites, on
`gstreamer1.0-plugins-good` and `gstreamer1.0-libav` (H.264, which most
websites use). It runs nothing as root and has no service. Chromium stays the
desktop's browser for now: `mfruitos-desktop` does not bring this one yet.

The build is CMake's (`debian/rules`), so the package is `Architecture: any`,
and it runs the tests, the window's in a `weston` of its own without a display
(so the build needs `weston` and `dbus-daemon`, unless `nocheck`).

## Tests

- The build's tests (`ctest`): addresses, bookmarks and history, and the
  window in its three forms with pages that the test serves itself.
- `tests/test_mfruit_browser.py`: what holds the pieces together.
- `tests/session/run.sh` (CI): installed on Raspberry Pi OS Lite and opened in
  the mFruit OS session in labwc (`tests/test_session_dpkg.py`).
- `tests/device/browser-speed.sh`: the speed of the engine on a Pi
  ([numbers](../../docs/testing/browser-speed.md)).
