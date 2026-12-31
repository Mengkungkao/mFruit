# mfruit-processing

Processing, the task manager of mFruit OS: which apps are running, who runs
them and what they take, and quitting one that hangs. It is a C++ program
(`src/`); its views are QML (`qml/`), in the module `MFruit.Processing`, which
the build links into it, drawn with the
[MFruit module](../../desktop/themes/MFruit/README.md). The design is in
[docs/superpowers/specs](../../docs/superpowers/specs/2026-12-30-processing-design.md).

```sh
mfruit-processing
```

## What it does

- **Four figures** with their last two minutes as a line: Processor, Memory,
  Network and Temperature, each of the whole computer. A pointer on a line shows
  the value there. A computer without a sensor has three. From 80 °C on, where
  a Raspberry Pi 4 slows down, the temperature is red and says "Hot".
- **Apps** has one line for each app, however many processes it has.
  **Everything** adds the services, by plain names ("Wi-Fi", "Sound"), and the
  kernel as one line.
- **Who** is You, System or another person's name.
- **The order** is the busiest first. A click on a heading orders the list by
  that column, another one turns it round. The lines keep their places while
  the pointer moves over them, the list scrolls or the details are open, and
  an app moves only once its share has changed by a whole percent, so that
  those that do next to nothing stay where they are.
- **Search**, as you type, in names, in who, and in the names of the processes.
- **The details** of a line: how long it has run and its processes, and, for
  the person's own apps, Quit and Force Quit.
- **Quit** closes the app's windows, so that it can ask to save. An app
  without a window that can be found is told to end; it cannot ask, so
  Processing does. **Force Quit** ends all of the app's processes, and always
  asks first.
- What belongs to the desktop, to the system or to somebody else is shown and
  cannot be quit.

## What it cannot say

- How much of the network, or of the disks, one app uses: the kernel tells
  only root.
- The memory of the system's services and of other people's apps exactly. For
  the person's own processes it is the fair share (PSS), where memory that three
  processes share counts a third for each. For others it is an estimate: what
  they have less what they could share.

## How it knows

Every app that the shell or `mfruitos-core` starts gets a systemd unit named
for it, `app-<launcher>-<ID>…`, and every process it starts stays in there. So
the control group in `/proc/<pid>/cgroup` says which app a process belongs to
and whose it is. Names and icons come from `mfruitos-core`; those of services
from a table (`src/plainnames.cpp`), or else from systemd's description.

It looks every two seconds, on a thread of its own, and not while its window is
minimised, closed or covered, or the screen is off.

Nothing runs as root. Quit asks labwc to close the windows
(`wlr-foreign-toplevel-management`), and Force Quit asks the person's own
systemd to end the unit (`KillUnit`): it can reach only what is the person's,
and Processing asks only for units that are apps.

## Files

| File | What |
|---|---|
| `src/main.cpp` | The program and its one window |
| `src/activity.*` | `Activity`, what the window works with: looks again and again, and quits |
| `src/procreader.*`, `snapshot.h` | Reads `/proc` and `/sys` into a `Snapshot` |
| `src/units.*` | Whose a process is and which app's, from its control group |
| `src/tally.*` | From two snapshots to one entry for each app and service |
| `src/names.*`, `directory.*` | The names of apps, services and people, and where they come from |
| `src/plainnames.*` | The table of services: a plain name and a glyph |
| `src/activitylist.*` | The list, its order and its search |
| `src/chosen.*` | What the details show, also while the app ends |
| `src/meter.*` | A figure at the top and its last two minutes |
| `src/wording.*` | How numbers and times read |
| `src/appwindows.*`, `waylandwindows.*` | The open windows, from labwc, and closing them |
| `src/systemdunits.h` | systemd's answer to which units there are |
| `src/logging.*` | The log's category |
| `../../desktop/common/` | One window, the search, light or dark and the accent, apps' icons: shared with Settings, mFruit Store and the shell |
| `qml/Main.qml`, `ProcessingView.qml` | The window and what is in it |
| `qml/MeterTile.qml`, `Graph.qml` | A figure and its line |
| `qml/ListHeading.qml`, `ActivityRow.qml` | A column's heading and a line of the list |
| `qml/Details.qml`, `PillButton.qml` | The details and their buttons |
| `protocols/` | A link to the shell's copy of the protocol for windows |
| `org.mfruitos.Processing.desktop`, `.svg` | The desktop file and the icon |
| `mfruit-processing.1` | The manual page |
| `tests/testcomputer.*` | A computer of the tests' own: a folder with its `/proc` and `/sys` |
| `tests/testbus.*`, `mocks.h` | Buses of the tests' own, and stand-ins for systemd, `mfruitos-core` and the windows |
| `tests/tst_*.cpp` | The tests of each part above |
| `tests/tst_qml.cpp`, `tests/qml/tst_processing.qml` | The window with the keyboard and the mouse, off screen |

The window's Wayland app ID is `org.mfruitos.Processing`, the desktop file's
name, so the dock matches its window to its icon.

## Build and test

It needs Qt 6.8 (as Debian Trixie ships it), GLib and, for the QML tests and
`qmllint`, the folder that holds the MFruit module. The tests that quit
something need `dbus-daemon` and skip without it; no test reads the
computer's own `/proc`, reaches its buses or ends anything on it.

```sh
cmake -S applications/mfruit-processing -B build/processing -DMFRUITOS_QML_IMPORT_PATH=$PWD/desktop/themes
cmake --build build/processing && ctest --test-dir build/processing
```

`QT_LOGGING_RULES="mfruit.processing.debug=true"` logs the list, the line that is
opened and what is asked to quit. `MFRUIT_PROCESSING_ROOT` names a folder with
another `proc/` and `sys/` to read, which the session test uses.
