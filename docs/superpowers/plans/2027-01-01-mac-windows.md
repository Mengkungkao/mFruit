# Mac Windows Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Windows with their buttons at the left, full screen with the buttons in the status bar, and split screen; full screen from the start on a built-in screen.

**Architecture:** labwc does the windows (`desktop/session/labwc/rc.xml`): button order, no title bar when maximised, snapping, and a rule that maximises only on built-in screens. The desktop theme draws the buttons. The shell learns which screen each window is on, shows the buttons for the one in front there, and remembers which apps were left maximised.

**Tech Stack:** labwc 0.20.2, Qt 6.8 / QML, wlr-foreign-toplevel v3, GSettings, pytest, Qt Test.

**Spec:** docs/superpowers/specs/2027-01-01-mac-windows-design.md

## Global Constraints

- Never start labwc with our configuration on the Jetson: session tests run in CI only.
- No Apple icons; colours come from the MFruit tokens (`danger`, `warning`, `success`).
- A built-in screen is what `DisplayLogic::isBuiltIn` says: `DSI-`, `eDP-`, `LVDS-`.
- Branch `mac-windows`, on top of `notifications-right` (#95). New version of each package changed, dated after the one before (`tests/test_changelogs.py`); look for numbers taken on other branches first.
- Merge, publish: only with the owner's word.

## Review Focus

- A dialog or fixed-size window on a built-in screen: keeps its size.
- Two screens, a maximised app on each: each bar acts on its own window.
- The maximised window is minimised or closed: the buttons go, or show the next one's.
- An app whose window is larger than the screen: its title bar can be reached.
- The shell restarts while an app is maximised: the buttons come back.

---

### Task 1: The title bar

**Files:** `desktop/session/labwc/rc.xml`, `desktop/session/labwc/menu.xml`, `desktop/themes/system/generate.py`, `desktop/themes/system/mfruitos.gschema.override`; tests `tests/test_session.py`, `tests/test_desktop_theme.py`.

**Interfaces:** Produces a maximised window without a title bar; the menu `split-menu`.

- [ ] Tests first: layout is `close,iconify,max:`; `maximizedDecoration` is `none`; GTK's `button-layout` is `close,minimize,maximize:`; each theme has `{close,iconify,max,max_toggled}{,_hover}-{active,inactive}.svg`, active ones in `danger`, `warning`, `success`, `_hover` ones with a symbol; mouse context `Maximize`, right button, shows `split-menu`, whose items are `SnapToEdge left`, `SnapToEdge right`, `Maximize`; `W-Up` is `Maximize`, `W-Down` is `UnSnap`.
- [ ] See them fail; build it; see them pass; commit.

### Task 2: Windows on a monitor, full screen on a built-in screen

**Files:** `desktop/session/labwc/rc.xml`, `applications/mfruit-store/src/main.cpp`, `applications/mfruit-processing/src/main.cpp`; tests `tests/test_session.py`, `tests/test_session_dpkg.py`.

**Interfaces:** Consumes Task 1's maximised window. Produces: apps open at their own size unless the rule's `<query monitor="...">` names a built-in screen.

- [ ] Tests first: every rule that maximises asks for a built-in screen (`DSI-1`, `DSI-2`, `eDP-1`, `LVDS-1`), also those for Zutty, `*XTerm` and Thonny, and never for Settings or a dialog; Store and Processing call `show()`, and their rules for a size to go back to are gone.
- [ ] Session tests: a window opens at 480 by 320 in the middle on `HEADLESS-1`; with the name `HEADLESS-1` put into the rules it opens maximised with no title bar, and a dialog does not; a window asking for more than the screen has its title bar under the status bar.
- [ ] The tests that count on maximised windows press the probe's `m` first.
- [ ] See them fail; build it; see them pass; commit.

### Task 3: The shell knows the window in front on each screen

**Files:** `desktop/shell/src/windows.{h,cpp}`, new `desktop/shell/src/frontwindow.h`; tests new `desktop/shell/tests/tst_frontwindow.cpp`, CMakeLists.

**Interfaces:** Produces `Q_INVOKABLE QVariantMap Windows::front(const QString &screen) const` with `id`, `appId`, `maximized`, `fullscreen`, empty if none; `void Windows::minimizeWindow(int id)`; `void Windows::restoreWindow(int id)` (`unset_maximized`); signal `windowsChanged()` also when a window changes screen (`output_enter`, `output_leave`).

- [ ] Test first, on plain data (`frontOf(QList<Front>, screen)`): the most recently active that is not minimised on that screen; none; one on two screens; minimised ones left out.
- [ ] See it fail; build it; see it pass; commit.

### Task 4: The buttons in the status bar

**Files:** new `desktop/shell/WindowButtons.qml`; `desktop/shell/StatusBarContent.qml`, `desktop/shell/StatusBar.qml`; test `desktop/shell/tests/qml/tst_statusbar.qml`.

**Interfaces:** Consumes Task 3. `StatusBarContent` gains `property bool windowButtons` and signals `closeRequested`, `minimizeRequested`, `restoreRequested`; object names `windowCloseButton`, `windowMinimizeButton`, `windowRestoreButton`, also in `StatusBar.logItems()`.

- [ ] Tests first: shown only for a maximised window that is not fullscreen; the name moves to the right of them; each click and a double click on the name sends its signal; targets at least 28 px wide (44 on a built-in screen); each has an accessible name; they fit at 480 px beside the icons, the name giving way.
- [ ] Session test: maximise the probe, click green at its logged place, the window is 480 by 320 again with its title bar; minimise; close.
- [ ] See them fail; build it; see them pass; commit.

### Task 5: An app opens as it was left

**Files:** new `desktop/shell/src/leftfull.{h,cpp}`, `desktop/shell/src/windows.cpp`; test new `desktop/shell/tests/tst_leftfull.cpp`.

**Interfaces:** `class LeftFull { bool has(const QString &appId) const; void note(const QString &appId, bool maximized); }`, kept in the shell's GSettings as a list of app IDs, at most 100.

- [ ] Tests first: noted when the app's last window closes; taken out when it is left as a window; only the first window of an app is maximised; nothing is noted on a built-in screen; Settings is left alone.
- [ ] Session test: maximise, close, open: maximised. Restore, close, open: a window.
- [ ] See them fail; build it; see them pass; commit.

### Task 6: Pins that change, and ending an app

**Files:** `desktop/shell/src/pinned.{h,cpp}`, `dockapps.{h,cpp}`, `homelayout.{h,cpp}`, new `desktop/shell/src/appunits.{h,cpp}`; tests `tst_home.cpp`, new `tst_dockapps.cpp`.

**Interfaces:** `Pinned` becomes one object with `apps()`, `add(id)`, `remove(id)`, signal `changed()`; the dock and the home screen follow it. `DockApps` gains `Q_INVOKABLE void pin(int row)`, `unpin(int row)`, `pinApp(QString id)`, `quit(int row)`, `terminate(int row)`, `windowList(int row)`, role `canTerminate`. `AppUnits::ofApp(units, desktopId)` picks `app[-<launcher>]-<ID>-<random>.scope` and `app[-<launcher>]-<ID>@<random>.service`.

- [ ] Tests first: adding and removing is saved, synced and followed by both; removing all leaves an empty dock, not the defaults; units of another app whose ID starts the same are not picked.
- [ ] See them fail; build it; see them pass; commit.

### Task 7: The dock's menu, and adding from the home screen

**Files:** new `desktop/shell/DockMenuPanel.qml`, `DockMenu.qml`; `DockSlot.qml`, `DockShelf.qml`, `Dock.qml`, `DockFront.qml`, `HomeCell.qml`, `HomeScreen.qml`, `Main.qml`; tests `tst_dock.qml`, `tst_home.qml`, new `tst_dockmenu.qml`.

- [ ] Tests first: right click and a finger held open it and do not start the app; what is in it for each state; Terminate is last and needs a second press; Escape, a click beside it and a choice close it; the arrow keys; it stays on the screen at 480 px; the dock in front stays while it is open; an app dropped on the dock is pinned and a folder is not.
- [ ] Session test: pin the probe, close it, it is still in the dock and not on the home screen; terminate it: its process is gone.
- [ ] See them fail; build it; see them pass; commit.

### Task 8: Finish

**Files:** READMEs of session, shell and desktop theme, `docs/STATUS.md`, `docs/decisions.md`, changelogs, `tests/device/session.sh`.

- [ ] The device check asks for: the buttons at the left, full screen and back, minimise and the dock, halves by dragging and by right click, a dialog, the Whisplay alone and with a monitor.
- [ ] Pictures of the buttons and the bar, light and dark, at 1280x720, 1920x1080 and 480x640; look at them.
- [ ] Every test that runs here; push; CI; pull request. Stop there.
