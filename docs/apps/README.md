# Make an app for mFruit OS

From nothing to an app that others can install from mFruit Store. You need a
Raspberry Pi 4 with mFruit OS and, for the last two steps, a GitHub account.
Knowing a little Python helps. Type the commands in a terminal on the Pi.

`mfruit-app --version` has to say 0.4 or later.

## 1. Make a small app that works

    mfruit-app new org.example.Clock "Clock"

The first part is the app's **ID**. It starts with a domain or an account of yours,
backwards, and ends with the app's name: with the GitHub account `ada`, use
`io.github.ada.Clock`. It has only letters, digits, `_` and dots, and it can never
change, so choose it with care. The second part is the name that people see.

You now have a folder, `clock`:

| File | What |
|---|---|
| `manifest.json` | What the app is called, its version, what it uses: [field by field](manifest.md) |
| `main.py` | What the app does, in Python |
| `Main.qml` | Its window |
| `icon.svg` | Its picture |
| `README.md` | Notes for you |

## 2. Try it

    cd clock
    mfruit-app try .

A window opens with a number and **Add one**. Close it, change something in
`main.py` or `Main.qml`, and try again. What goes wrong is said in the terminal.

- `main.py` has a class, `Counter`. The window reads its `count` and calls its `add`.
  Put what your app does there.
- `Main.qml` is written in [QML](https://doc.qt.io/qt-6/qmlfirststeps.html). `import
  MFruit` gives it mFruit OS's own colours, text, lists, switches and sliders, which
  follow dark mode: [what there is](../../desktop/themes/MFruit/README.md).
- Keep what the app is to remember in the folder `MFRUIT_APP_DATA`, as `Counter` does.
  Never write beside `main.py`: an update replaces that folder.

`try` keeps its data apart from that of the installed app.

For an LED and a button on the Pi's pins, look at [Hello Hardware](hello-hardware.md).

**Python packages** that mFruit OS does not have go into the app's own folder:

    python3 -m pip install --target lib requests

and, at the top of `main.py`, before the package is imported:

```python
import sys
from pathlib import Path
sys.path.insert(0, str(Path(__file__).resolve().parent / "lib"))
```

Nothing is fetched when somebody installs your app, so all it needs has to be in it.

## 3. Say what it is

Open `manifest.json` and write a `description`. Say in `permissions` what the app
uses, and in `network_ports` each port on which it accepts connections. People see
both before they install it.

**An app is not in a sandbox.** It can read and change all that the person who
opens it can, whatever its permissions say. So say all of it, and ask before the app
changes or sends something of theirs.

## 4. Build it

    mfruit-app build .

This makes `clock-1.0.mfruitapp`, after the same checks as when it is installed.
Files that start with a dot and `__pycache__` are left out. Install it, and see that
it is on the home screen:

    mfruit-app install clock-1.0.mfruitapp

## 5. Put the file on the web

Any `https://` address will do if the file stays there, unchanged. On GitHub:

1. Make a repository for your app, if it has none, and open its page.
2. Choose **Releases**, and make a new release with a tag such as `v1.0`.
3. Add `clock-1.0.mfruitapp` to its files, and publish it.
4. On the release's page, copy the address of the file itself. It ends in
   `clock-1.0.mfruitapp`.

## 6. Ask for a place in the catalogue

    mfruit-app publish clock-1.0.mfruitapp https://github.com/ada/clock/releases/download/v1.0/clock-1.0.mfruitapp

It fetches the file from there, sees that it is the one you have, and prints a link.
The link opens GitHub with one small file filled in: the address and a checksum. Send
it as a pull request. GitHub may make a copy of mFruit OS's repository for you first.

A program checks the app, and somebody looks at what it does. Once it is taken in and
the catalogue is published, anyone can install it in mFruit Store, or with
`mfruit-app install org.example.Clock`.

## A new version

Change the `version` in `manifest.json`, then do steps 4, 5 and 6 again. The link then
opens the file that is there already, and the text to put in it is printed under it.

If a new version ends with an error in its first ten seconds, the one before is used
again, with the data from before the update.

## If something goes wrong

| It says | Do |
|---|---|
| `main.py may not be run` | `chmod +x main.py` |
| `is not the same as` | Copy the address of the file, not of the page; build and upload once more |
| `is in the catalogue already` | Give the app a higher `version`, and build it again |
| `there is something called clock here already` | Use another folder, or move that one away |
| `is not for this board` | See `supported_boards` in [the manifest](manifest.md) |
