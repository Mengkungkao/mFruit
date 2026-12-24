# Control Centre as in the Gallery: Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Lay out the shell's Control Centre like the Gallery's page: wide Wi-Fi and Bluetooth tiles, moon and bell buttons, tall brightness (only with a backlight) and volume sliders, with the power row under them.

**Architecture:** The theme gains a `bellSlash` glyph and two slider features on `ControlCentreTile` (`glyphTapped`, `dragging`). The shell gains a `Brightness` singleton (sysfs backlight, set through logind) and a new layout in `ControlCentrePanel.qml`. `ControlCentre.qml` and `StatusBar.qml` are wired to them.

**Tech Stack:** Qt 6.8 (QML, Qt Quick Test, Qt Test, Qt DBus), CMake, Debian packaging, pytest.

**Spec:** `docs/superpowers/specs/2026-12-24-control-centre-gallery-design.md`

## Global Constraints

- **Qt:** only Qt 6.8 APIs (Trixie's Qt).
- **No polling:** nothing is polled. The backlight is followed through `poll()` on `actual_brightness` with `QSocketNotifier::Exception`, plus `QFileSystemWatcher` for plain files in tests, as `power.cpp` does.
- **No root:** nothing in the UI runs as root. Brightness is set with logind `org.freedesktop.login1.Session.SetBrightness("backlight", <name>, <raw>)` on `/org/freedesktop/login1/session/auto`.
- **Hardware guard:** no board, screen or `/dev` path is hardcoded. The backlight class directory is `/sys/class/backlight`, or `$MFRUIT_SHELL_BACKLIGHT` in tests.
- **Versions:** mfruitos-theme 0.7, mfruitos-shell 0.11. The shell's `Depends: mfruitos-theme (>= 0.7)`.
- **Changelog:** maintainer "Mengkungkao <mengkungkao@gmail.com>". No "Co-Authored-By" in commits.
- **Sizes:** unit 72, gap `Theme.space.sm` (8). Without a backlight the panel is 312 wide; with one, 392.

## Review Focus

1. **logind refuses SetBrightness** (session not active, no logind): the slider goes back to the backlight's real value and a warning is logged. → Task 2 `refusedGoesBack`.
2. **Unusable backlight** (`max_brightness` 0, missing or unreadable files): it counts as none, and the slider is absent. → Task 2 `noUsableBacklight`.
3. **Fast drags:** at most one SetBrightness call is in flight; the last value wins. → Task 2 `oneCallInFlight`.
4. **Dragging the volume while muted** unmutes and sets the volume; a tap on the speaker while muted unmutes. → Task 3 `test_volume_mute_and_drag`.
5. **A backlight appearing or going** (a DSI screen plugged in): Control Centre rescans when it opens. → Task 2 `rescan`.

---

### Task 1: Theme 0.7, the `bellSlash` glyph and the slider tile's tap and drag state

**Files:**
- Modify: `desktop/themes/MFruit/Glyph.qml` (add `bellSlash`)
- Modify: `desktop/themes/MFruit/ControlCentreTile.qml`
- Modify: `tests/test_theme.py` (`test_glyphs` lists `bellSlash`)
- Modify: `packages/mfruitos-theme/debian/changelog` (0.7)

**Interfaces:**
- Produces:
  - `ControlCentreTile.glyphTapped()`: a signal; slider kind only. It fires on a tap within the glyph's 48 by 48 area at the slider's foot, or on Space.
  - `ControlCentreTile.dragging: bool`: readonly; true while its DragHandler is active.
  - `Glyph { name: "bellSlash" }`.

- [ ] **Step 1:** In `test_glyphs`, add `"bellSlash"` to the names checked. Run `MFRUITOS_QML=$Q/bin/qml python3 -m pytest -q -p no:cacheprovider tests/test_theme.py -k glyphs`. Expected: FAIL.
- [ ] **Step 2: Add the glyph.** `bellSlash` is the bell's stroke with the bell's base shortened, plus a line from (4, 4) to (20, 20). Add the tile's `glyphTapped` (a TapHandler on an item around the slider's glyph) and `dragging` (an alias of the DragHandler's `active`). Space on a slider emits `glyphTapped`.
- [ ] **Step 3:** Run the theme tests. Expected: PASS. Check the picture of the glyph at 24 px on Weston.
- [ ] **Step 4:** Add the changelog entry and commit.

### Task 2: `Brightness`, the backlight, set through logind

**Files:**
- Create: `desktop/shell/src/brightness.h`, `desktop/shell/src/brightness.cpp` (add to `shell_sources`)
- Modify: `desktop/shell/tests/tst_controls.cpp`

**Interfaces:**
- Produces: the QML singleton `Brightness` (`QML_ELEMENT QML_SINGLETON`).
  - `available: bool` and `brightness: double` (0..1), both NOTIFY `changed`.
  - `Q_INVOKABLE void setBrightness(double)` and `Q_INVOKABLE void rescan()`.
  - The static helpers `static QString pick(const QString &classDir)`, which gives a device name or empty, and `static int toRaw(double v, int max)` and `static double fromRaw(int raw, int max)`.
- **Rules:**
  - **Choosing a device:** the preference is firmware, then platform, then raw (the `type` file), then by name.
  - **Usable:** `max_brightness` must be greater than 0, and `brightness` and `actual_brightness` must be readable.
  - **Scale:** the lowest raw value is `max(1, round(max * 0.05))`. `toRaw(0) == low`, `toRaw(1) == max`, and `fromRaw(low) == 0`.

- [ ] **Step 1: Write failing tests in `tst_controls.cpp`,** using a `QTemporaryDir` as `$MFRUIT_SHELL_BACKLIGHT`:
  - **`pickPrefersFirmware`:** with dirs `a` (raw) and `b` (firmware), `pick` gives `b`.
  - **`noUsableBacklight`:** with `max_brightness` at 0 or missing, `pick` gives empty and `Brightness().available()` is false.
  - **`scale`:** with max 255, `toRaw(0, 255) == 13`, `toRaw(1, 255) == 255`, `fromRaw(13, 255) == 0` and `fromRaw(255, 255) == 1`.
  - **`followsFile`:** writing `actual_brightness` updates `brightness()`, through the watcher.
  - **`rescan`:** a device made after construction is found by `rescan()`.
  - **`refusedGoesBack`:** with no logind on the bus, `setBrightness(0.9)` ends with `brightness()` back to the file's value within 3 s.
  - **`oneCallInFlight`:** three `setBrightness` calls in a row make one call at once (count with a `calls()` debug counter).
- [ ] **Step 2:** Run `ctest -R controls`. Expected: FAIL (it does not compile).
- [ ] **Step 3:** Implement it. Log at `lcControl`: "brightness: <name> <raw>/<max>", "control centre: brightness <raw>", and "logind refused brightness - <message>".
- [ ] **Step 4:** Run `ctest -R controls`. Expected: PASS. Commit.

### Task 3: The panel's layout, wiring and the status bar

**Files:**
- Modify: `desktop/shell/ControlCentrePanel.qml`, `desktop/shell/ControlCentre.qml` and `desktop/shell/StatusBar.qml` (the DND glyph becomes `bellSlash`)
- Modify: `desktop/shell/tests/qml/tst_controlcentre.qml`

**Interfaces:**
- Consumes: Task 1's `glyphTapped` and `dragging`; Task 2's `Brightness`.
- Produces:
  - **New panel properties:** `brightnessAvailable: bool` and `brightness: real`.
  - **New signal:** `brightnessMoved(real)`.
  - **Removed:** the `muteTile`.
  - **objectNames:** `wifiTile`, `bluetoothTile`, `darkModeTile` (Button kind, moon), `doNotDisturbTile` (Button kind, bell), `brightnessSlider` and `volumeSlider` (Slider kind). The power buttons keep theirs.

- [ ] **Step 1: Write failing tests in `tst_controlcentre.qml`:**
  - **`test_0_layout`:** `wifiTile` is at (0, 0), 152×72. `bluetoothTile` is at (0, 80). `darkModeTile` is at (160, 0) with glyph `moon`. `doNotDisturbTile` is at (160, 80) with glyph `bell`, and `bellSlash` when checked. Without a backlight, `brightnessSlider` is not visible, `volumeSlider` is at (240, 0), 72×152, and `panel.implicitWidth == 312`. With `brightnessAvailable`, brightness is at (240, 0), volume at (320, 0), and the width is 392. The power row is at y 160, as wide as the panel.
  - **`test_volume_mute_and_drag`:**
    - A click at the speaker (36, 128 in the slider) emits `muteRequested(true)`. While `muted`, the glyph is `speakerSlash` and the level is empty.
    - A drag up while muted emits `muteRequested(false)` and `volumeMoved`. Space on the slider emits `muteRequested`.
  - **`test_brightness_moves`:** a drag on `brightnessSlider` emits `brightnessMoved`. The source's value is followed when not dragging.
  - **Keyboard:** the order is Wi-Fi, Bluetooth, Dark Mode, DND, (brightness), volume, Log Out, Restart, Shut Down, then Wi-Fi again.
- [ ] **Step 2:** Run `tst_qml -input tst_controlcentre.qml`. Expected: FAIL.
- [ ] **Step 3: Rewrite the panel's tiles,** keeping its signals for Wi-Fi, Bluetooth, Dark Mode, DND, volume and mute.
  - **ControlCentre.qml:** bind the brightness values, and call `Brightness.rescan()` in `open()`.
  - **StatusBar.qml:** use `bellSlash`.
- [ ] **Step 4:** Run the QML tests and `qmllint` (`ctest`). Expected: PASS, except the known local `qmllint-ShellWindow.qml`. Take before and after pictures on Weston, light and dark. Commit.

### Task 4: Packaging, docs and the device check

**Files:**
- Modify:
  - `packages/mfruitos-shell/debian/changelog` (0.11) and `packages/mfruitos-shell/debian/control` (theme >= 0.7)
  - `desktop/shell/CMakeLists.txt` (VERSION 0.11)
  - `desktop/shell/README.md` and `desktop/shell/mfruit-shell.1` (if it mentions Control Centre's tiles)
  - `tests/device/session.sh`: the Control Centre questions name the moon, the bell, the crossed-out bell in the status bar, and the mute tap.
  - `tests/test_session_dpkg.py`: only if its pixel or Tab checks need it.
  - `docs/STATUS.md`: new rows for theme 0.7 and shell 0.11, AUTOMATED once CI passes.

- [ ] **Step 1:** Make the edits.
- [ ] **Step 2: Run** the full suite (`MFRUITOS_QML=… MFRUITOS_GREETER_IMPORT=… python3 -m pytest -q -p no:cacheprovider tests`), `shellcheck tests/device/session.sh` and `sh tests/hardware-guard.sh`. Expected: no failures.
- [ ] **Step 3:** Commit, push the branch, dispatch CI and check its control-centre picture.
