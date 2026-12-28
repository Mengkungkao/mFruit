# Board Detection Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Plugging in an ESP32 shows a desktop notification naming the port, and apps can read the board and its USB serial devices over D-Bus.

**Architecture:** `mfruitos-hardware`, a session service in C laid out as `platform/core` is: the D-Bus XML compiled in, handlers checked against it. libgudev gives the USB devices; key files in `hardware/` give the facts about boards.

**Tech Stack:** C17, GLib/GIO 2.80+, libgudev 238, CMake, pytest with PyGObject and umockdev.

**Spec:** `docs/superpowers/specs/2026-12-29-board-detection-design.md`

## Global Constraints

- No board model, gpiochip number or `/dev` path in code outside `hardware/`.
- Nothing runs as root; the service is a systemd user unit and opens no network socket.
- C with `-Wall -Wextra` and no warnings; the version in `CMakeLists.txt` is the changelog's.
- Commit messages have no co-author trailer. Nothing is pushed without the owner's word.
- Shared files (`docs/STATUS.md`, `docs/decisions.md`, `tests/session/*.sh`) get as few lines as possible, last, and the branch must still merge cleanly with #68 and #70.

## Review Focus

- An ESP32 that restarts over and over: one notification, not one each time (task 2).
- The device comes back on another port because a program held the old one: announced again, with the new port (task 2).
- One USB device with two serial ports: one notification that names both (task 2).
- A USB name with control characters, or very long: shown on one line, cut (task 2).
- No notification service, or no `mfruitos-system`, on the bus: the service keeps running and answers without them (tasks 1 and 2).

---

### Task 1: The board, over D-Bus

**Files:** create `hardware/profiles/raspberry-pi-4/board.conf`, `platform/dbus/org.mfruitos.Hardware1.Board.xml`, `platform/hardware/{CMakeLists.txt,mfruitos-hardware.service,org.mfruitos.Hardware1.service}`, `platform/hardware/src/{main,service,board}.[ch]`, `src/hardware.gresource.xml`, `platform/hardware/tests/{helpers.h,test-board.c,test-service.c}`, `tests/test_hardware.py`.

**Interfaces (produces):**
- `HardwareBoard *hardware_board_new (const char *root, const char *data)`: `model`, `profile` (`""` without one), `memory` (bytes), `header` (array of `HardwarePin {guint number; char *name; int gpio; GStrv functions}`), `buses` (name → node paths). `root` is put before `/proc` and the nodes; `data` is the folder with `profiles/`.
- `guint64 hardware_memory_sold (guint64 kib)`.
- D-Bus `org.mfruitos.Hardware1.Board` at `/org/mfruitos/Hardware1`: properties `Model s`, `Profile s`, `Memory t`; `GetHeader() → aa{sv}` (`pin u`, `name s`, `gpio i`, -1 for none, `functions as`); `GetInterfaces() → a{sa{sv}}` (`i2c`, `spi`, `serial`: `on b`, `devices as`; `camera`: `on b`).
- `$MFRUITOS_HARDWARE_ROOT`, `$MFRUITOS_HARDWARE_DATA` for tests.

- [ ] Tests first: `test-board.c` (profile chosen by the first `compatible` name that has one; none; a broken line left out; 3886772 KiB → 4 GiB, 948304 → 1 GiB, 440000 → 512 MiB) and `test_hardware.py` (model, memory, 40 pins, pin 3 = GPIO2 with SDA, interfaces on and off, camera from a stand-in `mfruitos-system` and left out without one, an unknown board, `interfaces.env` has the same nodes as `board.conf`).
- [ ] Run them: they fail, as there is nothing to build.
- [ ] Write the code until `python3 -m pytest tests/test_hardware.py` passes.
- [ ] Commit.

### Task 2: USB serial devices and their notification

**Files:** create `hardware/usb-serial.conf`, `hardware/board.svg`, `platform/dbus/org.mfruitos.Hardware1.Serial.xml`, `platform/hardware/src/{serial,announce}.[ch]`, `platform/hardware/tests/test-serial.c`; change `service.c`, `test_hardware.py`, `build/Dockerfile` (`libgudev-1.0-dev`, `umockdev`, `gir1.2-umockdev-1.0`).

**Interfaces (produces):**
- D-Bus `org.mfruitos.Hardware1.Serial`: property `Devices aa{sv}` (`port`, `name`, `manufacturer`, `product`, `serialNumber`, `vendorId`, `productId`, `link` all `s`, `usable b`), sorted by port, with `PropertiesChanged`; signals `DeviceAdded(a{sv})`, `DeviceRemoved(s port)`.
- `Notify` on `org.freedesktop.Notifications` 400 ms after a plug: summary `<name> connected`, body `Port: <port>` or `Ports: <port>, <port>`.

- [ ] Tests first, with umockdev and a stand-in notification service: the owner's ESP32-C3 (`303a:1001`) → `ESP32 board connected`, `Port: /dev/ttyACM0`; one there at the start is listed and not announced; a CP210x takes udev's name; every line of Review Focus; unplugging sends `DeviceRemoved`; a serial port that is not USB is ignored.
- [ ] Run them: they fail, as there is no such interface.
- [ ] Write the code until they pass, ten times over with four copies on one core.
- [ ] Commit.

### Task 3: On the owner's Pi

- [ ] Copy the program, not installed, to a folder in the Pi's home and run it in the session.
- [ ] Read the board and the ESP32-C3 over D-Bus, and compare the pins with GPIO Zero's.
- [ ] The owner unplugs the ESP32-C3 and plugs it in: the notification names the port.

### Task 4: The package

**Files:** create `packages/mfruitos-hardware/` (as `packages/mfruitos-core/`, with links `hardware` → `platform/hardware`, `dbus` → `platform/dbus`, `board` → `hardware/`), `platform/hardware/README.md`, `tests/device/hardware.sh`; change `packages/mfruitos-desktop` (0.10, depends on it), `tests/test_desktop.py`, `tests/session/{run,inside}.sh`, the READMEs, `docs/STATUS.md`, `docs/decisions.md`.

- [ ] `tests/test_desktop.py` expects `mfruitos-hardware (>= 0.1)`: it fails, then passes.
- [ ] `python3 -m pytest tests`, `sh tests/hardware-guard.sh`, `shellcheck`, and a build with `dpkg-buildpackage` pass here; sbuild and lintian run in CI.
- [ ] `git merge-tree` with `origin/main`, #60, #68, #70 and the sound branches: no conflicts.
- [ ] Commit.
