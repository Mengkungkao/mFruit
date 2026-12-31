# mCode Studio on mFruit

Open **mCode Studio** from the home screen or search for a board name.
Use **GPIO & Sensors** and **Thonny** for Python on the Pi itself. Use
**mCode Studio** for a microcontroller plugged into USB.

## First project

1. Choose **Arduino**, **ESP32**, **Pico** or **STM32**. Check the board
   model. Keep the suggested project name or type one. **New Project**
   also offers a C/C++ project with a Makefile.
2. Choose **Create Project**. The starter file opens in the editor.
   Projects are saved in `~/mcode-projects` by default. To use an existing
   sketch, choose **Open Folder** and enter its folder on the Pi.
3. Choose **Build** or press Ctrl+B. If a tool is missing, review the
   download prompt. After each installation, choose **Build** again.
   **Development Tools** lists installed tools and versions.
4. Plug in the board with a USB data cable. Select its port in the toolbar.
   **Upload** checks the build and the board. Check the target before
   confirming. Upload replaces the firmware on that board.
5. Open **Serial Monitor**, choose the same port and the project's baud
   rate (115200 for the starter), then **Connect**.

**AI Engineer** is optional. It uses Claude Code and your own login.
**Build and serial options** in a new project lets you choose a different
toolchain, framework, baud rate or USB mode where the board supports it.

mCode starts a local server only while the app runs. Closing the window
stops jobs and releases the serial port. Network access is off by default.
If you choose to pair a phone, use a trusted network. The server uses HTTP
and a browser with full access can run terminal commands as you. Only
build projects you trust. Their build scripts run with your permissions.

## Integration

The [mCode repository](https://github.com/Mengkungkao/mCode) is pinned
as `upstream/`. The mFruit launcher starts its Studio and web interface
directly, without the Whisplay daemon, LCD or SDK. The private Chromium
profile keeps mCode separate from other browser windows. A one-use login
passes through a private file outside the project tree. The session is
revoked on exit. Other paired browsers keep their own sessions.

`desktop/stage.py` assembles the same app for two installation methods.
`desktop/static/` contains mFruit's project chooser, editor styling, icons
and desktop login. The IDE handles tool installation, project files,
builds, uploads, AI and serial communication. The phone layout stays
available on narrow screens.

From the repository root, fetch the pinned source once.

    git submodule update --init applications/mcode/upstream

- The desktop installs [mfruitos-dev-embedded](../../packages/mfruitos-dev-embedded/README.md).
  Build it with `make package PKG=mfruitos-dev-embedded`. It uses Debian's
  CodeMirror. The app uses `$XDG_DATA_HOME/mcode` or `~/.local/share/mcode`.
- On a desktop without that package, build the per-user archive with
  `python3 applications/mcode/desktop/stage.py --archive build/out/mcode`.
  It includes mCode's CodeMirror. Install it with `mfruit-app install
  build/out/mcode/mcode-0.4.0.mfruitapp` and open it with `mfruit-app run
  org.mfruitos.MCode`. It uses the data directory mfruit-app provides.
  Both installations have the same desktop ID. Use one at a time.
  The archive needs Python 3, Chromium, git, curl, CA certificates and
  python3-venv on the desktop. It uses the first free port from 8765 to 8774.

When updating, pin the new mCode commit, check the desktop integration
against the new web interface and update the Debian changelog.
Run `python3 -m pytest tests/test_mcode.py tests/test_apps.py`.
For a device check on the Pi 4B, repeat the first project with an Uno
and an ESP32. Check the serial heartbeat after each upload, close mCode,
then reopen each project from **Recent Projects**.
