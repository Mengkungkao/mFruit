# Status bar like a Mac's menu bar: implementation plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** a taller bar sized to the screen, with these parts:
- the app in front on the left;
- Search, Keyboard, Wi-Fi, Bluetooth, Sound and Battery buttons;
- a Control Centre button;
- the date and time on the right.

Wi-Fi, Bluetooth, Sound and Battery each drop a small frosted menu. The Keyboard button shows Raspberry Pi's on-screen keyboard (squeekboard).

**Architecture:**
- The bar splits into a window (`StatusBar.qml`) and a testable item (`StatusBarContent.qml`).
- The menus are one overlay layer-shell surface per screen (`StatusMenu.qml`). Its contents are a testable item (`StatusMenuPanel.qml`).
- New C++:
  - a `Keyboard` singleton, which watches `sm.puri.OSK0`;
  - `Windows.activeAppId`;
  - `Bluetooth.connectedNames`.
- Main.qml keeps menus, search, the switcher, Control Centre and Notification Centre one at a time.
- Control Centre and Notification Centre leave the bar out of their input region.

**Tech Stack:** Qt 6.8 Quick and QML, LayerShellQt, QtDBus, Qt Quick Test, CMake, pytest (session test in a Raspberry Pi OS container), Debian packaging.

**Spec:** `docs/superpowers/specs/2026-12-25-status-bar-menus-design.md`

## Global Constraints

- Qt 6.8 APIs only (Trixie). Every surface is a layer-shell surface (`ShellWindow`).
- Poll nothing: D-Bus signals, `QDBusServiceWatcher`, `QFileSystemWatcher`, the compositor's events.
- Nothing in the UI runs as root. Raspberry Pi's own interfaces: raspi-config's On-screen Keyboard option, through `/etc/xdg/autostart/squeekboard.desktop`.
- No Apple glyphs: new glyphs are original strokes on the theme's 24-pixel grid.
- No hardcoded board, screen size or `/dev` path outside `hardware/profiles/` (`sh tests/hardware-guard.sh`).
- Bar height: `round(min(w, h) × 0.035)`, clamped 32–44. Text: `round(height × 0.37)`, clamped 13–16. Glyph: `round(height × 0.47)`, clamped 16–20.
- Menu card: `round(280 × text / 13)` wide, 4 pixels under the bar, right edge on the icon's right edge, kept 8 pixels inside the screen.
- Versions:
  - `mfruitos-theme` 0.8;
  - `mfruitos-shell` 0.12 (Depends theme >= 0.8);
  - `mfruitos-session` 0.7;
  - `mfruitos-desktop` 0.3 (Depends `squeekboard`).
- Changelog sign-off: `Mengkungkao <mengkungkao@gmail.com>`. No Co-Authored-By trailer in commits.
- QML files the shell installs are listed in `shell_qml` and in the qmllint loop in `desktop/shell/CMakeLists.txt`.

## Review Focus

1. **A very long app name** (60 characters) is elided and never runs into the right-hand icons.
   - Test: `test_long_app_name_elides` in Task 3.
2. **A small screen (800 × 480)**:
   - the bar is 32 pixels and every item fits;
   - the Battery menu, the right-most, stays 8 pixels inside the screen.
   - Tests: `test_small_screen_fits` (Task 3), `test_card_kept_on_screen` (Task 4).
3. **A value changing elsewhere while a menu is open** (Wi-Fi turned off in Control Centre or by nmcli): the menu's toggle follows the source.
   - Test: `test_toggle_follows_source` in Task 4.
4. **Squeekboard quitting or crashing while shown**: the button stops showing as on, and the next tap starts it again.
   - Test: `keyboardGoneClearsVisible` in Task 2.
5. **Hovering the bar with no menu open** opens nothing; with a menu open, hovering another menu icon switches menus.
   - Test: `test_hover_switches_only_while_open` in Task 3.

---

### Task 1: Theme 0.8, the keyboard and switches glyphs

**Files:**
- Modify: `desktop/themes/MFruit/Glyph.qml` (two entries in `paths`)
- Modify: `desktop/themes/MFruit/README.md` (Glyph row lists the new names where glyphs are listed)
- Modify: `packages/mfruitos-theme/debian/changelog` (0.8)
- Test: `tests/test_theme.py::test_glyphs`

**Interfaces:**
- Produces: `Glyph { name: "keyboard" }`, `Glyph { name: "switches" }`.

- [ ] **Step 1: Write the failing test.** In `test_glyphs`, add `"keyboard"` and `"switches"` to the tuple of names that must be in `glyphs["names"]`.
- [ ] **Step 2: Run it.** `MFRUITOS_QML=$Q/bin/qml python3 -m pytest -q -p no:cacheprovider tests/test_theme.py -k glyphs`. Expected: FAIL, `keyboard` not in names.
- [ ] **Step 3: Add the glyphs to `paths`:**
  - `keyboard`: a rounded rectangle 3..21 × 6..18 with corner radius 2, two rows of short key strokes (y 10 and 13.5), and a space bar from x 8 to 16 at y 15.5. Stroke only.
  - `switches`: two pills (x 4..20, height 6, at y 5..11 and 13..19), with the knob circle at the right of the top pill and the left of the bottom one. Stroke only.
- [ ] **Step 4: Run it.** Same command. Expected: PASS. Also run `tests/test_theme.py tests/test_theme_dpkg.py`. Expected: no failures (the Gallery draws every name in `names`, `drawn == names`).
- [ ] **Step 5: Version and commit.**
  - Changelog `mfruitos-theme (0.8)` with a bullet: "Glyph: keyboard and switches, for the status bar's keyboard and Control Centre buttons."
  - README: the new names.
  - Commit "Theme 0.8: the keyboard and switches glyphs".

### Task 2: Shell C++: Keyboard, Windows.activeAppId, Bluetooth.connectedNames

**Files:**
- Create: `desktop/shell/src/keyboard.h`, `desktop/shell/src/keyboard.cpp`
- Modify: `desktop/shell/src/windows.h`, `windows.cpp` (activeAppId)
- Modify: `desktop/shell/src/bluetooth.h`, `bluetooth.cpp` (connectedNames)
- Modify: `desktop/shell/CMakeLists.txt`:
  - `src/keyboard.*` and `src/bluetooth.*` go into `shell_sources`;
  - remove bluetooth from the module-only SOURCES list.
- Test: `desktop/shell/tests/tst_controls.cpp`

**Interfaces:**
- Produces, `Keyboard` (QML_ELEMENT, QML_SINGLETON):
  - `Q_PROPERTY(bool available READ available NOTIFY changed)`: squeekboard is installed and the autostart file exists;
  - `Q_PROPERTY(bool running ...)`: `sm.puri.OSK0` has an owner;
  - `Q_PROPERTY(bool visible ...)`: its `Visible`;
  - `Q_INVOKABLE void toggle()`;
  - `static QStringList startCommand(const QString &sbout, const QString &squeekboard)`: `{sbout}` if that file is executable, else `{squeekboard}` if executable, else `{}`;
  - env overrides `MFRUIT_SHELL_OSK_AUTOSTART` (default `/etc/xdg/autostart/squeekboard.desktop`), `MFRUIT_SHELL_OSK_SBOUT` (default `/usr/bin/sbout`) and `MFRUIT_SHELL_OSK_SQUEEKBOARD` (default `/usr/bin/squeekboard`);
  - private slot `ownerChanged(const QString &name, const QString &oldOwner, const QString &newOwner)`, invoked by the tests.
- Produces, `Windows`:
  - `Q_PROPERTY(QString activeAppId READ activeAppId NOTIFY activeAppIdChanged)`: the app ID of the activated window that is not minimised, else empty;
  - logs `windows: active app <id>` (debug, `lcStatus`) on change.
- Produces, `Bluetooth`:
  - `Q_PROPERTY(QStringList connectedNames READ connectedNames NOTIFY changed)`;
  - `static QStringList deviceNames(const QHash<QString, QVariantMap> &devices)`: connected devices' `Alias`, else `Name`, else the object path's last part, sorted.
  - Use the actual container type of `m_devices`.

- [ ] **Step 1: Write the failing tests in `tst_controls.cpp`:**
  - `keyboardStartCommand`: in a temp dir, an executable `sbout` gives `{dir/sbout}`. Without it, an executable `squeekboard` gives that. With neither, `{}`. A non-executable file does not count.
  - `keyboardAvailable`: `MFRUIT_SHELL_OSK_*` point into a temp dir. With squeekboard and the autostart file, `available` is true. Remove the autostart file: within 2 s (QTRY), `available` is false and `changed` was emitted. Writing the file back makes it true.
  - `keyboardGoneClearsVisible`: on a `Keyboard`, invoke `ownerChanged("sm.puri.OSK0", ":1.5", "")` after `ownerChanged("sm.puri.OSK0", "", ":1.5")`. `running` goes true, then false, and `visible` is false.
  - `bluetoothDeviceNames`: three devices:
    - connected with Alias "Keyboard";
    - connected with only Name "Mouse";
    - not connected "Phone".
    Gives `{"Keyboard", "Mouse"}`.
- [ ] **Step 2: Run them.** `cd $S/shell-build && cmake --build . -j6 && ctest -R '^controls$' --output-on-failure`. Expected: build fails (no `keyboard.h`, no `deviceNames`).
- [ ] **Step 3: Implement.**
  - `Keyboard` uses `QDBusServiceWatcher("sm.puri.OSK0", sessionBus, WatchForOwnerChange)`. On an owner, it reads `Visible` with `org.freedesktop.DBus.Properties.Get` (async). It connects `PropertiesChanged` on `/sm/puri/OSK0` for `Visible`. On losing the owner, `running` and `visible` go false.
  - `toggle()`:
    - running: async `SetVisible(!visible)`;
    - not running: start `startCommand(...)` through `Apps::scopeCommand(u"squeekboard.desktop"_s, random)` prefixing, as `Apps::launch` does, detached; on the next owner appearing, send `SetVisible(true)`.
  - A `QFileSystemWatcher` on the autostart file's directory re-checks `available`.
  - Debug logs (category `lcControl`): `keyboard: available|unavailable`, `keyboard: running|gone`, `keyboard: shown|hidden`, `keyboard: starting <command>`.
  - `Windows`: recompute `activeAppId` wherever the model's rows change state.
  - `Bluetooth::update()`: compare and set `m_connectedNames` from `deviceNames(m_devices)`, emitting `changed` on difference.
  - The existing log line becomes `bluetooth: on connected 1 (Keyboard)` (names in brackets, comma-separated, only when non-empty). The session test's `"bluetooth: on connected 1"` still matches as a prefix.
- [ ] **Step 4: Run them.** Same command, then `ctest -j4 -E qmllint-ShellWindow`. Expected: PASS, all.
- [ ] **Step 5: Commit** "Shell: Keyboard (squeekboard over D-Bus), the active app, connected Bluetooth devices' names".

### Task 3: The bar: size, layout, buttons, hover

**Files:**
- Modify: `desktop/shell/sizes.js` (`statusBar`, `statusText`, `statusGlyph`)
- Create: `desktop/shell/StatusBarContent.qml` (an Item: everything drawn in the bar)
- Create: `desktop/shell/StatusButton.qml` (one button: glyph or text, hover/pressed/open highlight)
- Modify: `desktop/shell/StatusBar.qml`:
  - the window: height from `Sizes.statusBar(Screen.width, Screen.height)`;
  - the material, then `StatusBarContent` filled from the singletons.
- Modify: `desktop/shell/CMakeLists.txt` (new files in `shell_qml` and the qmllint loop)
- Test: create `desktop/shell/tests/qml/tst_statusbar.qml`

**Interfaces:**
- Consumes:
  - Task 1's glyphs `keyboard`, `switches`;
  - Task 2's `Keyboard.available`/`.visible`, `Windows.activeAppId`, `Bluetooth.connectedNames`;
  - `Apps.idForAppId`, `Apps.entry(id).name`.
- Produces, `sizes.js`:
  - `statusBar(w, h) → int`;
  - `statusText(barHeight) → int`;
  - `statusGlyph(barHeight) → int`.
- Produces, `StatusBarContent` properties:
  - `appName`, `now` (date), `textSize`, `glyphSize`;
  - `doNotDisturb`, `wifiAvailable`, `wifiEnabled`, `networkKind`, `wifiStrength`, `bluetoothAvailable`, `bluetoothPowered`, `bluetoothConnected`;
  - `volumeAvailable`, `volume`, `muted`, `underVoltage`;
  - `hasBattery`, `batteryPercentage`, `batteryLow`, `charging`;
  - `keyboardAvailable`, `keyboardVisible`;
  - `openItem` (string: `""`, `"wifi"`, `"bluetooth"`, `"sound"`, `"battery"`, `"controlCentre"`, `"notifications"`).
- Produces, `StatusBarContent` signals:
  - `menuRequested(string kind, rect anchor)`, with the anchor in the content's coordinates;
  - `searchRequested`, `keyboardRequested`, `controlCentreRequested`, `notificationsRequested`.
- Produces, button objectNames: `appName`, `doNotDisturbIndicator`, `searchButton`, `keyboardButton`, `wifiButton`, `bluetoothButton`, `soundButton`, `underVoltageIndicator`, `batteryButton`, `controlCentreButton`, `clockButton`.
- Produces, logs: `status bar: items <name> <x> <width> ...` (debug, category `mfruit.shell.statusbar`) once laid out. The session test reads the item positions from it.

- [ ] **Step 1: Write the failing tests in `tst_statusbar.qml`** (TestCase, `when: windowShown`; a `StatusBarContent` 1280 wide, height `Sizes.statusBar(1280, 720)`):
  - `test_sizes`:
    - `Sizes.statusBar(1920,1080) == 38`, `(1280,720) == 32`, `(800,480) == 32`, `(3840,2160) == 44`, `(1080,1920) == 38`;
    - `statusText(38) == 14`, `(32) == 13`, `(44) == 16`;
    - `statusGlyph(38) == 18`, `(32) == 16`, `(44) == 20`.
  - `test_order`: with every item visible, the visible items' x increase in this order: `doNotDisturbIndicator`, `searchButton`, `keyboardButton`, `wifiButton`, `bluetoothButton`, `soundButton`, `underVoltageIndicator`, `batteryButton`, `controlCentreButton`, `clockButton`. `appName` is at the left margin, 16.
  - `test_visibility`:
    - `keyboardAvailable: false` hides `keyboardButton`;
    - `hasBattery: false` hides `batteryButton`;
    - `doNotDisturb: false` hides the indicator;
    - `bluetoothAvailable: true, bluetoothPowered: false` shows `bluetoothButton` at opacity < 1;
    - `wifiAvailable: true, networkKind: "none"` shows `wifiButton`.
  - `test_clicks`: clicks on `searchButton`, `keyboardButton`, `controlCentreButton` and `clockButton` emit their signals once each. A click on `wifiButton` emits `menuRequested("wifi", r)` with `r` equal to the button's rect mapped to the content.
  - `test_hover_switches_only_while_open`:
    - `mouseMove` over `soundButton` with `openItem: ""` emits nothing;
    - with `openItem: "wifi"`, moving onto `soundButton` emits `menuRequested("sound", …)`;
    - moving onto `searchButton` emits nothing.
  - `test_open_highlight`: `openItem: "bluetooth"` makes `bluetoothButton.highlighted` true and the others false. `keyboardVisible: true` makes `keyboardButton.highlighted` true.
  - `test_long_app_name_elides`: a 60-character `appName` gives `appLabel.x + appLabel.width <= firstVisibleRightItem.x - 16`.
  - `test_small_screen_fits`: content 800 wide, height `Sizes.statusBar(800,480)`, everything visible. The `clockButton`'s right edge is <= 800 − 16, and `appLabel.width` >= 0.
  - `test_clock_text`: `now: new Date(2026, 11, 24, 23, 58)` shows a text containing `Qt.formatDate(now, "ddd d MMM")` and the locale's short time.
- [ ] **Step 2: Run them.** `cd $S/shell-build && cmake --build . -j6 && QT_QPA_PLATFORM=offscreen QT_QUICK_BACKEND=software QML_IMPORT_PATH=$S/shell-build/qml:$REPO/desktop/themes ./tst_qml -input ../../desktop/shell/tests/qml/tst_statusbar.qml` (paths as for the other tst_qml runs). Expected: FAIL (no `StatusBarContent`, no `Sizes.statusBar`).
- [ ] **Step 3: Implement.**
  - **sizes.js:** the three functions as in Global Constraints.
  - **StatusButton:** an Item.
    - It holds a `Glyph` or `Label` content, a `HoverHandler`, and a `TapHandler`.
    - Its background is a rounded rectangle, radius `height/4`. It is `Theme.color.fill` when hovered and `Theme.color.secondaryFill` when pressed, or when `highlighted` while the menu is open. Its colour animates over `Theme.motion.fast`.
    - Padding is 6 pixels around the content. Its height is `barHeight − 8`.
    - Signals: `clicked`, `hoveredChanged`.
    - Accessible: role `Button`, with `Accessible.name` given by the user.
  - **StatusBarContent:**
    - the app name is a `Label` (`id: appLabel`), emphasised, `textSize`, elided right, its width bounded by the first visible right-hand item;
    - the right side is a `Row` of `StatusButton`s and indicators, spacing 2, right margin 8;
    - the Wi-Fi glyph logic moves here from StatusBar.qml unchanged (arcs over a faint full Wi-Fi). It shows the faint Wi-Fi glyph when `wifiAvailable && networkKind === "none"`, and `ethernet` for `"ethernet"`/`"other"`;
    - sound and battery glyph logic moves from StatusBar.qml unchanged;
    - the battery percentage label stays beside the battery glyph inside `batteryButton`;
    - the clock label: `Qt.formatDate(now, "ddd d MMM") + "  " + time` (time as now).
  - **StatusBar.qml:** keeps `scope`, `layer`, `edges` and `exclusiveZone: height`.
    - `height: Sizes.statusBar(Screen.width, Screen.height)`.
    - Its properties feed `StatusBarContent`. `appName` comes from `Windows.activeAppId`: `""` gives `qsTr("Home")`; otherwise `Apps.entry(Apps.idForAppId(id)).name`, or the id when there is no entry.
    - It re-emits the content's signals and keeps `openItem` as a property set by Main.
  - Logs `status bar: front app <name>` (debug) when the name changes.
- [ ] **Step 4: Run them.** Same command, then all tst_qml files and `ctest -j4 -E qmllint-ShellWindow`. Expected: PASS. The existing tests are unaffected: Main still connects `notificationsRequested`/`controlCentreRequested`.
- [ ] **Step 5: Commit** "Status bar: taller to suit the screen, the app in front, buttons for each setting, the date and time on the right".

### Task 4: The menus

**Files:**
- Create: `desktop/shell/StatusMenuPanel.qml` (an Item: the card and its contents for one kind)
- Create: `desktop/shell/StatusMenu.qml`:
  - a `ShellWindow`, scope `mfruit-shell-menu`, overlay layer, all edges, `exclusiveZone: -1`, `keyboard: ShellWindow.ExclusiveKeyboard`, `visible: false`;
  - `InputRegion { rect: Qt.rect(0, barHeight, width, height - barHeight) }`;
  - a transparent MouseArea beside the card closes it;
  - Escape closes it.
- Modify: `desktop/shell/CMakeLists.txt` (both files in `shell_qml` and qmllint)
- Test: create `desktop/shell/tests/qml/tst_statusmenu.qml`

**Interfaces:**
- Consumes: Task 3's anchor rect convention, and the bar height from the window.
- Produces, `StatusMenuPanel` properties:
  - `kind` (`"wifi"`, `"bluetooth"`, `"sound"`, `"battery"`), `anchor` (rect, screen coordinates), `screenWidth`, `barHeight`, `textSize`;
  - the same source values as `ControlCentrePanel` uses for Wi-Fi, Bluetooth and the volume, plus `networkKind`, `wifiStrength`, `bluetoothNames`, `hasBattery`, `batteryPercentage`, `batteryLow`, `charging`, and `backdrop`.
- Produces, `StatusMenuPanel` signals: `wifiRequested(bool)`, `bluetoothRequested(bool)`, `volumeMoved(real)`, `muteRequested(bool)`.
- Produces, objectNames: `menuCard`, `wifiToggle`, `wifiNetwork`, `ethernetRow`, `bluetoothToggle`, `bluetoothDevice<N>`, `noDevices`, `volumeSlider`, `muteToggle`, `batteryText`.
- Produces, `StatusMenu`:
  - `function open(kind: string, anchor: rect)`, `function close()`, property `kind`;
  - logs `status menu: <kind> open` and `status menu: closed` (debug, category `mfruit.shell.statusmenu`).

- [ ] **Step 1: Write the failing tests in `tst_statusmenu.qml`** (a `StatusMenuPanel` in a 1280 × 720 root, `barHeight: 32`, `textSize: 13`):
  - `test_card_geometry`: `kind: "wifi"`, anchor `(1000, 0, 30, 32)`. The card is 280 wide, `card.y == 32 + 4`, and `card.x + card.width == 1030`.
  - `test_card_kept_on_screen`: `screenWidth: 800`, anchor `(780, 0, 20, 32)`. Then `card.x + card.width <= 800 − 8`, and with anchor `(0, 0, 20, 32)` `card.x >= 8`.
  - `test_wifi`:
    - `wifiEnabled: true, networkKind: "wifi", wifiName: "mFruitNet"`: `wifiNetwork` shows "mFruitNet";
    - a click on `wifiToggle` emits `wifiRequested(false)`;
    - `networkKind: "none"` shows "Not connected";
    - `networkKind: "ethernet"` shows `ethernetRow` with "Connected".
  - `test_toggle_follows_source`: with the menu showing, setting `wifiEnabled: false` from outside makes `wifiToggle.checked` false within one frame.
  - `test_bluetooth`:
    - `bluetoothNames: ["Keyboard", "Mouse"]` shows `bluetoothDevice0` "Keyboard" and `bluetoothDevice1` "Mouse";
    - `[]` shows `noDevices`;
    - a click on `bluetoothToggle` emits `bluetoothRequested(!bluetoothPowered)`.
  - `test_sound`:
    - dragging `volumeSlider` emits `volumeMoved`;
    - while `muted`, the first move also emits `muteRequested(false)` once;
    - a click on `muteToggle` emits `muteRequested(true)`.
  - `test_battery`: `batteryPercentage: 15, batteryLow: true, charging: false` shows `batteryText` "15%", plus "On battery" and "Low". With `charging: true`, it shows "Charging".
  - `test_keyboard_in_card`: the first control has focus after `focusFirst()`, Tab moves to the next, and Space on `wifiToggle` emits `wifiRequested`.
- [ ] **Step 2: Run them.** As in Task 3, with `tst_statusmenu.qml`. Expected: FAIL (no `StatusMenuPanel`).
- [ ] **Step 3: Implement.**
  - **StatusMenuPanel:**
    - The card is a `MaterialRect` with `Theme.material.regular` and `radius: Theme.radius.panel`, padded `Theme.space.sm`.
    - Rows are `ListRow` with `accessory: ListRow.Toggle` for the switches. Its `checked` comes from the source through `Binding` with `RestoreNone`, as ControlTile does: shown at once, the source then wins.
    - The volume is a theme `Slider` (`speakerLow` to `speaker`), with the same `unmuteAsked` rule as ControlCentrePanel.
    - Width: `Math.round(280 * textSize / 13)`.
    - `x = clamp(anchor.x + anchor.width − width, 8, screenWidth − 8 − width)`.
    - It fades in over `Theme.motion.fast` (0 under Reduce Motion).
  - **StatusMenu:**
    - It has a `ShellBackdrop` and a `StatusMenuPanel` filled from the singletons.
    - Its signals go to `Network.setWifiEnabled`, `Bluetooth.setPowered`, `Volume.setVolume` and `Volume.setMuted`.
    - `open()` sets `kind` and `anchor`, shows the window, then `focusFirst()`.
- [ ] **Step 4: Run them.** All tst_qml files and `ctest -j4 -E qmllint-ShellWindow`. Expected: PASS.
- [ ] **Step 5: Commit** "Status bar menus: Wi-Fi, Bluetooth, Sound and Battery, each under its icon".

### Task 5: Wiring: one at a time, panels leave the bar free, the keyboard button

**Files:**
- Modify: `desktop/shell/Main.qml`:
  - a `StatusMenu` per screen (`perScreen.menu`, its `barHeight` from that screen's bar);
  - `only()` covers every screen's menu;
  - `function openMenu(perScreen, kind, anchor)`;
  - the bar's signals: search → `only(search)`, keyboard → `Keyboard.toggle()`, controlCentre → `only(controlCentre)`, notifications → `only(notificationCentre)`, menuRequested → `openMenu`;
  - `openItem` bound per screen.
- Modify: `desktop/shell/ControlCentre.qml` and `desktop/shell/NotificationCentre.qml`:
  - `InputRegion { window: root; rect: Qt.rect(0, root.barHeight, root.width, root.height - root.barHeight) }`;
  - the scrim Rectangle starts at `y: root.barHeight`.
- Modify: `desktop/shell/tests/qml/tst_controlcentre.qml` only if it measures the scrim.
- Test: `tests/test_session_dpkg.py` (Task 6 runs it in CI). Locally, `ctest` and the qmllint of Main, ControlCentre and NotificationCentre.

**Interfaces:**
- Consumes: Tasks 2–4.
- Produces: `openMenu(perScreen: var, kind: string, anchor: rect)`:
  - it closes the others;
  - if that screen's menu is open on `kind`, it closes it;
  - otherwise it opens it with the anchor mapped to screen coordinates (the bar's surface is at y 0, x 0 of its screen).

- [ ] **Step 1:** There is no QML unit for Main. The failing check is the session test added in Task 6, Step 1 (`test_status_bar_menu_opens_and_switches`). Write it first, in this task, and confirm it fails against the Task 4 build in CI, or reason from the code that it cannot pass yet. Ledger which.
- [ ] **Step 2: Implement** the Main.qml, ControlCentre.qml and NotificationCentre.qml changes above.
- [ ] **Step 3: Run** `cmake --build . -j6 && ctest -j4 -E qmllint-ShellWindow`. Expected: PASS.
- [ ] **Step 4: Commit** "Status bar: one menu or panel at a time, the bar free under the panels, the keyboard button".

### Task 6: Session, desktop, session test, docs, device check

**Files:**
- Modify: `desktop/session/systemd/mfruitos-session.target`: add `Wants=app-squeekboard@autostart.service`, with a comment (raspi-config's On-screen Keyboard option writes the autostart file; systemd's XDG autostart generator makes the unit; no file, no unit, nothing starts).
- Modify: `packages/mfruitos-session/debian/changelog` (0.7) and any session test of the target's contents (`tests/test_session*.py`, `grep -n "mfruitos-session.target"`).
- Modify: `packages/mfruitos-desktop/debian/control` (`squeekboard,`, sorted) and `debian/changelog` (0.3).
- Modify: `packages/mfruitos-shell/debian/changelog` (0.12), `debian/control` (theme >= 0.8), `desktop/shell/CMakeLists.txt` (VERSION 0.12).
- Modify: `tests/session/inside.sh`: install `wlrctl` (pointer clicks) and keep the dpkg-query line in step with any package it now lists.
- Modify: `tests/test_session_dpkg.py`: helper `click(session, x, y)` (`wlrctl pointer move -10000 -10000`, `move x y`, `click left`) and `bar_items(log_path)` (parses `status bar: items`). New tests:
  - `test_status_bar_menu_opens_and_switches` (written in Task 5):
    - clicking `wifiButton`'s centre logs `status menu: wifi open`, and the layer surface `mfruit-shell-menu` is on layer 3 with keyboard interactivity 1;
    - Space flips Wi-Fi off in the stand-in NetworkManager, and Space again flips it on;
    - moving the pointer onto `soundButton` logs `status menu: sound open`;
    - Escape logs `status menu: closed`.
  - `test_control_centre_button_and_clock_switch_panels`:
    - clicking `controlCentreButton` opens Control Centre (`control centre: open`);
    - clicking `clockButton` while it is open logs `control centre: closed` and Notification Centre open: the bar is reachable under a panel;
    - clicking `clockButton` again closes it.
  - `test_front_app_name`: with the probe app focused, the log has `status bar: front app` with the probe's desktop name.
  - `test_keyboard_button_shows_squeekboard`:
    - clicking `keyboardButton` logs `keyboard: starting` and then `keyboard: shown`;
    - `busctl --user get-property sm.puri.OSK0 /sm/puri/OSK0 sm.puri.OSK0 Visible` says `b true`;
    - a second click logs `keyboard: hidden`.
    - Rule if squeekboard cannot run headless in the container: skip with the reason from its log, and ledger it.
- Modify: `desktop/shell/README.md`: the bar, the menus, the keyboard, and the `Keyboard` row in MFruit.Shell. Modify `desktop/shell/mfruit-shell.1`: the bar and the `MFRUIT_SHELL_OSK_*` variables. Modify `desktop/session/README.md`: the squeekboard unit.
- Modify: `tests/device/session.sh`: questions about the bar, in its status-bar part:
  - the app name on the left;
  - the date and time on the right;
  - each menu opening under its icon;
  - hover switching;
  - the Control Centre button;
  - the keyboard button showing and hiding the keyboard;
  - the clock opening Notification Centre while Control Centre is open.
- Modify: `docs/STATUS.md`: rows for theme 0.8, shell 0.12, session 0.7 and desktop 0.3 (IMPLEMENTED), appended at the end of the table.

- [ ] **Step 1:** Make the edits.
- [ ] **Step 2: Run** the full suite (`MFRUITOS_QML=… MFRUITOS_GREETER_IMPORT=… python3 -m pytest -q -p no:cacheprovider tests`), `shellcheck tests/device/session.sh tests/session/inside.sh` and `sh tests/hardware-guard.sh`. Expected: no failures. The session dpkg tests skip locally.
- [ ] **Step 3:** Commit. Push the branch, dispatch CI on it, and read the session test's results and pictures (`status-bar.png`, `status-menu-wifi.png`, taken by the new tests).
