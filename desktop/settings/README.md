# mfruit-settings

The mFruit OS Settings app, in the manner of a phone's: a list of pages in
groups, with a search field above it, and pages that slide in from the
right. It is a C++ program (`src/`); its views are QML (`qml/`), in the
module `MFruit.Settings`, which the build links into it, drawn with the
[MFruit module](../themes/MFruit/README.md).

```sh
mfruit-settings                    # the list
mfruit-settings raspberry-pi       # a page
mfruit-settings raspberry-pi/i2c   # a page, at one of its settings
mfruit-settings --list             # what can be opened (no screen needed)
```

## What it does

- **The list**: a large title, the search field, and the pages in four
  groups, each with its icon, a glyph on a squircle of its colour: Wi-Fi and
  Bluetooth; Sound, Display and Appearance; Date & Time and Raspberry Pi;
  Software Update and About. Scrolled, the title moves into the bar.
- **Pages** slide in from the right over the list, which moves a third of
  the way left and dims under them, as on a phone. The back button (with the
  name of the page it goes back to), Escape, Alt+Left, the Back key, the
  mouse's back button and, on a touch screen, a swipe from the left edge
  slide the page out again; a short, slow swipe springs back. The keyboard
  comes back to the row that opened it. Under Reduce Motion pages fade in
  and out instead.
- **Search**, as you type: pages, and the settings on them with their
  page's name under them. It ignores case and accents and reads "Wi-Fi",
  "wi fi" and "wifi" alike; every word typed must begin a word of the name
  or of a keyword ("hostname" finds Name on About; "tempe", Temperature),
  or, from three letters, be inside one. A name that begins with what was
  typed comes first. Down and Up move through what was found, Return opens
  it (Return in the field opens the first), Escape clears the field.
  Ctrl+F goes back to the list and the field from anywhere. With nothing
  found, it says so.
- **A page opened at a setting**, from search or the command line, scrolls
  to it and lights it up for a moment; opening the page on top at another
  setting lights that one up instead of opening it again.

In this version the pages are **placeholders**: each shows its icon, name
and what it is for, and lists the settings it will hold, marked "Not yet".
The settings themselves come one or two pages at a time (Prompt 06, task 4),
through `org.mfruitos.Core1` and `org.mfruitos.System1`
([platform/](../../platform/README.md)).

## Files

| File | What |
|---|---|
| `pages.json` | The pages, in their groups, and the settings on each: IDs, names, glyphs, colours, summaries and the keywords search uses |
| `src/main.cpp` | The program: its command line, the window |
| `src/catalog.*` | `Catalog`: reads and checks `pages.json` |
| `src/search.*` | `SettingsSearch` (a list model) and the matching and ranking |
| `src/navigator.*` | `Navigator`: which pages are open, the last on top; the view follows its signals |
| `src/logging.*` | The log category `mfruit.settings` |
| `qml/Main.qml` | The window |
| `qml/SettingsView.qml` | Everything in it: the stack of pages, the keys |
| `qml/StackPage.qml` | A page of the stack: its slide, the dimming under the page above, the fade under Reduce Motion |
| `qml/NavigationBar.qml` | The bar with the back button and the title |
| `qml/RootPage.qml` | The list and search |
| `qml/DetailPage.qml` | A page (a placeholder for now); the swipe back |
| `org.mfruitos.Settings.desktop`, `org.mfruitos.Settings.svg` | The desktop file and the icon |
| `mfruit-settings.1` | The manual page |
| `tests/tst_settings.cpp` | Unit tests (Qt Test): the catalog, search, the navigator |
| `tests/qml/tst_settings.qml` | The window with the mouse, the keyboard and a finger (Qt Quick Test, off screen) |

The window's Wayland app ID is `org.mfruitos.Settings`, the desktop file's
name, so the dock matches its window to its icon.

## Build and test

It needs Qt 6.8 (as Debian Trixie ships it) and, for the QML tests and
`qmllint`, the folder that holds the MFruit module:

```sh
cmake -S desktop/settings -B build/settings -DMFRUITOS_QML_IMPORT_PATH=$PWD/desktop/themes
cmake --build build/settings && ctest --test-dir build/settings
```

`QT_LOGGING_RULES=mfruit.settings.debug=true` logs each page shown and each
search with what it found, as the session test reads them.
