# Settings: the Software Update page

Prompt 06, task 4, eighth page. On 2026-12-26 the owner asked for the rest of
Prompt 06 to be finished without waiting for a word on each page, so the
choices below are the builder's, to be corrected by the owner.

## Why

Updates for mFruit OS, Raspberry Pi OS, Debian and the apps from their
archives, without a terminal, and without a surprise: what is installed, what
is removed, how much is downloaded and when to restart are on the page.

## What the person sees

```
  13 Updates Available       184 MB to download
  Update Now

To Be Installed
  mfruitos-shell             0.20 · the desktop of mFruit OS
  chromium                   143.0.7499.40-1 · web browser
  ...
  Show All 13                                                   >
To Be Removed
  libold1
-------------------------------------------------------------------------
  Restart Now    The updates take effect when the computer restarts.
```

- Opening the page looks for updates. Opened again within ten minutes it
  shows what it found; **Check for Updates** looks again.
- **Update Now** installs everything in the list. If something has to be
  removed for it, the page asks first, by name.
- While it works, a bar shows how far the download and then the installation
  are. **Stop** is there during the download only. The page says to leave the
  computer switched on.
- It goes on when the page is left or Settings is closed; opened again,
  Settings picks it up.
- After an update of the kernel, the firmware, systemd, labwc or the desktop
  itself, the bar at the bottom offers **Restart Now**.
- The list of pages shows how many updates the daily check found.
- What goes wrong is said in plain words: no connection, another program
  installing, no space, packages that are not signed, and how to finish an
  installation that a power cut interrupted.

## How

| | For | Against |
|---|---|---|
| **PackageKit** (chosen) | Debian's own service for this, with an apt backend; Raspberry Pi OS's updater uses it. Progress, stopping, signatures and polkit are there | One more package (`packagekit`) |
| `mfruitos-system` running `apt-get full-upgrade` | Nothing more to install | Progress, locks, errors and signatures would be ours to write: a small package manager, which AGENTS.md rules out |

- `SoftwareUpdates` asks PackageKit for the lists (`RefreshCache`), the
  updates (`GetUpdates`), then for a simulated installation
  (`UpdatePackages`, simulate), so the page shows exactly what **Update Now**
  does. It installs with "only trusted": nothing unsigned.
- An administrator at the screen installs updates from the archives already
  set up with no password; someone logged in over SSH may not. (Corrected on
  2026-12-27: PackageKit's own polkit rules, which this trusted to do so, ask
  for a password; the rule in `mfruitos-system` 0.6 does not.)
- A configuration file that was changed on this computer is kept.
- PackageKit says that a restart is needed only when `/run/reboot-required`
  was made, which Debian's kernel packages do not do by themselves. So
  Settings has a short list of packages that want one, and leaves itself a note in the
  person's runtime directory until the restart.
- PackageKit holds off a shutdown while it installs.

## Left out

- **Automatic Updates**, which the placeholder listed. The daily check of
  `mfruitos-update` only counts: "updates stay the user's to make". A Pi that
  is switched off at the wall in the middle of an unattended installation may
  not start again.
- Choosing single updates, changelogs, and adding or removing sources.
- Moving to a new release of mFruit OS: "APT only, until 1.0".

## Tests

`updatelogic` alone; `SoftwareUpdates` and the page against a stand-in for
PackageKit on a private bus. In CI the page finds and installs a real update
with the real PackageKit and apt, from a small archive of the test's own.
Only a Pi can show real updates from the real archives, and the restart:
`tests/device/software-update.sh`.
