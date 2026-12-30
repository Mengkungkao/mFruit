# desktop

The mFruit OS desktop: shell, panels, session and apps, in Qt 6 and QML.

| Folder | What |
|---|---|
| [themes/MFruit](themes/MFruit/README.md) | The design tokens and components, as the QML module `MFruit` |
| [gallery](gallery/README.md) | `mfruit-gallery`, which shows every token and component |
| [themes/system](themes/system/README.md) | The labwc, GTK 3 and icon themes made from the tokens, for apps not written with `MFruit` |
| `common` | C++ that more than one of these builds in: the keyboards connected, for the on-screen keyboards of the shell and the greeter |
| [greeter](greeter/README.md) | The login screen, for greetd |
| [lock](lock/README.md) | `mfruit-lock`: the lock screen |
| [session](session/README.md) | `mfruitos-session`: labwc with the mFruit OS configuration, and the shell as a systemd user service |
| [shell](shell/README.md) | `mfruit-shell`: the desktop's own surfaces (background with the home screen, status bar, dock, search, app switcher, Control Centre, notification banners and Notification Centre), as layer-shell surfaces; the session's notification server |
| [settings](settings/README.md) | `mfruit-settings`: the Settings app, a C++ program with QML views |

| Package | Folders |
|---|---|
| [`mfruitos-theme`](../packages/mfruitos-theme/README.md) | `themes/MFruit`, `gallery` |
| [`mfruitos-desktop-theme`](../packages/mfruitos-desktop-theme/README.md) | `themes/system` |
| [`mfruitos-greeter`](../packages/mfruitos-greeter/README.md) | `greeter` |
| [`mfruitos-lock`](../packages/mfruitos-lock/README.md) | `lock` |
| [`mfruitos-session`](../packages/mfruitos-session/README.md) | `session` |
| [`mfruitos-shell`](../packages/mfruitos-shell/README.md) | `shell` |
| [`mfruitos-settings`](../packages/mfruitos-settings/README.md) | `settings` |

At boot greetd shows the login screen; it starts `mfruitos-session` for the
person who logs in, and the session starts the shell.
