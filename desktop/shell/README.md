# mfruit-shell

The parts of the mFruit OS desktop that are not apps, in QML with the
[MFruit module](../themes/MFruit/README.md). Each screen gets:

- **the background**: the wallpaper, under every app;
- **the status bar** along the top: the time; Wi-Fi with its signal, or a
  wired network; Bluetooth; the volume; the battery, if there is one; and an
  orange bolt when the power supply cannot keep up (low voltage);
- **the dock** along the bottom: the pinned apps, then the other apps that
  have windows open, with a dot under each app that runs. A tap starts the
  app, or brings its window forward (the next one, if it has several).

The home screen, search, app switcher, Control Centre and notifications come
in later tasks.

| File | What |
|---|---|
| `Main.qml` | For every screen (`Application.screens`), the background, the status bar and the dock, made and removed as screens come and go; the clock, which wakes once a minute |
| `ShellWindow.qml` | A window that is a layer-shell surface: the `org.kde.layershell` attached properties (LayerShellQt) in one place |
| `Background.qml`, `Wallpaper.qml` | The background window, and the wallpaper it draws: for now a gradient from the theme's background into its accent |
| `StatusBar.qml` | The status bar |
| `Dock.qml` | The dock |
| `src/` | The `MFruit.Shell` QML module, in C++ (below) |
| `protocols/` | `wlr-foreign-toplevel-management-unstable-v1.xml`, from [wlr-protocols](https://gitlab.freedesktop.org/wlroots/wlr-protocols), under its own licence (HPND-sell-variant) |
| `tests/tst_apps.cpp` | The C++ test: desktop files, `Exec` lines, how windows find their app |
| `shell.conf` | The dock's pinned apps, installed as `/etc/xdg/mfruitos/shell.conf` |
| `mfruit-shell` | The launcher: Qt's `qml` tool on Wayland |
| `systemd/mfruit-shell.service` | The systemd user service; `mfruitos-session.target` wants it |
| `CMakeLists.txt` | Builds the module and the test, installs everything, and lints the QML |

## Layer-shell surfaces

All three are layer-shell surfaces, never app windows: a shell drawn as
normal windows would end up under apps and in Alt+Tab. None takes the
keyboard.

| Surface (scope) | Layer | Anchored to | Exclusive zone |
|---|---|---|---|
| `mfruit-shell-background` | background | every edge | none (-1): it goes under the others |
| `mfruit-shell-status-bar` | top | top, left, right | its height |
| `mfruit-shell-dock` | top | bottom (centred) | its height, and the gap under it |

The top layer is over app windows, and the exclusive zones keep maximised
apps clear of the bar and the dock. The dock's window is only as wide as the
dock, so it takes no taps meant for the apps beside it. A fullscreen app
covers both, as it should.

The bar and the dock show the wallpaper, blurred, under their material:
`BlurredBackdrop` blurs it once and keeps the picture; nothing blurs live.
Qt Quick's software renderer cannot blur, and draws the material's plain
colour instead.

## MFruit.Shell

| Type | What it gives QML | Where from |
|---|---|---|
| `Apps` | The installed apps, from the desktop files in the XDG data directories (`OnlyShowIn`, `NotShowIn`, `TryExec` and `Hidden` honoured, names in the person's language), and `launch(id)` | The files, watched for changes |
| `Windows` | The open app windows: app ID, title, focused, minimised, maximised; `activate`, `minimize`, `close` | labwc, through `wlr-foreign-toplevel-management` (version 3) |
| `DockApps` | The dock's list: pinned apps first, then the others with windows | `Apps`, `Windows`, and `Dock/pinned` in `mfruitos/shell.conf` |
| `Network` | `kind` (`wifi`, `ethernet`, `other`, `none`), `strength`, `name` | NetworkManager's primary connection, on the system bus |
| `Bluetooth` | `powered`, `connected` (how many devices) | BlueZ, on the system bus |
| `Volume` | `volume` (0 to 1), `muted` | The sound server's default output, through libpulse (PipeWire's `pipewire-pulse`, or PulseAudio) |
| `Power` | `hasBattery`, `percentage`, `charging`, `batteryLow`, `batteryCritical`, `underVoltage` | UPower's display device; the kernel's low-voltage alarms (`/sys/class/hwmon/*/in*_lcrit_alarm`, which Raspberry Pi's firmware driver gives) |
| `Icons` | `url(name)`: an icon from the icon theme (`mFruit`, then `hicolor`), or none | The icon theme |

Nothing is polled. Each value follows the D-Bus `PropertiesChanged` signals
of its service, the sound server's events, or the kernel's notification on
the alarm file; a service that starts or stops later is noticed too. The
status bar leaves out what is not there, such as Bluetooth that is off or a
battery on a Pi that has none.

The dock starts an app as Raspberry Pi OS's desktop would, from its desktop
file's `Exec`, in a systemd scope of its own in `app.slice`
(`systemd-run --user --scope`), so that it lives on when the shell is
restarted. Without a systemd user manager it starts the app directly. A
window is matched to its app by its app ID: the desktop file's name, its
`StartupWMClass`, the last part of a reverse-DNS name, or the program's
name.

To pin other apps, list their desktop files in `~/.config/mfruitos/shell.conf`:

```ini
[Dock]
pinned=chromium.desktop, org.thonny.Thonny.desktop, pcmanfm.desktop
```

The debug messages of `mfruit.shell.*` (`QT_LOGGING_RULES="mfruit.shell.*.debug=true"`)
say what the shell reads: the status values, the windows and the dock's list.

## Building and running

The package builds it with CMake:

```sh
cmake -S desktop/shell -B build/shell -DMFRUITOS_QML_IMPORT_PATH=$PWD/desktop/themes
cmake --build build/shell && ctest --test-dir build/shell
```

It needs Qt 6.8 (Base, Declarative, DBus, and Wayland with its scanner) and
libpulse. `ctest` runs `tst_apps`, and `qmllint` on every QML file, failing
on any warning. The layer-shell module ships no type information, so
`ShellWindow.qml` alone is linted without the checks that need it.

From the build, in a labwc session:

```sh
MFRUIT_SHELL_DIR=desktop/shell MFRUIT_QML_IMPORT=build/shell/qml \
    QML_IMPORT_PATH=$PWD/desktop/themes desktop/shell/mfruit-shell
```
