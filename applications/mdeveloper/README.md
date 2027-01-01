# mDeveloper on mFruit

Install **mDeveloper** from **mFruit Store**, in the category **By mFruit**.
Open **mDeveloper** from the home screen or search for a board name.
Use **GPIO & Sensors** and **Thonny** for Python on the Pi itself. Use
**mDeveloper** for a microcontroller plugged into USB.

## First project

1. Choose **Arduino**, **ESP32**, **Pico** or **STM32**. Check the board
   model. Keep the suggested project name or type one. **New Project**
   also offers a C/C++ project with a Makefile.
2. Choose **Create Project**. The starter file opens in the editor.
   Projects are saved in `~/mdeveloper-projects` by default. To use an existing
   sketch, choose **Open Folder** and enter its folder on the Pi.
3. Choose **Build** or press Ctrl+B. If a tool is missing, review the
   download prompt. After each installation, choose **Build** again.
   **Toolchains** lists installed tools and versions.
4. Plug in the board with a USB data cable. Select its port in the toolbar.
   **Upload** checks the build and the board. Check the target before
   confirming. Upload replaces the firmware on that board.
5. Open **Serial Monitor**, choose the same port and the project's baud
   rate (115200 for the starter), then **Connect**. A new project for an
   ESP32 that is connected through the chip's own USB port, such as many
   ESP32-C3 boards, sends its serial output there. For an older project that
   does not, mDeveloper offers to turn on **USB serial on boot**, which is in
   **Project settings** too. Build and upload again after that.

**AI Engineer** is optional. It uses Claude Code and your own login.
**Build and serial options** in a new project let you choose a different
toolchain, framework, baud rate or USB mode where the board supports it.

mDeveloper starts a local server only while the app runs. Closing the window
stops jobs and releases the serial port. The editor only accepts connections
from this Pi. Only build projects you trust. Their build scripts run with your permissions.

## Find a build error

Open **Problems** and select a message to jump to its line in the editor.
F8 moves to the next issue and Shift+F8 goes back. Correct the code and
press Ctrl+B to rebuild. **Test** runs the project's host tests, or checks
that it compiles if the toolchain only supports a compile check.
Use **Serial Monitor** to inspect a running board.

## mFruit desktop on Raspberry Pi 4B

mDeveloper has its own sources here in mFruit. The starting point was
[mCode Studio 0.4.0](https://github.com/Mengkungkao/mCode/tree/68f4cef04c47ed9380025b8d0d111c9fd29c414a).
The desktop app runs without the Whisplay daemon or display SDK.
It keeps its own settings, login sessions and project folder.
Use **Open Folder** to edit a previous mCode project in place. The editor
still recognises its `.mcode/project.json` board and build configuration.

The launcher in `desktop/` starts the editor in a private Chromium profile.
The local sign-in link expires after one use. Closing the window removes
the profile and revokes the desktop session. `app/web/static/` contains
the project chooser, board illustrations, editor and desktop styling.

- mFruit Store has the per-user archive, an app in mFruit OS's own format. Build it with
  `python3 applications/mdeveloper/desktop/stage.py --archive build/out/mdeveloper`.
  It includes CodeMirror for offline editing. Install it with `mfruit-app install
  build/out/mdeveloper/mdeveloper-0.4.1.mfruitapp` and open it with `mfruit-app run
  org.mfruitos.MDeveloper`. It uses the data directory mfruit-app provides.
  The archive needs Python 3, Chromium, git, curl, CA certificates,
  python3-pyudev and python3-venv, which `mfruitos-desktop` brings. It uses the first free port from 8785 to 8794.
- The package [mfruitos-mdeveloper](../../packages/mfruitos-mdeveloper/README.md) is the same app
  for APT: `make package PKG=mfruitos-mdeveloper`. It uses Debian's
  CodeMirror, and `$XDG_DATA_HOME/mdeveloper` or `~/.local/share/mdeveloper`. Both have
  the same desktop ID, and `mfruit-app` does not install the app beside the package:
  remove that first. Projects stay where they are.

Run `python3 -m pytest tests/test_mdeveloper.py tests/test_apps.py`.
For a device check on the Pi 4B, repeat the first project with an Uno
and an ESP32. Check the serial heartbeat after each upload, close mDeveloper,
then reopen each project from **Recent Projects**.
