# mfruit-store

mFruit Store: people find, install, open, update and remove apps in it
without a terminal. It is a C++ program (`src/`); its views are QML (`qml/`),
in the module `MFruit.Store`, which the build links into it, drawn with the
[MFruit module](../../desktop/themes/MFruit/README.md).

```sh
mfruit-store                 # the list
mfruit-store vlc             # an app, by its package, desktop file or ID
mfruit-store music player    # a search
```

## What it does

- **The window** has what there is room for: a sidebar with the search field
  when it is wide, a rail of icons when it is not, tabs along the bottom when
  it is narrow, and one to four columns of apps.
- **Discover** comes first: large cards and rows of apps that somebody chose,
  in `discover.json` (below). See All opens a row's category.
- **The list** has the desktop apps in the catalogue (AppStream) of the
  archives this computer gets its software from, about 1,950 with Debian's and
  Raspberry Pi's. When the catalogue or its icons are not there, mFruit Store
  has PackageKit get apt's lists, which bring both.
- **Categories** has a tile for all of them and for each category, and
  **Installed** those that are on this computer. An app's button in a list
  gets, opens or updates it, and shows how far that is.
- **Search**, as you type, in names, keywords and summaries, those whose
  names begin with it first. It ignores case and accents. Down and Up move through the list, Return opens
  an app, Escape clears the field.
- **An app's page** has Install, or Open and, when there is a newer version,
  Update; and Remove. It says which version there is, how much is downloaded
  or, once it is installed, what its package takes on the disk, and how many
  packages come along; and it shows the app's screenshots, when there are any
  (below). Escape, Alt+Left, the back button, the mouse's back button and a
  swipe from the left edge go back to the list; what was begun goes on.
- **Updates** lists the apps with a newer version, each with Update, and below
  them those of mFruit OS and the system. Update All installs everything, and
  asks first when something would be removed. It says how far that is, Stop
  ends it while it downloads, and an update that waits for a restart has a
  button for it. It is the same code as Software Update in Settings, and
  either says so when the other's updates wait for a restart. How many there
  are is on its button in the sidebar soon after the start, by the lists that
  are here; the page says it once it has got new lists and looked again. What
  the archives have in an older version only is no update. Pi-Apps has no
  updates to list: the page says so.
- **Waiting**: only one program can install at a time. While another one does,
  the page says "Waiting for another update to finish", with Cancel, for as
  long as it takes, and then goes on by itself. mFruit Store never breaks or
  forces apt's lock. PackageKit runs one installation after another by itself;
  when something else has the lock, such as apt in a terminal, it gives up
  after ten seconds, and mFruit Store asks again.
- **An installation that was interrupted**, by a power cut for one, is no reason
  to wait: the page says how to finish it.
- **Removing** asks first and names every other package that goes. Packages
  that nothing needs any more stay. An app whose removal would take an
  `mfruitos-` package with it says "Comes with mFruit OS" and has no Remove; an
  installation or update that would do so is refused.
- **Pi-Apps**: with its plugin (`pi-apps/`, the package
  `mfruitos-store-pi-apps`, which "Pi-Apps" in the list installs) the apps of
  [Pi-Apps](https://github.com/Botspot/pi-apps) are in the list and the search
  too, with "Pi-Apps" beside them. Those that Debian's catalogue has are left
  out, and those that would change the system (`pi-apps/hidden`). Installing
  one runs Pi-Apps' own script for it; Show Details has what that says.
- **mFruit's own apps**: with `mfruit-app` ([platform/apps](../../platform/apps/README.md))
  the apps in mFruit OS's own format are in the list too, from its signed
  catalogue. Those that mFruit makes, whose IDs begin with `org.mfruitos.`, have
  the category **mFruit**, the first. An app's page says what the app uses,
  as its manifest does; a button in a list installs only those by mFruit,
  anyone else's has its page opened first. They are the person's own: no
  password, and Update All takes them along. After an update the version before
  is kept, and the page has **Go Back to Version 1.0**, which asks first. What
  the app saved stays as it is; the newer version is then an update again.
- **Closed while it works**, the program goes on without a window until that is
  done, and then ends. Opened again meanwhile, the same window comes back.
- **One window**: started again, mFruit Store comes forward, at the app that was
  asked for ([OneWindow](../../desktop/common/onewindow.h)).

## Who may, and what mFruit Store is not

mFruit Store runs as the person who opened it. It asks polkit before it has
PackageKit do something, and PackageKit then asks polkit itself: with
`mfruitos-system`'s rule an administrator at the screen needs no password;
anyone else types an administrator's in the desktop's prompt, once for both.
PackageKit has nobody asked, as only root may tell it to
([why](../../platform/system/mfruitos-packagekit.conf)). Away from the screen,
as over SSH, polkit forgets the password at once, so PackageKit refuses there.
A program that runs as an administrator can install and remove signed packages
too.

Only packages signed by the archives already set up are installed, and apps in
mFruit OS's own format that its signed catalogue names. That is all
mFruit Store checks: **apps are not kept apart from a person's files**. An app
runs as the person who starts it, and can read and change what they can. Each
app's page says so.

The apps of Pi-Apps are the exception. Their scripts run commands as root, and
mFruit OS does not check them: the page says so before Install. The scripts call
`sudo`, for which the plugin's window asks for the password, each time that
something is installed or removed. mFruit Store never sees it.

## Where the screenshots come from

From Debian's web site, https://appstream.debian.org, and only when an app's
page is opened. That server then knows which app this computer's address
looked at; nothing else is sent. The list, Discover and the search ask nobody.

The catalogue has the pictures' addresses, but as they were when it was made,
and the server moves them: in December 2026 none of the addresses in Trixie's
catalogue led anywhere. So mFruit Store (`src/pictures.*`) asks the server for:

1. its index, `data/trixie/main/CID-Index-arm64.json.gz` (90 kB), with the folder
   that each app has now: once a day at most;
2. that folder's `screenshots/`, as the web server lists it, for the names and
   sizes of up to ten pictures;
3. the pictures that are seen, in the smallest size that is large enough, then
   the next one.

What came is kept in `~/.cache/mfruit-store`, 50 MB of pictures at most, and is
shown without the internet too. While the server is asked, the page keeps room
for the pictures; when it has none, or does not answer, that goes, and the log
says why: `QT_LOGGING_RULES="mfruit.store.debug=true"`. Some apps have none
because they are only there in a format that Qt does not read (JPEG XL). The
apps of Pi-Apps have none.

## What Discover shows

`discover.json`, installed as `/usr/share/mfruit-store/discover.json`:

```json
{ "cards": [{ "app": "org.kde.krita", "heading": "Paint Something",
              "text": "Brushes for every idea, and room to draw it.", "color": "purple" }],
  "rows": [{ "title": "Start Coding", "category": "coding",
             "apps": ["geany.desktop", "sonic-pi.desktop"] }] }
```

- `app` and `apps` are AppStream IDs, packages or desktop files, as on the
  command line. One that is in no archive is left out, and the log says so:
  `discover: 3 cards, 6 rows, not there: none`. The session test looks at that
  line with Debian's own catalogue.
- `color` is one of the hues in `qml/DiscoverPage.qml`; `category` one of those in
  `src/appcatalogue.cpp`.
- Three cards and eight apps in a row fill a wide window.
- Leave out what a Raspberry Pi 4 cannot run well. Blender and OBS Studio are
  not there because they need a newer OpenGL than it has.
- Without the file mFruit Store opens with all apps.

## Files

| File | What |
|---|---|
| `src/main.cpp` | The program: the command line, the one window, going on while it works |
| `src/store.*` | `Store`: the apps and their packages, getting the lists, opening an app through `mfruitos-core` |
| `src/appcatalogue.*` | The catalogue, read with libappstream; the list made from it is kept in `~/.cache/mfruit-store/catalogue` while the catalogue is the same |
| `src/applist.*` | `AppList`, a list model: all apps, a category, those installed or those with an update, and the search |
| `src/discover.*`, `discover.json` | `Discover`: the cards and rows of the first page, and the apps for them |
| `src/pictures.*` | `AppPictures`, an app's screenshots: where the server has them now, getting and keeping them |
| `src/fileicons.*` | The icons from the archives and Pi-Apps, read, drawn and given their round corners on another thread |
| `src/wheel.*` | How far one click of the mouse's wheel scrolls |
| `src/installedpackages.*` | Which packages are installed and what they take, from dpkg's own file, which is read again when it changes. PackageKit would answer only once a running installation is done |
| `src/softwarepackage.*` | `SoftwarePackage`: one package, what installing, updating or removing it does, and doing it |
| `src/storelogic.*` | What mFruit Store decides without PackageKit: whether an app is needed, what to say of an error |
| `src/software.h` | `Software`, what an app's page works with: a `SoftwarePackage`, a `PiAppsSoftware` or an `MFruitAppSoftware` |
| `src/piapps.*` | The apps of Pi-Apps, read from the person's copy of it in `~/.local/share/mfruit-store/pi-apps` |
| `src/piappssoftware.*` | `PiAppsSoftware`: installing and removing one of them, with the plugin's script |
| `src/mfruitapps.*` | The apps in mFruit OS's own format, as `mfruit-app available --json` lists them: what is here at once, then what is new on the web |
| `src/mfruitappsoftware.*` | `MFruitAppSoftware`: installing, updating, going back and removing one of them, with `mfruit-app` |
| `pi-apps/pi-apps` | The plugin's script: fetches Pi-Apps, installs and removes, one at a time |
| `pi-apps/bin/sudo`, `pi-apps/ask` | `sudo` as Pi-Apps' scripts find it, which asks in a window |
| `pi-apps/main.cpp`, `passwordwindow.*`, `Password*.qml` | That window, `mfruit-store-password`: the shell's password box (`PasswordPanel.qml` is a link to it) over the whole screen, or in a plain window where there is no labwc |
| `pi-apps/hidden` | Apps that are not shown, and why |
| `src/logging.*` | The log's category |
| `../../desktop/common/packagekit.*`, `packagelogic.*` | One question to PackageKit or one installation, which waits while something else has apt's lock; what PackageKit's numbers and errors mean. Shared with Settings, as are the next three rows |
| `../../desktop/common/softwareupdates.*`, `updatelogic.*` | `SoftwareUpdates`: every update there is, and installing them all |
| `../../desktop/common/onewindow.*`, `searchtext.*` | One window; how a search reads what was typed |
| `../../desktop/common/qml/` | The pages that slide in, their bar and rows |
| `../../desktop/common/iconprovider.*`, `icontile.*`, `desktoplook.*` | Apps' icons as the shell shows them; light or dark and the accent. Shared with the shell |
| `qml/Main.qml` | The window |
| `qml/StoreView.qml` | Everything in it, laid out by its width: where to go, a list, the app's page over it, the keys |
| `qml/Navigation.qml`, `qml/NavButton.qml` | The sidebar, the rail or the tabs |
| `qml/DiscoverPage.qml`, `qml/DiscoverCard.qml`, `qml/DiscoverSection.qml` | Discover, a card and a row of apps in it |
| `qml/CategoriesPage.qml` | The categories |
| `qml/AppCell.qml`, `qml/RowButton.qml` | What an app's button in a list does, and the button |
| `qml/ListPage.qml`, `qml/AppRow.qml` | A list with the search, in columns, and an app in it |
| `qml/UpdatesHeader.qml`, `qml/UpdatesFooter.qml` | Above and below the apps on the Updates page: Update All, how far it is, the restart; and the rest of the updates |
| `qml/AppPage.qml`, `qml/PillButton.qml` | An app's page, and its buttons |
| `qml/Facts.qml`, `qml/Screenshots.qml` | On it: the version, the size and the category; the pictures |
| `org.mfruitos.Store.desktop`, `org.mfruitos.Store.svg` | The desktop file and the icon |
| `mfruit-store.1` | The manual page |
| `tests/tst_catalogue.cpp` | The catalogue in `tests/catalogue`, and what dpkg says is installed |
| `tests/tst_applist.cpp` | The list and its search |
| `tests/tst_discover.cpp` | What Discover makes of a file, `tests/discover.json` |
| `tests/tst_icons.cpp` | The icons for the lists, square or a squircle already |
| `tests/tst_pictures.cpp` | Finding an app's pictures and keeping them, with a stand-in for the internet (`tests/testpictures.*`) and a small web server |
| `tests/tst_piapps.cpp`, `tests/tst_password.cpp` | The apps of Pi-Apps, with a stand-in for the plugin's script (`tests/testpiapps.*`), and the password window |
| `tests/tst_mfruitapps.cpp` | The apps in mFruit OS's own format, with a stand-in for `mfruit-app` (`tests/testmfruitapps.*`) |
| `tests/tst_softwarepackage.cpp` | Installing, updating, removing, waiting and what goes wrong, against `tests/mockpackages.*`, a stand-in for PackageKit that installs nothing |
| `tests/tst_program.cpp` | The program itself, started, closed and started again: `src/main.cpp` with `tests/testprogram.cpp` |
| `tests/tst_qml.cpp`, `tests/qml/tst_*.qml` | The window with the keyboard and the mouse, off screen, against the same stand-in |

The window's Wayland app ID is `org.mfruitos.Store`, the desktop file's name,
so the dock matches its window to its icon.

## Build and test

It needs Qt 6.8 (as Debian Trixie ships it), GLib, libappstream and, for the
QML tests and `qmllint`, the folder that holds the MFruit module. The tests of
PackageKit need `dbus-daemon` and skip without it; no test reaches the
internet or the computer's own buses, packages or settings.

```sh
cmake -S applications/mfruit-store -B build/store -DMFRUITOS_QML_IMPORT_PATH=$PWD/desktop/themes
cmake --build build/store && ctest --test-dir build/store
```

`QT_LOGGING_RULES="mfruit.store.debug=true;mfruit.packagekit.debug=true"` logs
each app shown, what is done to its package and what PackageKit answers.
