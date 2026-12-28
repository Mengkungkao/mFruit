# mFruit Store: Pi-Apps plugin, plan

**Spec:** [2026-12-28-mfruit-store-pi-apps-design.md](../specs/2026-12-28-mfruit-store-pi-apps-design.md)

Tests first, one commit per task. No test runs a script of Pi-Apps' or reaches
the network: they use a small clone of the tests' own.

- [x] **0. A list that is kept.** `AppCatalogue::read()`; `tst_catalogue`.
- [x] **1. `Software`**, the base class of `SoftwarePackage`: `state`,
  `activity`, `progress`, `problem`, `install()`, `remove()`, `cancel()`.
  `AppPage` takes it. Nothing changes for the person; all tests stay green.
- [x] **2. `PiApps`**: names, first line and text of `description`,
  icon, categories, 64-bit only; without the hidden ones and those that
  Debian's catalogue has (same name or same package). `tst_piapps`.
- [x] **3. The plugin's script** and its `sudo`: the environment above, names
  of apps checked against the clone (no `/`, no leading `-`), analytics off.
  `tests/test_store_pi_apps.py` with a stand-in for `sudo` and git.
- [x] **4. The password window**: a wrong password asks again, Cancel ends the
  installation and says nothing, the password is in no log and no argument.
- [x] **5. `PiAppsSoftware`**: the script in a pty, its output, waiting for
  another installation, closing the window meanwhile, a power cut in between
  (status "installing" at the next start is a failure that can be repeated).
- [x] **6. The views**: "Pi-Apps" in the list, the warning, details, Pi-Apps
  itself as an app. `tst_list.qml`, `tst_apppage.qml`.
- [ ] **7. The package** `mfruitos-store-pi-apps`, lintian, README, decisions,
  STATUS. The session test in CI leaves the plugin out: it would fetch Pi-Apps.
- [ ] **8. On the Pi with the owner**: one app from a script and one that adds
  an archive, installed, opened and removed; time to the list; scrolling.

## Most likely to go wrong

- `sudo` asks more than once in one installation: tried first in task 3, on
  the Pi.
- A script asks a question in a window of its own (27 do): it shows over the
  desktop; checked in task 8.
- Two installations at a time, one through PackageKit: apt's lock; Pi-Apps
  waits for it by itself.
