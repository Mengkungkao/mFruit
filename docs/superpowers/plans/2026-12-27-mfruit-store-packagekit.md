# mFruit Store, task 1: Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** `mfruit-store`, an app that finds, installs, updates and removes Debian and Raspberry Pi apps through PackageKit.

**Architecture:** The PackageKit transaction, its numbers and the one-window code move from Settings to `desktop/common`, where a transaction learns to wait for apt's lock. mFruit Store reads AppStream's catalogue into a list model, asks PackageKit what is installed, and has one `SoftwarePackage` for each app whose page was opened.

**Tech Stack:** C++20, Qt 6.8 (DBus, Qml, Quick, Test, QuickTest), libappstream 1.0, PackageKit 1.3.1, polkit.

**Spec:** [2026-12-27-mfruit-store-packagekit-design.md](../specs/2026-12-27-mfruit-store-packagekit-design.md)

## Global Constraints

- Versions: `mfruitos-store` 0.1, `mfruitos-settings` 0.15, `mfruitos-system` 0.6, `mfruitos-pi-dev` 0.3.
- The words "Waiting for another update to finish" and "Comes with mFruit OS", exactly.
- Only signed packages (`only-trusted`), never autoremove, never break a lock.
- No sudo and no program started by mFruit Store or Settings; debug lines in `mfruit.store`.
- `qmllint` with no warnings; no compiler warnings (`-Wall -Wextra`); lintian silent.

## Review Focus

- Cancel while it waits between two attempts, when there is no transaction to cancel: it stops, and nothing is installed later. (Task 1)
- An interrupted dpkg, or sources apt cannot read, come with the lock's error code: told at once, not waited for. (Task 1)
- The window is closed while an app installs, and opened again: the installation goes on and shows. (Task 5)
- An app that is removed or installed in a terminal while its page is open: the page follows. (Task 3)
- No catalogue yet, or no internet: the list says so, with Try Again; nothing is empty without a word. (Tasks 2 and 4)

---

### Task 1: What Settings and mFruit Store share

**Files:** Move `desktop/settings/src/{packagekit,onewindow}.{h,cpp}` to `desktop/common/`; `qml/{StackPage,NavigationBar,ProgressRow,InfoRow}.qml` to `desktop/common/qml/`. Create `desktop/common/packagelogic.{h,cpp}`, `desktop/common/tests/mocktransactions.{h,cpp}`. Modify Settings' `CMakeLists.txt`, `updatelogic.*`, `softwareupdates.*`, `main.cpp`, `tests/*`, `tests/test_settings.py`.

**Produces:**
- `packagelogic`: PackageKit's numbers; `packageName/Version/Architecture(id)`, `kindOf(info)`, `phaseOf(status)`, `sizeText(bytes)`, `firstWords(details)`; `bool lockHeld(const QString &details)`; `enum class Problem { Offline, Unreachable, Download, Lock, Space, Untrusted, NotAllowed, Conflict, Interrupted, Cancelled, Other }`, `Problem problemOf(uint code, const QString &details)`
- `PackageKitTransaction`: `setPatient(bool)`, `setInteractive(bool)`, `bool waiting() const`; `PackageKitTransaction::retryMs` (2000; tests set it)
- `OneWindow(const QString &app, const QLoggingCategory &log)`; its path is the app's

- [x] Tests in `tst_updates`: `waitsForTheLock` (UpdatePackages fails twice with `E: Could not get lock /var/lib/dpkg/lock-frontend. It is held by process 9 (apt)`, then works: state `Waiting`, no problem, `installed()` 1, three calls); `cancelledWhileItWaits` (no fourth call); `interruptedIsNotWaitedFor`; `waitsItsTurn` (status 1 for a second is `Waiting`). In `tst_updatelogic`: `lockHeld` and `problemOf` over tables
- [x] Run them: they fail; implement; every Settings test passes, `test_settings.py` too
- [x] Commit

### Task 2: The catalogue and the list

**Files:** Create `applications/mfruit-store/CMakeLists.txt`, `src/{logging,appcatalogue,applist,installedpackages}.{h,cpp}`, `tests/tst_catalogue.cpp`, `tests/tst_applist.cpp`, `tests/catalogue/` (AppStream YAML).

**Produces:**
- `struct StoreApp { QString id, package, name, summary, description, developer, desktopId; QUrl icon; QStringList keywords; }`
- `QList<StoreApp> AppCatalogue::read()`, any thread; `AppCatalogue::setFolder(QString)` for tests
- `AppList` (model): roles `appId`, `name`, `summary`, `icon`, `package`, `installed`, `section`; `query`, `count`, `total`; `setApps`, `setInstalled(QSet<QString>)`, `QVariantMap app(id)`; installed first and by name without a query; with one: name begins, a word of the name begins, name contains, keyword, summary
- `InstalledPackages`: `refresh()`, `QHash<QString, QString> versions()`, `ready()`, signal `changed()`; reads `/var/lib/dpkg/status`, again when it changes (changed while building: PackageKit answers only once a running installation is done)

- [x] Tests for each, with the exact order for `py`, `music` and an accent; run: fail; implement; pass; commit

### Task 3: One package

**Files:** Create `src/{storelogic,softwarepackage}.{h,cpp}`, `tests/mockpackages.{h,cpp}`, `tests/tst_softwarepackage.cpp`.

**Produces:** `SoftwarePackage(name, title, installed)`, QML type:
- `looking`; `state`: `Unavailable`, `Available`, `Installed`; `activity`: `None`, `Preparing`, `Waiting`, `Downloading`, `Installing`, `Removing`
- `version`, `newVersion` (an update there is), `downloadSize`, `extraCount`, `replaced`, `alsoRemoved`, `required`, `progress`, `canCancel`, `problem`
- `look()`, `install()`, `update()`, `remove()`, `cancel()`, `setInstalled(version)`; signal `changed()`
- `install`/`update` refused with a problem when it would remove a `mfruitos-` package; `remove` refused when `required`

- [x] Tests: available with size and extras; installs (flags 2, `interactive=true`); waits for a lock; cancelled while downloading; old lists refreshed and tried once more, once only; installed, update there; remove with its consequences and never `autoremove`; required; changed elsewhere; password put away says nothing; no PackageKit
- [x] Run: fail; implement; pass; commit

### Task 4: The window

**Files:** Create `src/store.{h,cpp}`, `qml/{Main,StoreView,ListPage,AppPage,AppRow,PillButton}.qml`, `tests/tst_qml.cpp`, `tests/qml/{tst_list,tst_apppage}.qml`. Move the shell's `iconprovider` and `icontile`, and Settings' swipe back, to `desktop/common`.

**Produces:** `Store` (QML element): `apps`, `loading`, `waiting`, `problem`, `busy`, `package(appId)`, `open(appId)`, `reload()`.

- [x] QML tests with keyboard and mouse: search and open a page; Install, wait, cancel; Remove asks and names what goes; Comes with mFruit OS; no catalogue; Escape goes back
- [x] Run: fail; implement; pass; `qmllint` silent; look at pictures in light and dark; commit

### Task 5: The program and its package

**Files:** Create `src/main.cpp`, `org.mfruitos.Store.{desktop,svg}`, `mfruit-store.1`, `README.md`, `packages/mfruitos-store/`, `tests/tst_program.cpp`, `tests/test_mfruit_store.py`. Modify `packages/README.md`, `applications/README.md`.

- [x] Tests: `mfruit-store vlc` opens VLC's page; a second start passes on; closed while busy it lives until done
- [x] Implement; build; commit

### Task 6: Who may, and Thonny

**Files:** Create `platform/system/org.mfruitos.packages.rules`. Modify `platform/system/CMakeLists.txt`, `packages/mfruitos-system/debian/changelog`, `packages/mfruitos-pi-dev/debian/{control,changelog}`, `build/pi-gen-stage/01-mfruitos-packages/00-packages-nr`, `tests/{test_system,test_system_dpkg,test_pi_dev,test_image_build}.py`, `docs/decisions.md`.

- [x] Test the rule in node, as the other one: only the three actions, only `sudo`, local and active; run: fails; write the rule; passes
- [x] Thonny in Recommends, and by itself in the image's list; tests; commit

### Task 7: The real PackageKit, and the Pi

**Files:** Modify `tests/session/{run,inside}.sh`, `tests/test_session_dpkg.py`. Create `tests/device/mfruit-store.sh`. Modify `docs/STATUS.md`.

- [x] Session test: VLC from the real archives with apt's lock held for 15 seconds: waiting, then installed; Open starts it; Remove; pictures
- [x] Push the branch, run CI on it, fix until it passes; STATUS with the run
- [x] Device script for the owner; commit
