# mfruit-shell

The parts of the mFruit OS desktop that are not apps, in QML with the
[MFruit module](../themes/MFruit/README.md). For now, a placeholder: the
desktop background on every screen, with the time and date and a hint for
the menu. The status bar, dock, home screen, search, app switcher, Control
Centre and notifications come in later tasks.

| File | What |
|---|---|
| `Main.qml` | One background window per screen (`Application.screens`), made and removed as screens come and go |
| `ShellWindow.qml` | A window that is a layer-shell surface: the `org.kde.layershell` attached properties (LayerShellQt) in one place |
| `mfruit-shell` | The launcher: Qt's `qml` tool on Wayland |
| `systemd/mfruit-shell.service` | The systemd user service; `mfruitos-session.target` wants it |

The windows are layer-shell surfaces on the background layer, anchored to
every edge, taking no keyboard focus and reserving no space. A shell drawn
as normal windows would end up under apps and in Alt+Tab.

Qt's `qml` tool runs it, so it needs no build. From this repository, in a
labwc session:

```sh
MFRUIT_SHELL_DIR=desktop/shell MFRUIT_QML_IMPORT=desktop/themes desktop/shell/mfruit-shell
```

The layer-shell module ships no type information, so `qmllint` cannot check
the attached properties: `ShellWindow.qml` alone is linted without the checks
that need it, and everything else with every check.
