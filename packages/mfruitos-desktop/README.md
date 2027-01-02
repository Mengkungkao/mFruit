# mfruitos-desktop

The whole mFruit OS desktop, in one package to install. It holds eight files
of its own; the rest is what it depends on.

| Brings | What |
|---|---|
| `mfruitos-greeter` (0.2 or later), `mfruitos-session`, `mfruitos-shell` (0.5 or later), `mfruitos-desktop-theme` (0.4 or later, which gives the file manager its look and draws its and Command's icons) | The login screen, the session (labwc) and the shell, and the look of other apps |
| `mfruitos-hardware` | The notification with the port of a board that is plugged into USB, and what the hardware apps read |
| `ca-certificates`, `curl`, `git`, `python3-pyudev`, `python3-venv` | What mDeveloper needs of the system. It is an app of mFruit Store, in the category mFruit, and an app in mFruit OS's own format cannot bring packages |
| `mfruitos-lock` | The lock screen: Super+L, and the password after the screen turned off |
| `mfruitos-processing` | Processing, which shows what is running and quits an app that hangs |
| `libspa-0.2-bluetooth` | Sound over Bluetooth: PipeWire only suggests it, and without it headphones and speakers pair but play nothing |
| `pipewire-pulse`, `wireplumber`, `upower`, `gsettings-desktop-schemas`, `libnotify-bin` | What the shell reads and changes: the sound, the battery, Dark Mode's settings; and `notify-send` |
| `xwayland` | For apps that only speak X11, such as Thonny |
| `squeekboard` | Raspberry Pi's on-screen keyboard, for the status bar's Keyboard button |
| `dconf-cli`, `python3` | For the Thonny plug-in below, which reads Dark Mode's setting |
| `chromium`, `pcmanfm` | The web browser and the file manager, from Raspberry Pi's archive on Raspberry Pi OS |

The shell only recommends the services. The image installs packages without
their recommendations, to stay small, so this package names them.

| Installs | What |
|---|---|
| `/usr/share/mfruitos/applications/pcmanfm-desktop-pref.desktop` | Hides PCManFM's Desktop Preferences, for the desktop PCManFM draws with `--desktop`, which mFruit OS does not use. The shell reads this folder after `~/.local/share/applications/` and before `/usr/share/applications/` (see [desktop/shell/README.md](../../desktop/shell/README.md)), so a person's own copy brings it back. |
| `/usr/share/mfruitos/applications/pcmanfm.desktop` | PCManFM shows as **File**. It has `TryExec`, as the next one; `pcmanfm` still finds it in search. |
| `/usr/share/mfruitos/applications/zutty.desktop` | Zutty shows as **Command**, with the mFruit icon theme's drawing for `zutty`. It has `TryExec`, so it shows only when Zutty is installed; its old name still finds it in search. |
| `/usr/share/mfruitos/applications/htop.desktop` | Hides htop's own entry: Processing is an app of mFruit OS's own. htop still runs in Command, and a person's own copy of its entry brings its icon back. |
| `/etc/htoprc` | htop's layout for whoever has no settings of their own: one line for each app (no threads, nothing of the kernel's), its name first and the busiest on top. htop copies it to `~/.config/htop/htoprc` when it is left for the first time, and its Setup (F2) changes that copy; without the copy this layout is back. Its colours are the terminal's, from the shell (`terminal-*.xresources`). |
| `/usr/share/mfruitos/xdg/pcmanfm/default/pcmanfm.conf` | The file manager's side pane, 220 pixels wide to start with (its own default is 150). Dragging its edge changes it, and PCManFM keeps that in `~/.config/pcmanfm/`. |
| `/usr/share/mfruitos/xdg/mimeapps.list` | Links, pictures and PDFs open in Chromium until the person chooses something else (Settings, General, Default Apps). Chromium shows pictures and PDFs, but its desktop file does not say so; ImageMagick's bare window opened pictures instead, and nothing PDFs. The person's `~/.config/mimeapps.list` and one in `/etc/xdg` count over it. |
| `/etc/chromium/master_preferences` | What a new person's Chromium starts with: Raspberry Pi's file (`rpi-chromium-mods`, moved to `master_preferences.raspberrypi` with `dpkg-divert`) with the tabs in the title bar, no bookmarks bar and no welcome page. A link to `/usr/share/mfruitos/chromium/`. |
| `/etc/chromium.d/mfruitos-look` | Read by Chromium's launcher at each start. When every screen that is on is small (its shorter side at most 800 pixels): bigger tabs and buttons with a touch screen (`--top-chrome-touch-ui=enabled`), none of Chromium's own window buttons, as the status bar has them, and under 500 pixels everything a tenth smaller, as Chromium's window is at least 500 wide. It starts the next one when something is to change. A link too. |
| `/usr/lib/mfruitos/chromium-look` | Gives the look to somebody who used Chromium before, once, and lets the title bar follow the screen until they choose it themselves: two settings in their profiles, changed while Chromium is closed. `~/.config/mfruitos/chromium-look` has what it set last. |
| `/usr/lib/environment.d/60-mfruitos-desktop.conf` | Adds `/usr/share/mfruitos/xdg` at the end of `XDG_CONFIG_DIRS` for the systemd user manager, which starts the shell and through it the apps. Programs that take their settings from the first folder that has them see no change; PCManFM keeps what it reads last before the person's own file, so for it this folder counts over `/etc/xdg`. |
| `/usr/lib/python3/dist-packages/thonnycontrib/mfruit_dark_mode.py` | A Thonny plug-in: with Dark Mode on when Thonny starts, its default theme, Raspberry Pi, is drawn as its own Raspberry Pi Dark, and the default code colours as the default dark ones. It changes no settings, so with Dark Mode off Thonny is as before, and a theme the person chose stays. Thonny follows a change of Dark Mode the next time it starts. |
| `/usr/lib/python3/dist-packages/thonnycontrib/mfruit_menus.py` | A Thonny plug-in: an open menu closes when Thonny is minimised or left. labwc does not look after such a menu, which stayed in front of everything. |
| `/usr/lib/NetworkManager/conf.d/mfruitos-wifi-powersave.conf` | Wi-Fi power saving off (`wifi.powersave=2`): with it on, access points can drop a Raspberry Pi every few minutes. A connection's own setting still comes first; a file in `/etc/NetworkManager/conf.d/` with `wifi.powersave=3` turns it back on for all. |

The image does not install it yet: it installs the packages released to the
archive, so it gets this one after its first release. On Raspberry Pi OS
Lite with the mFruit OS archive (see [docs/convert.md](../../docs/convert.md)),
`sudo apt install mfruitos-desktop` and a reboot bring up the login screen.

## Tests

- `tests/test_desktop.py`: what it depends on, and its files.
- `tests/session/run.sh` (CI): installed with apt on Raspberry Pi OS Lite,
  from Raspberry Pi's archive for Chromium and PCManFM. Both are on the home
  screen and Desktop Preferences is not; search starts the file manager, and
  its window shows in the dock. Chromium does not start in the container,
  which gives it no sandbox: `tests/device/session.sh` starts it on a Pi.
