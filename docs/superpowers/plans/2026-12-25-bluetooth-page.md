# Bluetooth Page Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** A Bluetooth page in Settings that turns Bluetooth on and off, and pairs, connects, disconnects and forgets devices.

**Architecture:** `BluetoothLogic` holds the decisions that need no bus (names, status text, codes, failure messages). `Bluetooth` follows BlueZ over QtDBus and gives QML two list models; `BluetoothAgent` answers BlueZ's pairing questions while a device is being paired. `BluetoothPage.qml` draws it in the frame the Wi-Fi page uses.

**Tech Stack:** C++20, Qt 6.8 (DBus, Qml, Quick, Test, QuickTest), BlueZ 5.82.

**Spec:** [2026-12-25-bluetooth-page-design.md](../specs/2026-12-25-bluetooth-page-design.md)

## Global Constraints

- `mfruitos-settings` 0.3; `mfruitos-desktop` 0.6 (0.4 and 0.5 are taken by pull request #43).
- Debug lines in the category `mfruit.settings`, beginning `bluetooth:`; never a pairing code.
- `qmllint` with no warnings; no compiler warnings (`-Wall -Wextra`).
- No sudo, no program started, no adapter name or `/dev` path but rfkill's.

## Review Focus

- A device that goes out of range, or is forgotten elsewhere, while its details or a code show: the sheet closes. (Task 3)
- BlueZ restarts during a pairing: the pairing ends with a message, the page fills again. (Task 2)
- A pairing question about another device, or from something that is not BlueZ: refused. (Task 2)
- The person leaves the page, or cancels, while a code shows: BlueZ's pairing is cancelled, with no error message. (Tasks 2 and 3)
- A phone that pairs but has nothing to connect to: paired, no error. (Task 2)

---

### Task 1: BluetoothLogic

**Files:** Create `desktop/settings/src/bluetoothlogic.{h,cpp}`, `desktop/settings/src/rfkill.{h,cpp}` (the shell's), `desktop/settings/tests/tst_bluetoothlogic.cpp`. Modify `desktop/settings/CMakeLists.txt`, `tests/test_settings.py`.

**Produces** (namespace `BluetoothLogic`):
- `struct Device { QString path, name; bool named, paired, connected; int battery = -1; }`
- `Device device(const QString &path, const QVariantMap &props, int battery)`; the name is Alias, else Name, else Address; `named` is whether it has a Name
- `QString status(const Device &, const QString &doing)`: "Connected · 80%", "Connected", "Not Connected", or `doing` + "…"
- `QString summary(bool hasAdapter, bool powered, const QList<Device> &)`: "", "Off", "Not Connected", the name, or "2 Connected"
- `QString code(uint passkey)`: six digits
- `QString pinProblem(const QString &pin, bool number)`: "" when it can be right
- `QString pairFailure(name, errorName, errorMessage)`, `QString connectFailure(name, errorName, errorMessage)`: "" when there is nothing to tell

- [ ] Write `tst_bluetoothlogic` for each of these, with the exact words; run it: it does not build
- [ ] Implement; run `ctest -R bluetoothlogic`: passes
- [ ] `tests/test_settings.py`: `rfkill.*` are the shell's, byte for byte
- [ ] Commit

### Task 2: Bluetooth and its agent

**Files:** Create `desktop/settings/src/bluetooth.{h,cpp}`, `desktop/settings/src/bluetoothagent.{h,cpp}`, `desktop/settings/tests/mockbluez.{h,cpp}`, `desktop/settings/tests/tst_bluetooth.cpp`.

**Produces** (QML element `Bluetooth`):
- Properties `available`, `hasAdapter`, `powered`, `summary`, `discovering`, `active`, `busy`, `devices` and `nearby` (`BluetoothDevices` models: roles `path`, `name`, `status`, `connected`, `battery`, `busy`; `count`)
- `setPowered(bool)`, `pair(path)`, `cancelPairing()`, `answerCode(bool)`, `answerPin(QString)`, `connectDevice(path)`, `disconnectDevice(path)`, `forget(path)`, `device(path) -> map`
- Signals `codeShown(name, code, typed)`, `codeToCompare(name, code)`, `pinNeeded(name, number)`, `questionOver()`, `paired(name)`, `failed(name, what, message)`

- [ ] `MockBluez`: a `QDBusVirtualObject` that owns `org.bluez`: adapters, devices, batteries, discovery, a pairing held open, and calls to the agent
- [ ] Write `tst_bluetooth`: lists and signals; on, off, blocked; discovery follows the page; pairing with each kind of question; cancelled, refused, timed out; the Review Focus lines; connect, disconnect, forget; run it: fails
- [ ] Implement; run `ctest -R bluetooth`: passes
- [ ] Commit

### Task 3: The page

**Files:** Create `desktop/settings/qml/BluetoothPage.qml`, `desktop/settings/qml/DeviceRow.qml`, `desktop/settings/tests/qml/tst_bluetooth.qml`. Modify `SettingsView.qml`, `tst_qml.cpp`, `CMakeLists.txt`, `tests/test_settings.py`.

**Consumes:** `Bluetooth` from Task 2. **Produces:** object names `item-bluetooth`, `item-devices`, `item-nearby`, `device-<name>`, `nearby-<name>`, `codeSheet`, `pinSheet`, `deviceSheet`, `forgetAlert`, `messageAlert`.

- [ ] Write `tst_bluetooth.qml`: the list's value; the switch by mouse and Space; pairing a keyboard with a code; comparing a code with Return and Escape; a PIN; a failure; details, disconnect, forget; no Bluetooth; the device going away; run it: fails
- [ ] Implement; run `ctest -R "qml|qmllint"`: passes
- [ ] Look at pictures of the page, light and dark
- [ ] Commit

### Task 4: Packages, the session test, the device test, the docs

**Files:** Modify `packages/mfruitos-settings/debian/{changelog,control}`, `packages/mfruitos-desktop/debian/{changelog,control}`, both READMEs, `tests/test_desktop.py`, `tests/test_session_dpkg.py`, `desktop/settings/README.md`, `docs/decisions.md`, `docs/STATUS.md`. Create `tests/device/bluetooth.sh`.

- [ ] `test_desktop.py` expects `libspa-0.2-bluetooth`; run it: fails; add the dependency: passes
- [ ] Session test `test_settings_bluetooth_page`: against python-dbusmock's BlueZ in labwc, the page shows the keyboard connected, and Space turns the adapter off and on
- [ ] `tests/device/bluetooth.sh`, after `wifi.sh`: pairs a real keyboard with the owner
- [ ] Docs; all Python tests, `shellcheck`, `ctest`; commit; push; CI
