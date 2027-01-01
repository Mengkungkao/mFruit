# Tools for app authors: design

The App Store prompt's task 5. Approved by the owner on 2027-01-01.

**Done when:** someone following only the docs ships an app to the catalogue.

## Who it is for

Someone who knows a little Python, has a Raspberry Pi with mFruit OS and a GitHub
account, and has never seen this repository. Everything is done on the Pi.

## What they do

    mfruit-app new org.example.Clock "Clock"   a folder with a small app that works
    cd clock
    mfruit-app try .                           starts it, without installing it
    mfruit-app build .                         clock-1.0.mfruitapp, checked
    (they put the file on the web, such as on a GitHub release)
    mfruit-app publish clock-1.0.mfruitapp https://...

`publish` fetches the file from that address, compares it with theirs, and prints
a link. It opens GitHub's page for a new file in `catalogue/` with the name and
the text filled in, where they press a button to send a pull request. No password
or token of theirs is asked for or kept, and no other program is needed.

## Approaches

**The app's window**

1. **Python with Qt Quick (PySide6), from Debian** (proposed). The window is
   written in QML with the MFruit module, so an author's app looks like the
   system's own. Python does the work.
2. Tk, which is there already: nothing to install, but the windows look
   decades old and do not follow dark mode.
3. GTK 4: looks like GNOME, not like mFruit OS.

**The tool**

1. **More commands in `mfruit-app`** (proposed). `build` uses the same checks as
   `install`, so what builds also installs.
2. A program of its own in Python: a second set of rules to keep the same.

**Publishing**

1. **A link that fills in GitHub's page** (proposed).
2. The `gh` program: not installed, and it keeps a token that can change all the
   person's repositories.

## The parts

- `platform/sdk/template/`: the app that `new` copies: `manifest.json`, `main.py`,
  `Main.qml`, `icon.svg`, `README.md`.
- Taken out on 2027-01-01 at the owner's word, for the sake of the HAT on their Pi:
  `platform/sdk/hello-hardware/`, the GPIO sample: an LED on a pin that is
  switched, dimmed and blinked, and a button that is read, with GPIO Zero. It says
  so when another program has the pin, and lets go of its pins when it is closed.
- `new`, `try`, `build`, `publish` in `mfruit-app`. `build` leaves out `.git`,
  `__pycache__` and files that start with a dot, and makes the same file from the
  same folder each time. Without a fit for this computer it still builds.
- `docs/apps/`: a guide from nothing to the catalogue, the manifest field by
  field, and the sample explained.
- `mfruitos-apps` depends on PySide6's Qt Quick and brings the template and the
  sample.

## What stays true

- Apps are not in a sandbox; the guide says so to authors and users.
- `new` never writes into a folder that has something in it.
- Packages from pip are put in the app's own folder by its author. Nothing is
  fetched while an app is installed.

## Order

The code begins once pull request #100 is merged, which changes the same files.

## Checking it

Tests go from `new` to an app installed from a test catalogue. Then the owner
follows only the guide on the Pi and ships an app.
