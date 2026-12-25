# platform/core: mfruitos-core

`mfruitos-core` serves `org.mfruitos.Core1` on the D-Bus session bus: the
installed apps, starting them, which of them run, and the person's settings.
The shell, the Settings app and other apps use it; nothing in it needs root.

| | |
|---|---|
| Bus | the session bus |
| Name | `org.mfruitos.Core1` |
| Object | `/org/mfruitos/Core1` |
| Interfaces | [`org.mfruitos.Core1.Apps`](../dbus/org.mfruitos.Core1.Apps.xml), [`org.mfruitos.Core1.Settings`](../dbus/org.mfruitos.Core1.Settings.xml) |
| Started by | D-Bus, on the first call (`org.mfruitos.Core1.service`), through systemd (`mfruitos-core.service`) |

The interface files in [`platform/dbus/`](../dbus/README.md) are the
interface. The build compiles them into the program (a GResource), GDBus
serves its introspection from them and refuses a call whose arguments do not
match them, and the service does not start if a method or property in them
has no handler or a handler is not in them. Their comments say what each
method does, its errors and the keys of an app's `a{sv}`.

## From a terminal

```sh
# The apps, as the shell shows them
busctl --user call org.mfruitos.Core1 /org/mfruitos/Core1 org.mfruitos.Core1.Apps List
busctl --user --json=pretty call org.mfruitos.Core1 /org/mfruitos/Core1 org.mfruitos.Core1.Apps Get s chromium

# Start one; the reply is its process ID
busctl --user call org.mfruitos.Core1 /org/mfruitos/Core1 org.mfruitos.Core1.Apps Launch s org.thonny.Thonny
# ... with files
busctl --user call org.mfruitos.Core1 /org/mfruitos/Core1 org.mfruitos.Core1.Apps \
    LaunchUris sasa{sv} pcmanfm 1 /home/pi/Documents 0

# Which run
busctl --user get-property org.mfruitos.Core1 /org/mfruitos/Core1 org.mfruitos.Core1.Apps Running

# Settings
busctl --user call org.mfruitos.Core1 /org/mfruitos/Core1 org.mfruitos.Core1.Settings Set sv appearance.accent s blue
busctl --user call org.mfruitos.Core1 /org/mfruitos/Core1 org.mfruitos.Core1.Settings Get s appearance.accent
busctl --user call org.mfruitos.Core1 /org/mfruitos/Core1 org.mfruitos.Core1.Settings List
busctl --user call org.mfruitos.Core1 /org/mfruitos/Core1 org.mfruitos.Core1.Settings Reset s appearance.accent

# What it does: its log
journalctl --user -u mfruitos-core
```

An app's ID is its desktop file ID (`org.thonny.Thonny.desktop`); every
method also takes it without `.desktop`.

## Apps

The apps are the desktop files (the freedesktop.org Desktop Entry
Specification), read by the rules the shell uses
([`desktop/shell/src/apps.cpp`](../../desktop/shell/src/apps.cpp)), so both
know the same apps by the same IDs:

- The folders, the first winning: `$XDG_DATA_HOME/applications` (the
  person's), `/usr/share/mfruitos/applications` (mFruit OS's), then
  `applications/` in each of `$XDG_DATA_DIRS`.
- A file in a folder inside `applications/` has the folders in its ID:
  `kde4/konsole.desktop` is `kde4-konsole.desktop`.
- A `Hidden` file, or one that is not an app, hides the ID: so mFruit OS
  hides an entry that is no use on its desktop, and the person can hide one
  or bring it back.
- An app is installed when its `TryExec` program is there and it is meant
  for this desktop (`OnlyShowIn`, `NotShowIn` and `$XDG_CURRENT_DESKTOP`).
  `List` leaves out `NoDisplay` apps; `Get` and `Launch` take them.
- Names, generic names, comments and keywords are in the person's language
  when the file has it.

When a desktop file comes, goes or changes (the kernel says so; nothing is
polled), it reads them again and sends `AppsChanged` if what `List` answers
changed.

### Starting an app

`Launch` and `LaunchUris` build the command from `Exec` as the specification
says (quoting, `%f %F %u %U`, `%i`, `%c`, `%k`; `Terminal=true` runs it with
`x-terminal-emulator -T <Name> -e`, so that the shell knows its window), in the
app's `Path` or the home folder.

With a systemd user manager on the bus, as in the mFruit OS session, each
command becomes a transient service, through `StartTransientUnit`:

| Property | Value | Why |
|---|---|---|
| Name | `app-mfruit-<ID>@<random>.service` | systemd's naming for apps ([DESKTOP_ENVIRONMENTS](https://systemd.io/DESKTOP_ENVIRONMENTS/)); `<ID>` escaped as `systemd-escape` does |
| `Slice` | `app.slice` | |
| `Type` | `exec` | the start fails, and `Launch` says so, if the program cannot run |
| `ExitType` | `cgroup` | the app runs until its last process ends |
| `CollectMode` | `inactive-or-failed` | systemd forgets it once it ends |
| `AddRef` | `true` | it stays loaded until the service has read its process ID, then `Unref` |
| `Environment` | `XDG_ACTIVATION_TOKEN`, `DESKTOP_STARTUP_ID` | with `activation-token` |

systemd starts the app with its own environment, which labwc keeps up to
date with `WAYLAND_DISPLAY` and the rest, so the app finds the screen even
if `mfruitos-core` started before the desktop. The app is not a child of
`mfruitos-core` and keeps running when it stops; its output goes to the
journal under its own unit (`journalctl --user -u 'app-mfruit-*'`).

Without a systemd user manager (in a container), the app is started
directly, with `mfruitos-core`'s environment.

### Which apps run

`Running` lists the installed apps that have an active unit named for them by
systemd's convention, `app-<launcher>-<ID>@<random>.service` or
`app-<launcher>-<ID>-<random>.scope`, whoever started it: `mfruitos-core`,
the shell (`app-mfruit-<ID>-<random>.scope`), or another desktop's launcher.
systemd announces units coming, going and changing state; the service reads
the app units again then, and sends `PropertiesChanged` when the list
changes. An app started from a terminal, outside such a unit, does not
count. Without systemd, the apps the service started itself run until their
process ends.

## Settings

A key is two or more words of `a-z`, `0-9` and `-` joined by dots, such as
`appearance.accent`. A value is any D-Bus value but a file descriptor, at
most 64 KiB written out. Every file is a key file; the words before the
last dot are the group, and the value is GVariant text, with a type where
the text alone does not say it. (The names here are only examples: how the
desktop looks, dark or light, the accent and the wallpaper, is in GNOME's
GSettings, where other apps look for it.)

```ini
[appearance]
accent='blue'
reduce-motion=true

[dock]
size=uint32 40
```

| File | What |
|---|---|
| `/usr/share/mfruitos/settings.d/*.conf` | Defaults that packages give |
| `/etc/mfruitos/settings.d/*.conf` | Defaults that the administrator gives; win over the packages' |
| `~/.config/mfruitos/settings.conf` | The person's values (`$XDG_CONFIG_HOME`) |

Within a folder a later file (by name) wins. A setting with a default keeps
the default's type: `Set` with another type fails with `WrongType`.

The person's file is written whole on each change: a temporary file, synced,
renamed over the old one, and the folder synced (GLib's
`g_file_set_contents_full`), so a power cut leaves the old file or the new
one, never an empty one. Its comments stay. When a file is changed by hand
the service reads it again and sends `Changed` for what changed; a line that
is no key or no value, or a value of the wrong type, is left out with a
warning in the log.

No package gives defaults yet; the Settings app's pages add their keys.

## Code

A C program on GLib and GIO, as mFruit OS's services are (the owner's
choice, [decisions](../../docs/decisions.md)): GDBus serves the interfaces,
and GLib's key files, GVariant text, file monitors and child watches do the
rest. It needs nothing but GLib at run time.

| File | What |
|---|---|
| `src/main.c` | The program (`/usr/libexec/mfruitos-core`): options, the log, the bus name |
| `src/desktop.c` | Desktop files: the folders, the rules, `Exec` |
| `src/units.c` | systemd unit names for apps |
| `src/launcher.c` | Starting apps through systemd or directly; which run |
| `src/settings.c` | The settings store |
| `src/service.c` | D-Bus: the interfaces compiled in, the handlers, the signals |
| `src/core.gresource.xml` | The interface files the build compiles in |
| `tests/test-*.c` | Unit tests (GLib's test framework), run by `ctest` |
| `org.mfruitos.Core1.service` | D-Bus activation (`/usr/share/dbus-1/services/`) |
| `mfruitos-core.service` | The systemd user unit: `Type=dbus`, part of the graphical session |

Build it and run its unit tests with CMake (it needs `libglib2.0-dev`):

```sh
cmake -S platform/core -B build/core && cmake --build build/core && ctest --test-dir build/core
```

It builds with `-Wall -Wextra` and no warnings, against GLib 2.80 or later
(Debian Trixie has 2.84).

Under systemd its log goes to the journal with each message's priority;
otherwise each message is a line on stderr. `--debug` or
`MFRUITOS_CORE_DEBUG=1` logs every change too. `MFRUIT_OS_APPLICATIONS` and
`MFRUITOS_SETTINGS_DEFAULTS` (folders, separated by `:`) point it elsewhere,
for tests.

## Tests

- `tests/` here: unit tests in C for the rules (desktop files, `Exec`, unit
  names, the settings files) and the interfaces compiled in. The package
  build runs them too.
- [`tests/test_core.py`](../../tests/test_core.py): builds this folder with
  CMake (no warnings allowed) and runs the unit tests, then the service on a
  private session bus, started by D-Bus activation and driven with `busctl`:
  without systemd, and with a stand-in systemd user manager
  ([`tests/fakesystemd.py`](../../tests/fakesystemd.py)) that checks the
  transient units it asks for. `MFRUITOS_CORE_BUILD=<folder>` tests a build
  made elsewhere, such as one with `-fsanitize=address,undefined`.
- [`tests/session/`](../../tests/session/run.sh) (CI): the package installed
  on Raspberry Pi OS Lite, called with `busctl --user` in the desktop session
  test: an app listed, started, its window shown by labwc, and gone.
- [`tests/device/core.sh`](../../tests/device/core.sh): on a Pi, with the
  real systemd user manager.

## Limits

- An app started outside a unit named for it (from a terminal) does not
  show in `Running`.
- `Launch` always starts a new instance; an app that keeps one instance
  decides that itself.
- `DBusActivatable` apps are started from their `Exec` line, not through
  D-Bus.
- If no graphical session has started since `mfruitos-core` did (it was
  called over SSH, say), `$XDG_CURRENT_DESKTOP` may be unset for it, and
  `OnlyShowIn` apps are left out until it restarts with the next session.
