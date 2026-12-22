# mfruit-shell

The parts of the mFruit OS desktop that are not apps, in QML with the
[MFruit module](../themes/MFruit/README.md). Each screen gets:

- **the background**: the wallpaper, under every app, and on the first
  screen the **home screen** (below);
- **the status bar** along the top: the time; Wi-Fi with its signal, or a
  wired network; Bluetooth; the volume; the battery, if there is one; and an
  orange bolt when the power supply cannot keep up (low voltage);
- **the dock** along the bottom: the pinned apps, then the other apps that
  have windows open, with a dot under each app that runs. A tap starts the
  app, or brings its window forward (the next one, if it has several).

and the first screen gets **search**, over everything, when the Super key is
pressed and released on its own. The app switcher, Control Centre and
notifications come in later tasks.

| File | What |
|---|---|
| `Main.qml` | For every screen (`Application.screens`), the background, the status bar and the dock, made and removed as screens come and go; the clock, which wakes once a minute |
| `ShellWindow.qml` | A window that is a layer-shell surface: the `org.kde.layershell` attached properties (LayerShellQt) in one place |
| `Background.qml`, `Wallpaper.qml` | The background window, and the wallpaper it draws: for now a gradient from the theme's background into its accent |
| `StatusBar.qml` | The status bar |
| `Dock.qml` | The dock |
| `HomeScreen.qml`, `HomeCell.qml`, `FolderIcon.qml`, `FolderView.qml` | The home screen: its pages, an app or folder on a page, a folder's icon, and an open folder |
| `Search.qml`, `SearchPanel.qml` | The search window, and the field and results it shows |
| `src/` | The `MFruit.Shell` QML module, in C++ (below) |
| `protocols/` | `wlr-foreign-toplevel-management-unstable-v1.xml`, from [wlr-protocols](https://gitlab.freedesktop.org/wlroots/wlr-protocols), under its own licence (HPND-sell-variant) |
| `tests/tst_apps.cpp` | The C++ test: desktop files, `Exec` lines, how windows find their app |
| `tests/tst_home.cpp` | The C++ test of the home screen's layout (pages, folders, the saved file) and of search's matching |
| `tests/tst_qml.cpp`, `tests/qml/` | Qt Quick Test: the home screen and search driven with taps, drags, the wheel and keys |
| `shell.conf` | The dock's pinned apps, installed as `/etc/xdg/mfruitos/shell.conf` |
| `home.json` | The home screen's starting folders, installed as `/etc/xdg/mfruitos/home.json` |
| `mfruit-shell` | The launcher: Qt's `qml` tool on Wayland |
| `systemd/mfruit-shell.service` | The systemd user service; `mfruitos-session.target` wants it |
| `CMakeLists.txt` | Builds the module and the test, installs everything, and lints the QML |

## Layer-shell surfaces

All of them are layer-shell surfaces, never app windows: a shell drawn as
normal windows would end up under apps and in Alt+Tab.

| Surface (scope) | Layer | Anchored to | Exclusive zone |
|---|---|---|---|
| `mfruit-shell-background` | background | every edge | none (-1): it goes under the others |
| `mfruit-shell-status-bar` | top | top, left, right | its height |
| `mfruit-shell-dock` | top | bottom (centred) | its height, and the gap under it |
| `mfruit-shell-search` | overlay | every edge | none (-1); only while search is open |

The top layer is over app windows, and the exclusive zones keep maximised
apps clear of the bar and the dock. Only search takes the keyboard, and only
while it is open (exclusive keyboard, so typing goes to it); the background
takes it on demand while a folder is open, to rename it. The dock's window is only as wide as the
dock, so it takes no taps meant for the apps beside it. A fullscreen app
covers both, as it should.

The bar and the dock show the wallpaper, blurred, under their material:
`BlurredBackdrop` blurs it once and keeps the picture; nothing blurs live.
Qt Quick's software renderer cannot blur, and draws the material's plain
colour instead.

## The home screen

The home screen is on the first screen's background, so it shows where no
window covers it: with every window minimised, or after Super+D. It shows
the installed apps as icons on pages, as many to a page as the screen holds
(3 to 8 across, 2 to 7 down):

- **swipe** or turn the **wheel** to change pages; the dots under the pages
  go there too;
- **tap** an app to start it, or a folder to open it;
- **press and hold** an app, a folder or an empty spot to arrange: the
  icons jiggle, and an icon dragged follows the finger. Held over another
  app it makes a folder of the two, named after what they have in common
  (`Graphics`, `Programming` ...); held over a folder it goes in; held at a
  page's edge it moves to the next page, or to a new one past the last.
  **Done**, or a tap on an empty spot, ends arranging;
- in an open folder, drag an app to reorder it, or out of the folder to put
  it back on the page; while arranging, the folder's name can be changed;
- the **Search** pill under the pages opens search.

The apps in the dock are left off the pages (search still finds them).
The first layout is the apps by name, then the folders that
`/etc/xdg/mfruitos/home.json` describes by category (Settings, and
Utilities for System and Utility apps); a later file in `XDG_CONFIG_DIRS`
can give `pages` of its own. Once the person moves anything, the layout is
saved to `~/.config/mfruitos/home.json` and kept: new apps go at the end,
and apps that are removed leave the pages but keep their place in the file,
in case they come back. Deleting that file goes back to the first layout.

## Search

Pressing and releasing the Super key on its own (labwc's keybind in
`mfruitos-session`) calls `ToggleSearch` on the shell's D-Bus service:

```sh
busctl --user call org.mfruitos.Shell /org/mfruitos/Shell org.mfruitos.Shell ToggleSearch
```

Search opens over everything on the first screen with the field ready.
Typing narrows the results as you type; the arrow keys choose, Return starts
the chosen app, and Escape, a tap outside or the Super key again closes it.
Each word typed must match: the app's name first (its start, then the start
of a word in it, then anywhere), then its generic name, keywords, program,
categories and comment, ignoring case and accents. So `py` finds Thonny by
its keywords, and `office` the LibreOffice apps.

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
| `HomeLayout` | The home screen's apps and folders with their page and place; `move`, `makeFolder`, `addToFolder`, `takeOutOfFolder`, `renameFolder`, `commit` (save) | `Apps`, the pinned apps, and `mfruitos/home.json` |
| `AppSearch` | The apps that match `query`, best first | `Apps` |
| `ShellService` | `toggleSearchRequested()`, when something calls `ToggleSearch` | `org.mfruitos.Shell` at `/org/mfruitos/Shell` on the session bus |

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
say what the shell reads: the status values, the windows and the dock's list,
the home screen's layout after each change, and how long search took to
open, to find the apps and to start one.

## Building and running

The package builds it with CMake:

```sh
cmake -S desktop/shell -B build/shell -DMFRUITOS_QML_IMPORT_PATH=$PWD/desktop/themes
cmake --build build/shell && ctest --test-dir build/shell
```

It needs Qt 6.8 (Base, Declarative with Quick Test, DBus, and Wayland with
its scanner) and libpulse. `ctest` runs `tst_apps`, `tst_home`, the Qt Quick
tests (offscreen, with the software renderer) and `qmllint` on every QML
file, failing on any warning. The layer-shell module ships no type information, so
`ShellWindow.qml` alone is linted without the checks that need it.

From the build, in a labwc session:

```sh
MFRUIT_SHELL_DIR=desktop/shell MFRUIT_QML_IMPORT=build/shell/qml \
    QML_IMPORT_PATH=$PWD/desktop/themes desktop/shell/mfruit-shell
```
