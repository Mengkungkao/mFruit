# mfruitos-shell

The mFruit OS shell. Its code is in [desktop/shell](../../desktop/shell/README.md);
`shell/` here is a link to it, and `MFruit/` a link to the MFruit module,
which the build's `qmllint` needs (the package does not install it:
`mfruitos-theme` does).

| Installs | What |
|---|---|
| `/usr/share/mfruitos-shell/` | The shell's QML |
| `/usr/bin/mfruit-shell` | The launcher: Qt's `qml` tool on Wayland |
| `/usr/lib/systemd/user/mfruit-shell.service` | The systemd user service, `Restart=on-failure`, started by `mfruitos-session.target` |

It depends on `mfruitos-theme`, LayerShellQt's QML module
(`qml6-module-org-kde-layershell`), and the Qt Quick modules and Wayland
platform it uses. The shell is QML only, so the package is
`Architecture: all`.

## Tests

- The build runs `qmllint` and fails on any warning.
- `tests/test_session.py`: the service file.
- `tests/session/run.sh` (CI): in a real labwc, the shell asks for a
  layer-shell surface on the background layer and keeps running.
