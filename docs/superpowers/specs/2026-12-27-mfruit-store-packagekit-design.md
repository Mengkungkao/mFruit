# mFruit Store: system software through PackageKit

The mFruit Store prompt, task 1. The owner approved this design on 2026-12-27, with
no password for an administrator at the screen.

## Why

People install and remove normal Raspberry Pi and Debian software without a
terminal, in one place that later has mFruit OS's own apps too (tasks 2 to
4). Task 1 is done when mFruit Store installs and removes Thonny or VLC.

## What the person sees

```
  mFruit Store                          < mFruit Store VLC
  [ Search                 ]            ( )  VLC
                                             VideoLAN
  Installed                                  [ Open ]  [ Update ]
   (T) Thonny
       Python IDE for beginners         VLC is a free and open source ...
  More Apps
   (V) VLC                              Version            3.0.24
       The open-source player           Remove VLC
```

- **The list** has the desktop apps in Debian's own catalogue (AppStream,
  about 1,950 on the Pi), installed ones first. Typing searches names,
  keywords and summaries.
- **An app's page** has Install, or Open and, when there is a newer version,
  Update; and Remove. Before installing it says how much is downloaded and
  how many other packages come along.
- **While it works** there is a bar and what it is doing, with Cancel while
  that is possible. The page can be left and the window closed: mFruit Store
  finishes what was asked, then ends. Opened meanwhile, the same window
  comes back.
- **When something else installs** (another app of mFruit Store, Settings, apt in
  a terminal), it says "Waiting for another update to finish", with Cancel,
  for as long as it takes, and then goes on by itself. It never breaks the
  lock.
- **An installation that was interrupted** is no reason to wait: mFruit Store
  says how to finish it.
- **Removing** always asks first and names every other package that goes.
  Packages that nothing needs any more stay: mFruit Store never clears them out.
- **An app that the desktop needs** says "Comes with mFruit OS" and has no
  Remove: one whose removal takes a `mfruitos-` package with it. An
  installation or update that would do so is refused.
- At the foot of a page: "Apps are not kept apart from your files. An app can
  read and change what you can."

## Who may

An administrator at the screen installs, updates and removes signed packages
from the archives already set up without a password, as they change settings
without one. Anyone else at the screen types an administrator's password in
the desktop's prompt; putting it away changes nothing and says nothing.
Unsigned packages are never installed. The catch, which the owner accepted: a
program running as an administrator can do it too.

Found on the way: on the Pi, PackageKit's own rules want a password for
updates as well, and Settings asks PackageKit not to ask for one, so **Update
Now** in Settings is refused there. The same rule repairs it.

## Approaches

| | For | Against |
|---|---|---|
| **mFruit Store talks to PackageKit** (chosen; the prompt says so) | Debian's own service: queue, progress, signatures, polkit. Settings uses it already | It gives up on a lock after 10 seconds: mFruit Store asks again |
| `mfruitos-system` runs apt | One service for everything | A small package manager to write, which AGENTS.md rules out |
| GNOME Software | Finished | Another look, no mFruit OS apps, a large package |

## How

- **`mfruitos-store`**: `mfruit-store`, a C++ program with its QML built in
  (`applications/mfruit-store`), app ID `org.mfruitos.Store`.
- **Shared with Settings**, moved to `desktop/common`: the PackageKit
  transaction and what its numbers mean, the one-window code, the page that
  slides in and its bar.
- **Waiting**: PackageKit queues its own transactions (status `wait`). When
  something else holds apt's lock it tries for 10 seconds and fails. A
  transaction that is *patient* then starts again two seconds later, until it
  gets the lock or is cancelled. It is the lock only when the error names a
  lock file and the process that has it (or errno 11, `EAGAIN`), which no
  language translates; PackageKit uses the same error code for other
  failures, such as an interrupted dpkg.
  Settings' Software Update is patient too.
- **The rule** is in `mfruitos-system`, beside the one for settings:
  `package-install`, `system-update` and `package-remove`, for members of
  `sudo` who are local and active.
- **What an action does** comes from PackageKit's simulation of it, done when
  the page opens.
- **What is installed** comes from dpkg's own file, `/var/lib/dpkg/status`, read
  again when it changes: PackageKit answers questions only once a running
  installation is done, and does not tell at once what apt did in a terminal.
- **The catalogue** is read with libappstream, off the main thread. It comes
  with apt's lists, and so do the icons (`apt-config-icons`); when either is
  missing mFruit Store has PackageKit get the lists.
- **A download that fails** because the lists are old: mFruit Store gets the
  lists and tries once more.
- **Open** asks `mfruitos-core` to start the app.
- **Thonny** becomes a recommendation of `mfruitos-pi-dev`, so that removing
  it leaves GPIO Zero and Picamera2. The image lists it by itself.

## Left out

- Featured, Categories, Updates and screenshots: task 4.
- mFruit OS's own app format, and the old app manager: tasks 2 and 3.
- `mfruitos-desktop` does not bring mFruit Store yet, as it did not bring
  Settings while that was being built.

## Tests

C++ and QML tests against a stand-in for PackageKit. In CI, on Raspberry Pi OS
Lite with the real PackageKit and apt: install VLC while the test holds apt's
lock, see it wait, let go, open it, remove it. On the Pi with the owner:
`tests/device/mfruit-store.sh`.
