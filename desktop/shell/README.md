# mfruit-shell

The parts of the mFruit OS desktop that are not apps, in QML with the
[MFruit module](../themes/MFruit/README.md). Each screen gets:

- **the background**: the wallpaper, under every app, and on the first
  screen the **home screen** (below);
- **the status bar** along the top, as a Mac's menu bar: the name of the
  app in front on that screen on the left, after its window's buttons while
  the window is in full screen; on the right Search,
  Wi-Fi with its signal (or a wired network), Bluetooth, the volume, an
  orange bolt when the power supply cannot keep up (low voltage), the
  battery if there is one, a Control Centre button, the date and time, and in
  the corner the on-screen keyboard, whose button goes to the screen's very
  edges. On a built-in screen, which is for fingers, the bar is taller.
  Wi-Fi, Bluetooth, Sound and Battery open small menus under their icons
  (below);
- **the dock** along the bottom: a frosted shelf with the pinned apps,
  then, past a thin divider, the other apps that have windows open, with a
  dot under each app that runs. Under the pointer the icons grow, the
  nearest most, and the app's name shows above its icon; an app that is
  starting bounces until its window shows (under Reduce Motion its dot
  pulses instead); when an app comes or goes, the icons slide to their new
  places and the shelf to its new width. A tap starts the app, or brings its window forward (the
  next one, if it has several). Its icons are as big as the home screen's
  (`sizes.js`): 56 pixels on a 1080-line screen, from 40 to 72 on others,
  and smaller when more apps are open than fit across the screen. The dock sits on the desktop, under the apps'
  windows, and reserves no room: maximised apps reach the bottom of the
  screen, over it. Where windows leave it room it shows; where one covers
  it, the pointer at the screen's bottom edge under it, or on the dock where
  the windows leave it, brings it forward over them, in its place, and it
  goes back a moment after the pointer leaves. Over a maximised window it
  slides up from below the edge and back down. A finger at the edge does
  the same, and it stays a while after the last touch. Under Reduce Motion
  it fades in and out where it is. A right click on an app, or holding it,
  opens its menu ([below](#the-docks-menu)).

and the main screen gets, over everything:

- **search**, when the Super key is pressed and released on its own;
- **the app switcher**, on Alt+Tab or Super+Tab: the open windows as cards;
- **Control Centre**, from the status bar's Control Centre button or Super+S: Wi-Fi,
  Bluetooth, Dark Mode, Do Not Disturb, the screen's brightness (when it has
  a backlight), the volume, how several screens work together, and Log Out,
  Restart and Shut Down;
- **notifications**: the shell is the session's notification server, and
  shows them as banners at the top right, under the status bar, and in
  **Notification Centre**, a panel at the right edge, from the status bar's date and time or Super+N;
- **the button of a HAT** that has one (the Whisplay HAT Plus): a press locks
  and turns the screen off, and holding it shows Log Out, Restart and Shut Down;
- **the password prompt**, when an app asks for something that needs an
  administrator's password;
- **Unlock Saved Passwords**, when an app wants a saved password and they are
  locked: with the passcode or the password.

| File | What |
|---|---|
| `Main.qml` | For every screen (`Application.screens`), the background, the status bar and its menus, and the dock, kept by the screen's name, made when a screen comes and taken down at once when it goes (below); on the main one search, the switcher, Control Centre, Notification Centre and the banners; one menu, folder or panel open at a time; the clock (`WallClock` in `desktop/common`, shared with Settings), which wakes once a minute and when the time or the time zone is changed; Dark Mode and the accent colour for the shell's own theme |
| `ScreensChoices.qml`, `ScreensPicture.qml`, `ScreensQuestion.qml` | How several screens work together: Control Centre's pictures to choose from; one such picture (a link to `desktop/common/qml`, shared with Settings); and the question afterwards, in a window of its own |
| `PowerScreen.qml`, `PowerChoices.qml`, `PowerQuestion.qml` | What holding the HAT's button shows: its window on each screen; the dimmed screen with the three buttons; and the question before each, which Control Centre asks too |
| `MirrorRoom.qml` | On a screen that shows the same as the main one, the status bar's room, with nothing in it |
| `ShellWindow.qml` | A window that is a layer-shell surface: the `org.kde.layershell` attached properties (LayerShellQt) in one place |
| `Background.qml`, `Wallpaper.qml` | The background window, and the wallpaper it draws: the picture chosen in Settings, or a gradient from the theme's background into its accent |
| `StatusBar.qml`, `StatusBarContent.qml`, `StatusButton.qml`, `WindowButtons.qml` | The status bar: its window, which reads the shell's sources; what it shows, laid out for the screen's size (`sizes.js`); one of its buttons, lit under the pointer and while what it opens is open; the buttons of a window in full screen |
| `StatusMenu.qml`, `StatusMenuPanel.qml` | A status bar menu's window, and the card it shows under the icon: Wi-Fi, Bluetooth, Sound or Battery |
| `Dock.qml`, `DockFront.qml`, `DockShelf.qml`, `DockSlot.qml` | The dock: its layer-shell window on the desktop, under the apps; the one in front, over them, which shows only when brought forward; the shelf, which grows the icons under the pointer, shows the app's name, and in front comes forward and goes back; one app in it, with its dot and its bounce |
| `DockDrag.qml` | The app that is dragged from the dock, over everything, and where it lands |
| `HomeDrag.qml` | The app that is dragged from the home screen, in front of the dock |
| `DockMenu.qml`, `DockMenuPanel.qml` | An app's menu, from the dock or the home screen: its window, and the card with what can be chosen |
| `Entrance.qml` | How a screen's desktop comes in as one when the shell starts ("The first picture") |
| `HomeScreen.qml`, `HomeCell.qml`, `HomeLabel.qml`, `FolderIcon.qml`, `FolderView.qml` | The home screen: its pages, an app or folder on a page, the name under one, a folder's icon, and an open folder |
| `HomeFolder.qml` | The window an open folder shows in, in front of the apps |
| `sizes.js` | Sizes the surfaces share: an app's icon, the same on the home screen and in the dock; the status bar's height, text and icons |
| `Search.qml`, `SearchPanel.qml` | The search window, and the field and results it shows |
| `Switcher.qml`, `SwitcherPanel.qml` | The app switcher's window, and its cards |
| `ControlCentre.qml`, `ControlCentrePanel.qml` | Control Centre's window, and its card with the pages |
| `CentreButton.qml`, `CentreLevel.qml`, `CentreSurface.qml`, `CentreIcon.qml` | What the card is made of: a button, also for a value kept elsewhere (NetworkManager, BlueZ, GSettings); a level; the surface under them; and an icon, the theme's or one drawn here |
| `SoundList.qml` | The outputs or the microphones to choose from, in Control Centre and in the status bar's Sound menu |
| `Banners.qml`, `BannerStack.qml`, `BannerCard.qml` | The banners' window; the banners in it, which slide in and out and wait for the pointer; and a notification as a card (in Notification Centre too) |
| `NotificationCentre.qml`, `NotificationList.qml` | Notification Centre's window, which slides in from the right edge, and its list, grouped by app |
| `PasswordPrompt.qml`, `PasswordPanel.qml` | The password prompt's window, and the box on it |
| `KeyringScreen.qml`, `KeyringPanel.qml` | Unlock Saved Passwords: its window, and what is on it |
| `PasswordField.qml`, `LinkButton.qml` | Links to the login screen's, in `desktop/common/qml/login` |
| `ShellBackdrop.qml` | The wallpaper, blurred once, for the materials of the bar, the dock and the panels |
| `src/` | The `MFruit.Shell` QML module, in C++ (below); `inputregion.*` (`InputRegion`) sets where a window takes the pointer |
| `protocols/` | `wlr-foreign-toplevel-management-unstable-v1.xml`, from [wlr-protocols](https://gitlab.freedesktop.org/wlroots/wlr-protocols), under its own licence (HPND-sell-variant) |
| `tests/tst_apps.cpp` | The C++ test: desktop files, `Exec` lines, how windows find their app |
| `tests/tst_home.cpp` | The C++ test of the home screen's layout (pages, folders, the saved file) and of search's matching |
| `tests/tst_windows.cpp` | The C++ test of which window is in front on a screen, what shows on each, and of the apps left in full screen |
| `tests/tst_appunits.cpp` | The C++ test of which systemd units are an app's, and of ending them, with a stand-in for systemd |
| `tests/tst_notifications.cpp` | The C++ test of the notification server: what it says it takes, banner times, replacing, closing and the reasons, actions, Do Not Disturb, pictures (off the bus: the session test sends from `notify-send`) |
| `tests/tst_controls.cpp` | The C++ test of what Control Centre changes: Dark Mode in GSettings and labwc's `rc.xml`, the backlight it picks and the brightness it asks logind for, the switcher's order of windows; and of the on-screen keyboard: when it opens by itself, and which devices count as keyboards |
| `tests/tst_screensound.cpp` | The C++ test of when a screen's sound on HDMI is brought back, and when it is left alone, with stand-ins for the ports and for systemd |
| `tests/tst_volume.cpp` | The C++ test of choosing the output and the microphone, against a PulseAudio of its own; what `Volume` shares with Settings has its tests there |
| `tests/tst_hatbutton.cpp` | The C++ test of what is a click and what is holding the HAT's button, with a pipe in its place |
| `tests/tst_startupapps.cpp` | The C++ test of the apps that open at login, with files and scripts of its own |
| `tests/tst_securitywarnings.cpp` | The C++ test of the security warnings as notifications, with a stand-in for `mfruitos-light` |
| `tests/tst_speakersound.cpp` | The C++ test of when a Bluetooth speaker's sound is connected, and when it is left alone, with a stand-in for BlueZ |
| `tests/tst_password.cpp` | The C++ test of the password prompt: whose password, wrong and right ones, several requests at once, and polkit's agent called as polkit's library calls it, with a stand-in for its helper |
| `tests/tst_keyring.cpp` | The C++ test of Unlock Saved Passwords: asked by a program with GNOME's library, and by the real `gnome-keyring` in a home of the test's own; the key for a passcode, from a stand-in for `mfruitos-system` |
| `tests/tst_qml.cpp`, `tests/qml/` | Qt Quick Test: the home screen, search, the switcher, Control Centre, Notification Centre and the password prompt, driven with taps, drags, the wheel and keys |
| `shell.conf` | The dock's pinned apps, installed as `/etc/xdg/mfruitos/shell.conf` |
| `home.json` | The home screen's starting folders, installed as `/etc/xdg/mfruitos/home.json` |
| `mfruit-shell` | The launcher: Qt's `qml` tool on Wayland |
| `systemd/mfruit-shell.service` | The systemd user service; `mfruitos-session.target` wants it |
| `CMakeLists.txt` | Builds the module and the test, installs everything, and lints the QML |

## Layer-shell surfaces

All of them are layer-shell surfaces, never app windows: a shell drawn as
normal windows would end up under apps and in Alt+Tab.

| Surface (scope) | Layer | Anchored to | Exclusive zone |
|---|---|---|---|
| `mfruit-shell-background` | background | every edge | none (-1): it goes under the others |
| `mfruit-shell-status-bar` | top | top, left, right | its height |
| `mfruit-shell-dock` | bottom | bottom (centred) | 0: it reserves nothing, and apps' windows go over it |
| `mfruit-shell-dock-front` | top | bottom (centred) | 0: over the apps, only when brought forward |
| `mfruit-shell-folder` | top | every edge | 0: clear of the status bar and the on-screen keyboard; only while a folder is open, or fades away |
| `mfruit-shell-keyboard-hide` | top | bottom, right | 0: so it stands on the on-screen keyboard; only while that shows |
| `mfruit-shell-menu` | overlay | every edge | none (-1); only while a status bar menu is open; one per screen |
| `mfruit-shell-search` | overlay | every edge | none (-1); only while search is open |
| `mfruit-shell-switcher` | overlay | every edge | none (-1); only while the switcher is open |
| `mfruit-shell-control-centre` | overlay | every edge | none (-1); only while Control Centre is open |
| `mfruit-shell-notification-centre` | overlay | every edge | none (-1); only while Notification Centre is open, or slides out |
| `mfruit-shell-banners` | overlay | top, right | 0: under the status bar; only while there are banners |
| `mfruit-shell-screens` | overlay | every edge | none (-1); only while it asks whether to keep an arrangement of the screens |
| `mfruit-shell-power` | overlay | every edge | none (-1); only while the three buttons of the HAT's button show; one per screen |
| `mfruit-shell-rest` | overlay | all | none; only as a screen fades to rest and while it is off |
| `mfruit-shell-mirror` | bottom | top, left, right | the status bar's height; only on a screen that shows the same as the main one |

The top layer is over app windows, the bottom layer under them, and the
bar's exclusive zone keeps maximised apps clear of it. The dock reserves
nothing: maximised apps reach the bottom of the screen. It is two surfaces
with the same shelf in the same place. The one on the bottom layer is the
dock on the desktop, which shows wherever windows leave it room. The one on
the top layer, in front, shows only when the pointer or a finger brings it
forward, and how it comes depends on what shows of the windows on that
screen (`Windows.showingOn`): none, and it stays back and takes no input; windows,
and it fades in in the dock's place; a maximised or full-screen one, and it
slides up from below the edge. The window list says on which screens a
window is, not where on them, so each screen has its own answer: an app in
full screen on one leaves the home screen on the other, and its dock, alone.
Only one dock is seen at a time: once the one in front is in place over
windows, the one under it is not drawn until it goes, and while windows show
the two look the same. A surface does not move
between layers instead: one wholly under a window gets no frame callbacks,
so Qt stops drawing it and would not send the change. Search, the
switcher, Control Centre, Notification Centre and the status bar's menus
take the keyboard while they are open (exclusive keyboard, so keys go to
them), and only then: a panel that is not open has no surface at all. The
menus, Control Centre and Notification Centre leave the status bar out of
their input region and draw nothing over it, so the bar stays as it is and
takes its own clicks while they are open. An open folder takes the keyboard
too, for Escape and for its name; the background, the bar, the dock and the
banners never do. The dock's window is as wide as the screen and has room above the
shelf and the gap under it, so the icons can grow and the shelf slide
without the surface changing size, but only the shelf (and the grown icons,
while the pointer is on them) takes the pointer, and with the shelf in front
back only a strip two pixels tall along the edge under it: the rest is
outside its input region (`InputRegion`), and taps there reach the apps
under it. In front, and on the desktop while windows show, the shelf uses the
thick material, which shows little of
the wallpaper's blur (it is not what is under it), and casts a small
shadow. The banners' window is as wide as a banner and its shadow, and only
the banners take the pointer. A fullscreen
app covers the bar and the dock, as it should.

The bar, the dock and the panels show the wallpaper, blurred, under their
material: `BlurredBackdrop` blurs it once (again when the wallpaper, the accent
or Dark Mode changes) and keeps the picture; nothing blurs live.
Qt Quick's software renderer cannot blur, and draws the material's plain
colour instead.

## The wallpaper

GNOME's settings say which picture (`org.gnome.desktop.background`:
`picture-uri` in light, `picture-uri-dark` in dark). Without one, or with one
that cannot be read, `Wallpaper.qml` draws a gradient from the theme's
background into the accent. A picture is decoded on another thread, no larger
than the screen (a quarter of that for the blur), and the one before stays
until it is there, so a large photo neither stops the shell nor fills the
memory. It covers the screen, its middle in the middle.

Over a picture the names on the home screen are white with a soft shadow
(`HomeLabel.qml`; with the software renderer, an outline). A photo is told from
a drawing by being the same file for light and dark: under the panels it gets
a veil of the theme's background, so that text on them stays easy to read.

## Screens coming and going

An HDMI cable pulled out, or a monitor that drops off, takes its screen
away; labwc tells the shell. The shell takes that screen's background,
status bar and dock down at once, before Qt can move them to the stand-in
screen it makes when there is none (layershellqt's "placeholder screen",
where a layer-shell surface would be placed wrongly). With no screen at all
it draws nothing, and keeps running: search, the switcher, Control Centre
and Notification Centre do not open, and banners wait, while notifications
still go to Notification Centre. (Qt ends a program when its last window
closes; the shell turns that off, as with no screen it has no window.)
When a screen comes back, or a new one comes, the shell makes its four
surfaces once; the panels of the main screen (search, the switcher,
Control Centre, Notification Centre and the banners) follow the main
screen, and an open panel closes if another one becomes the main screen. Screens are told apart by name (`HDMI-A-1`), as Qt may
reuse a screen object for another one. The shell's log says
`<name> has gone`, `no screen`, and `background on <name>` and so on when it
draws again.

## Several screens

`Displays` (a `DisplayServer`, which Settings' Display page has too) knows how
the screens work together, from the compositor's `wlr-output-management`, and
changes it:

- **Extend**: each screen shows a part of the desktop of its own.
- **Duplicate**: all show the same. The compositor draws one place on each, at
  the largest size that they share, so nothing is copied. The shell then draws
  its surfaces on the main screen only: drawn for both, each would show them
  twice, one over the other. The others get the status bar's room and nothing
  else, as labwc may put a maximised window on either.
- **Only one**: the others are off.

After a choice in Control Centre the shell asks whether to keep it, on the
main screen, and with no answer goes back after 20 seconds. What is kept is
in `~/.config/mfruitos/displays.conf`, for kanshi, by the screens that are
connected: the same two get the same arrangement again.

The home screen is on every screen that is on. Its pages are the same
everywhere, so a page holds as many icons as the smallest of them has room
for. The panels, banners and questions show on the **main screen**: the one
named in `~/.config/mfruitos/main-screen` (chosen in Settings), or else the
first by its plug's name.

When every screen that is on has gone and another is connected, but off, the
shell turns that one on. (Where a file is kept, kanshi does so first.) And
when a screen is plugged in and kanshi gives all of them the settings that
were kept, labwc may still move one aside for the other: the shell puts them
back in their places.

## The first picture

labwc is up a second or so before the shell draws, and the screen is black,
as the login screen left it. Then the whole desktop comes in at once
(`Entrance.qml`, one for each screen): the wallpaper, the home screen, the
status bar and the dock fade in while the dock rises from the bottom edge.
One clock of 0.4 seconds drives all of it, so everything starts together and
ends together. Under Reduce Motion the dock only fades too.

Their windows are there from the start, so apps keep their place, and each is
drawn under the same black, so at any moment all of the screen is equally
bright, and the blur and the icons are on the GPU before anything shows. (The
dock's own colours are darkened instead: black over its round, soft edge would
show as a line.) They wait until each window has drawn (`FirstFrame` says when
its first frame is on the screen) and every icon has its picture (until then
an icon shows a letter), but no more than a second after the first has drawn.
The same happens when the shell starts again and when a screen comes back.
With more than one screen, the main one comes in first after login, and the
others once it is in place.

The log says `first drawn on <name>`, `coming in on <name>`, with what it did
not wait for any longer, and `in place on <name>` when it is done.

How long the screen is black is mostly how long the shell takes to load, and
mfruitos-session has its files read into memory beside the login screen
(`mfruitos-preload.service`).

## What can be chosen for the dock

Settings' Desktop & Dock page has the dock's size and how much an icon grows,
whether it shows apps that only run, and where it is while windows are open:

- **Behind Windows**, as it is at first and as described above;
- **Always Visible**: the dock on the desktop reserves its room, so windows
  stop above it, and the one in front stays there for as long as windows show.
  While the on-screen keyboard shows it is as Behind Windows: a small screen
  has no room for both;
- **Hidden**: the dock on the desktop is away, and the one in front comes up
  at the edge, with no window showing too. An app dragged from the home screen
  to the bottom brings the dock up.

While the size or the growing is changed the dock comes in front for a moment.
`ResetDock` and `ResetHome` (`org.mfruitos.Shell`) put its first apps and the
first arrangement of the home screen back.

## Dragging apps in the dock

Only while the home screen is arranged: hold an app or an empty place on it
until the icons jiggle. At other times, and in the dock over the apps'
windows, a finger that swipes up from the bottom moves nothing. Then press an
app in the dock and move it:

- **left or right**: the others slide aside, and it lands where it is let go;
- **onto the home screen**: the icons there make room, and it lands where it
  is let go, no longer in the dock. While it runs it is in the dock too, past
  the divider;
- **an app that is not kept in the dock** is there while it runs, past the
  divider. Dropped before the divider it is kept there.

Held at the left or right side of the screen with an app from the dock, the
home screen turns to the page beside; past the last there is a new one. An app
is dragged into the dock from an open folder too, which then closes.

An app dragged in from the home screen lands between the apps it is let go
at. With a finger it is the same; held still, an app shows its menu instead.

The icon that is dragged has a surface of its own over the whole screen
(`DockDrag.qml`), only while it is dragged: the dock's is no taller than its
grown icons. The compositor sends the dock all the moves, wherever they go, as
the press began there.

## The dock's menu

A right click on an app in the dock, or holding it with a finger or the
mouse, opens its menu:

- its windows by name, when it has several;
- **Open**, or **Minimise** and **Full Screen**;
- **Add to Dock** or **Remove from Dock**. An app taken out of the dock is on
  the home screen again;
- **Quit** closes its windows, so that the app can ask about what is not
  saved;
- **Terminate**, in red, ends the app at once, and what is not saved is lost.
  It takes two presses, half a second apart or more.

Terminate kills the app's own systemd units (`app-...-<ID>-...scope`, or a
service), as the person, without other rights. An app started from another
program, such as a terminal, has no unit of its own: then the menu leaves
Terminate out. What an app has started itself ends with it.

An app that is not running is added from the home screen: right-click it, or
hold it and drag it onto the dock, to the place where it should be.

## The home screen

The home screen is on every screen's background, so it shows where no
window covers it: with every window minimised, or after Super+D. It shows
the installed apps as icons on pages, as many to a page as the screen holds
(3 to 8 across, 2 to 7 down). Its icons are as big as the dock's, 56 pixels
on a 1080-line screen:

- **swipe** or turn the **wheel** to change pages; the dots under the pages
  go there too;
- **tap** an app to start it, or a folder to open it;
- **press and hold** an app, a folder or an empty spot to arrange: the
  icons jiggle, and an icon dragged follows the finger. Held over another
  app it makes a folder of the two, named after what they have in common
  (`Graphics`, `Programming` ...); held over a folder it goes in; held at a
  page's edge it moves to the next page, or to a new one past the last;
  dropped on the dock, an app is added to it.
  **Done**, or a tap on an empty spot, ends arranging;
- in an open folder, drag an app to reorder it, or out of the folder to put
  it back on the page; while arranging, the folder's name can be changed. A
  tap beside its card closes it, and so do **Escape** and anything else that
  opens;
- the **Search** pill under the pages opens search.

A folder's icon shows its first four apps, two by two, at 21 pixels where an
app on the page has 56, and one alone at 36: more of them would be too small
to tell apart. Open, it shows all of them, a quarter larger than on the page.

The home screen is under every window, so an open folder has a window of its
own in front of them (`HomeFolder.qml`), over the dimmed screen. It fades in
and out as the dock does over windows. The window is made when the folder
opens, which takes a moment: the folder is drawn in it at once, too faint to
be seen, and fades in when the window is on the screen and the apps have their
pictures (or after a quarter of a second). From the moment it closes, taps and
keys go to what is under it, while it fades away.

The apps in the dock are left off the pages (search still finds them).
The first layout is the apps by name, then the folders that
`/etc/xdg/mfruitos/home.json` describes by category (Settings, and
Utilities for System and Utility apps); a later file in `XDG_CONFIG_DIRS`
can give `pages` of its own. Once the person moves anything, the layout is
saved to `~/.config/mfruitos/home.json` and kept: new apps go at the end,
and apps that are removed leave the pages but keep their place in the file,
in case they come back. Deleting that file goes back to the first layout.

## Search

Pressing and releasing the Super key on its own (labwc's keybind in
`mfruitos-session`) calls `ToggleSearch` on the shell's D-Bus service:

```sh
busctl --user call org.mfruitos.Shell /org/mfruitos/Shell org.mfruitos.Shell ToggleSearch
```

Search opens over everything on the first screen with the field ready.
Typing narrows the results as you type; the arrow keys choose, Return starts
the chosen app, and Escape, a tap outside or the Super key again closes it.
Each word typed must match: the app's name first (its start, then the start
of a word in it, then anywhere), then its generic name, keywords, program,
categories and comment, ignoring case and accents. So `py` finds Thonny by
its keywords, and `office` the LibreOffice apps.

## The app switcher

labwc's Alt+Tab and Alt+Shift+Tab (in `mfruitos-session`, in place of
labwc's own switcher) call `NextWindow` and `PreviousWindow` on the shell's
D-Bus service. The first opens the switcher on the window used before the
active one (or on the last one, going backwards); while it is open each
call moves along. The windows come most recently used first, from labwc's
`wlr-foreign-toplevel-management` list. Letting go of Alt brings the chosen
window forward. A quick Alt+Tab, with Alt let go before the switcher has
the keyboard, switches at once, and the cards, which fade in only after a
moment, never show.

While it is open, Tab and the arrow keys move along, Return, Space or a tap
on a card chooses, Escape or a tap beside the cards puts it away, and Q, W,
Delete, a card's close button or a swipe up closes that window (the app is
asked to close, as by its own close button). A key held down moves along
five windows a second, however fast the keyboard repeats.

Super+Tab (`ToggleSwitcher`) opens it with no Alt to hold, as for a mouse or
a touch screen: it stays until a window is chosen or it is put away.

## The status bar

The bar's height follows the screen: 3.5% of its shorter side, from 32
pixels (an 800 by 480 touch screen, or 720 lines) to 44, so 38 on a
1080-line screen; its text and icons grow with it (`sizes.js`). On the left
is the name of the app in front on that screen, from its desktop file
(`Windows.front`), or Home when no window shows there; a long name is cut
short before the icons. On the right, in order:

| Item | What it shows | A click |
|---|---|---|
| A crossed-out bell | Do Not Disturb is on | — |
| Search | | Opens search, as the Super key does |
| Keyboard | Only when Raspberry Pi's on-screen keyboard (`squeekboard`) is installed and `raspi-config`'s Onscreen Keyboard option is on (`/etc/xdg/autostart/squeekboard.desktop`); lit while it shows | Shows or hides it (`sm.puri.OSK0`'s `SetVisible` on the session bus), and starts it first if it isn't running (`sbout`, in a systemd scope of its own). See [The on-screen keyboard](#the-on-screen-keyboard) |
| Wi-Fi | Its signal, faint when Wi-Fi is off or not connected; the wired glyph on Ethernet | The Wi-Fi menu: Wi-Fi on or off, and the network in use (or Ethernet, connected) |
| Bluetooth | Faint when it is off | The Bluetooth menu: Bluetooth on or off, and the devices connected |
| Sound | The volume, crossed out when muted | The Sound menu: the volume slider, Mute, and the outputs and microphones to choose from |
| An orange bolt | The power supply cannot keep up (low voltage) | — |
| Battery | Only with a battery: its charge, red when low, green while charging | The Battery menu: the charge, charging or on battery, and a warning when low |
| Two switches | | Opens Control Centre |
| The date and time | A dot when some notifications have not been seen | Opens Notification Centre |

A window in full screen has no title bar. Its three buttons are in the bar
of its screen instead, before the name: close, minimise, and a window again,
which a double click on the name does too. On a built-in screen they are 44
pixels wide, for a finger. On a bar narrower than 600 pixels (the Whisplay
HAT Plus has 480) the date and the battery's number are left out to make
room. A window that covers the bar too, such as a video, has no buttons
there. An app closed in full screen opens in full screen the next time, on a
monitor too: `~/.config/mfruitos/windows.conf` has the list.

A menu is a small frosted card under its icon, kept 8 pixels inside the
screen. While one is open, the pointer moving onto another of those four
icons opens that one instead, as along a Mac's menu bar; with none open,
the pointer opens nothing. A click beside the card, a second click on its
icon, or Escape closes it. The switches in a menu follow their source: if
Wi-Fi is turned off in Control Centre or with `nmcli`, the menu's switch
shows it. Joining another network or pairing a device is for the Settings
app.

Only one thing is open at a time: a menu, search, the app switcher,
Control Centre or Notification Centre. The bar stays within reach under
Control Centre and Notification Centre, so the clock opens Notification
Centre straight from Control Centre, and the Control Centre button the
other way.

### The on-screen keyboard

| Keyboard connected | A text field is pressed | The Keyboard button |
|---|---|---|
| Yes | Nothing opens | Opens it. It stays when a text field is entered, and goes with the button or when the text field is left |
| No | It opens by itself, and goes when the text field is left | Opens and hides it |

While it shows, a tab stands on it at the right (`KeyboardHide.qml`): a press
puts it away, as the button in the status bar does. squeekboard has no key
for that. Plugging a keyboard in hides one that shows. With `raspi-config`'s Onscreen
Keyboard option at Always Off there is none, and no button.

Qt 6.8 tells the compositor that text is typed for every window that gets
the keyboard, so Control Centre or a menu would bring squeekboard up.
`TypingRule` (`desktop/common/typingrule.h`), in the shell, Settings, mFruit
Store and Processing, says so only while a text field has the keyboard. Other
Qt apps still have the fault.

Settings > Accessibility > Open for Every Text Field opens it with a keyboard
connected too.

squeekboard itself decides when a text field brings it up, by GNOME's
`org.gnome.desktop.a11y.applications screen-keyboard-enabled`. The shell
keeps that setting at the rule above. It is on, too, while the keyboard the
button opened shows, because squeekboard forgets the button as soon as a
text field is entered or left. With no keyboard connected the shell also
starts squeekboard, unseen, five seconds after login if the session has not:
`raspi-config`'s Autodetect starts it only for a touch screen.

A keyboard is an input device that udev calls one (`ID_INPUT_KEYBOARD`). A
USB one must have lights for Caps Lock and the others as well, which the
extra "keyboard" of a mouse's USB receiver does not have. So:

- a wireless keyboard's USB receiver counts for as long as it is plugged in,
  even with the keyboard switched off, because it does not say;
- a USB keyboard with no such lights at all does not count;
- one that a program makes does not count, such as RustDesk's, for the keys
  that come over the network;
- an X11 app, such as Thonny or Command, does not tell anyone when a text
  field is pressed: for those, use the button.

## Control Centre

The status bar's Control Centre button, or Super+S (`ToggleControlCentre`),
opens Control Centre at the top right, over everything: one card with Wi-Fi
and Bluetooth in a block, Do Not Disturb (a bell, crossed out while it is
on), Dark Mode (a moon) and, with several screens connected, Screens beside
it, then the brightness (a sun) and the volume (a speaker) as wide levels,
and Lock, Rest and Power. Tab goes through them in that order.

Three buttons turn the card to a page of its own, with an arrow back:

- **Power**: Log Out, Restart and Shut Down, three round buttons; the card
  gets as small as they need. Each asks first.
- **Screens**: a picture for each way the screens can work together, with
  their own shapes and places, as in Settings' Display page.
- **The arrow beside the volume**: the outputs and the microphones, with a
  tick on the ones in use. A tap on another one asks the sound server for it;
  the page stays, and the tick moves once the server says so. The names are
  those of Settings' Sound page: both use `desktop/common/soundserver.*`.

Escape goes back from a page, and once more closes Control Centre. A page too
long for the screen scrolls, so the card never runs off it.

The card is laid out for the room there is (`form` in
`ControlCentrePanel.qml`), never for a certain screen:

| Form | When | The card |
|---|---|---|
| `card` | 700 pixels or more across | 348 pixels wide, at the top right |
| `tall` | less, and upright | as wide as the screen, in one column, its rows up to 96 pixels tall for a finger |
| `wide` | less, and lying | as wide as the screen, in two halves, its rows up to 116 pixels tall |

| Control | What it changes |
|---|---|
| Wi-Fi | NetworkManager's `WirelessEnabled` (polkit decides, as for any app) |
| Bluetooth | `Powered` of each BlueZ adapter. An adapter that rfkill blocks (BlueZ says `off-blocked`, as a Pi's first boot leaves it) is unblocked first, through `/dev/rfkill`, which the person at the screen may write (logind gives them access, not root), then turned on when BlueZ says it is unblocked |
| Dark Mode | GNOME's `color-scheme` (`prefer-dark` or `default`) and `gtk-theme` (`mFruit` or `mFruit-Dark`) in GSettings, for GTK apps and Qt apps through them; the labwc theme in `~/.config/labwc/rc.xml`, for title bars, then labwc reads its settings again (`SIGHUP` to `$LABWC_PID`); and the shell itself |
| Do Not Disturb | The notification server: banners only for critical notifications; kept in GNOME's settings (`org.gnome.desktop.notifications show-banners`), as Settings' Notifications page has it, which can have it turn on by itself every day (`QuietHours`) |
| Brightness | The screen's backlight, through systemd-logind (`SetBrightness` on the person's session, which needs no root), from 5% up so the screen never goes dark. Only when `/sys/class/backlight` has one (firmware, then platform, then raw): an HDMI screen has none, so a computer with only such a screen gets no slider. The slider follows `actual_brightness` when something else changes it |
| The volume, mute | The sound server's default output. A tap on the slider's speaker, or Space, mutes and unmutes; moving the slider while muted brings the sound back |
| The screens | How they work together, through the compositor (`Displays`, above). Control Centre closes, and a question asks whether to keep it. The arrow keys go from one picture to the next. Super+P (`ToggleScreens`) opens Control Centre at that page |
| Output, Microphone | The sound server's default output and input, which it keeps; what is playing moves there |
| Rest | The monitors turn off (`Rest`, below) |
| Log Out, Restart, Shut Down | After asking: labwc ends (`SIGTERM`), or systemd-logind reboots or powers off (polkit decides) |

A tile shows what its service says. After a tap it shows what was asked
for, until the service follows, or for three seconds if it does not. Dark
Mode follows GSettings too, so a change made elsewhere reaches the shell.
Another GTK theme in GSettings is kept (Dark Mode then sets only
`color-scheme`), and so is an `rc.xml` that names another labwc theme.
Nothing in Control Centre runs as root.

## Rest

A Raspberry Pi cannot sleep: its kernel has no suspend. `Rest` turns the
monitors off instead, and the computer goes on.

- Once nobody has touched anything for the time in GNOME's settings
  (`org.gnome.desktop.session idle-delay`, ten minutes in mFruit OS, 0 for
  never), the screens fade to black in three seconds and turn off. Settings'
  Lock Screen page sets it. The compositor counts the time
  (`ext-idle-notify-v1`), and not while a video says that it plays.
- Rest in Control Centre does so at once, once the mouse has been still for a
  second.
- Any key, the mouse or a touch brings them back. `RestCover`, the black over
  each screen, takes that key or click, so that it does nothing else.
- `wlr-output-power-management` turns them off. They stay part of the desktop,
  so no window moves. The compositor asks for no pictures meanwhile, so the
  shell and the apps draw none; Processing and Settings also stop looking
  (`WindowSeen` in `desktop/common`).
- Only a screen with a port in `/sys/class/drm` (or `MFRUIT_SHELL_DRM`) turns
  off. The compositor's virtual screen, for a remote desktop with no monitor,
  stays on, and Control Centre has no Rest then.
- A shell that starts turns the monitors on: the one before may have ended
  while they were off.

## The HAT's button

The Whisplay HAT Plus has a button, which the kernel has as the input device
`whisplay-button` (`mfruitos-whisplay-drivers`). `HatButton` reads it, and the
compositor leaves it alone. Without such a HAT there is none.

| The person | What happens |
|---|---|
| Presses it | The desktop locks and the screens turn off |
| Presses it while they are off | They turn on, at the lock screen, and nothing else |
| Holds it for 3 seconds | Every screen dims and shows Log Out, Restart and Shut Down, nothing else |
| Presses it while those show, or taps beside them | They go, and nothing else |

Each of the three asks first. While it is locked, holding the button does
nothing: whoever cannot unlock the computer does not turn it off here either.
`Locker` asks systemd whether `mfruitos-lock.service` runs.

The HAT's light is `mfruitos-light`'s ([platform/system](../../platform/system/README.md#the-light-of-the-whisplay-hat)).
When it blinks red, `SecurityWarnings` shows why, as a critical notification;
closing that puts the light out.

## Notifications

The shell is `org.freedesktop.Notifications` on the session bus (the
Desktop Notifications Specification, version 1.2), so `notify-send` and any
app's notifications reach it:

```sh
notify-send "Hello" "From a terminal"
```

Each one shows as a banner at the top right, under the status bar, newest on
top, at most three: for the time the app asks for (at most a minute), 5
seconds if it leaves that to the server, or until it is dismissed if it asks
for no time or is critical. It slides in from beyond the right edge and out
the same way, and the others slide up. While the pointer is over the banners
they stay, and nothing moves under it. A tap does a banner's default action
or puts it away; a swipe to the right, or the close button that shows under
the pointer, puts it away; its action buttons do theirs. Clicks beside the
banners reach the apps. With Do Not Disturb on, only critical notifications
show a banner.

Notification Centre, from the status bar's date and time or Super+N
(`ToggleNotifications`), is a panel that slides in at the right edge, under
the status bar; the rest of the screen stays as it is. It lists the last 100,
newest first and grouped by app, until they are cleared: one by one, an app's
at once, or all. An app with two or more shows a stack; a click opens it, and
Show Less closes it. The close button on a stack, or a swipe to the right,
clears the group. A click beside the panel, Escape, Super+N or the date and
time closes it. While it is open no banner shows; a critical one comes after.
A dot by the clock says some have not
been seen; a crossed-out bell, that Do Not Disturb is on. The server says it takes
actions, bodies (plain text), pictures and persistence:
`image-data`, `image-path`, `app_icon` and `desktop-entry` give the picture,
`resident` and `transient` are honoured, and `NotificationClosed` and
`ActionInvoked` are sent as the specification says.

## The password prompt

An app that wants something only an administrator may do asks polkit, and
polkit asks the session's authentication agent: the shell. The screen under
the status bar dims and a box in the middle says what the password is for, in
the words of the polkit action, and whose password it wants: an
administrator's, the person's own first if they are one, and with several a
list to choose from. Return or Allow answers; a wrong password shakes the box
and says so, and can be typed again; Cancel or Escape refuses, and a tap
beside the box does nothing. Nothing else of the shell opens meanwhile. When
two apps ask, one waits for the other; when the app that asked goes, so does
the prompt.

- **polkit checks the password, not the shell.** `PolkitAgent` registers with
  polkit through its library (`libpolkit-agent-1`), which runs polkit's helper
  as root, which asks PAM. The shell has no privileges. It never logs the
  password, and overwrites the copy it sends; what Qt's text field held can
  only be let go.
- As with any text field, Qt tells the input method (squeekboard) what is
  typed, so a shell started by hand with `WAYLAND_DEBUG=1`, which writes down
  every Wayland message, does have it in its output. Do not share one.
- polkit keeps a right password for five minutes, for the same app and the same
  kind of change, where the action says so (`auth_admin_keep`).
- An administrator at the screen is seldom asked in Settings:
  [`mfruitos-system`](../../platform/system/README.md)'s rule and Raspberry
  Pi OS's let them. Other apps' actions ask them too.
- Its layer-shell surface has the exclusive zone 0, so the compositor keeps it
  clear of the status bar and the on-screen keyboard: the box is in the middle
  of what is left, and leaves out its lock, then whose password it wants, when
  that is little. The keyboard's button in the status bar stays in reach.
- Fingerprints and security keys are not supported, and it does not say which
  app asked: polkit cannot vouch for a name.

One agent serves a session. The shell tries again a few times when there is
one already, as when it was restarted; when polkit starts again it registers
again. Without polkit it goes on without.

## Unlock Saved Passwords

`gnome-keyring` keeps the passwords of apps such as Chromium. They open with
the login. Where they are still locked, as after a login with a passcode from
before it opened them, or without a password, the first app that wants one
brings up this screen: the blurred wallpaper under the status bar, with a field
for the password. Return or the round button answers; a wrong password shakes
the field and can be typed again; Cancel or Escape leaves them locked. Once it
is right the screen fades into the app.

Who has a passcode that opens them gets its six dots, and number buttons when
there is a touch screen or no keyboard, as on the lock screen. A line changes
to the password and back. Wrong passcodes count and wait as there.

- `gnome-keyring` checks the password, not the shell. It asks the session's
  prompter, `org.gnome.keyring.SystemPrompter` on the session bus.
  `KeyringPrompter` has that name, through GNOME's library `libgcr`, which
  encrypts the password on its way. Without the shell, D-Bus starts GNOME's
  own window for it.
- It does not say which app asks: `gnome-keyring` does not tell.
- Other programs can ask there too, for a secret, a new password or a yes or
  no. Their words are shown as plain text.
- It waits while an administrator's password is asked for.
- With a passcode the login's keyring opens with a key that
  [`mfruitos-system`](../../platform/system/README.md) keeps, not with the
  password. `KeyringKey` asks it for that, with what was typed, and
  `gnome-keyring` gets the key
  ([design](../../docs/superpowers/specs/2027-01-02-wrong-tries-design.md)).
  Wrong ones are told apart there, and `gnome-keyring` hears of the right one
  only.

## The sound of a screen on HDMI

PipeWire tries each sound card once, when WirePlumber finds it at the login,
and leaves out the outputs that cannot be opened then. The Raspberry Pi's
HDMI ports can be opened only while the screen on them says that it takes
sound (the kernel's `vc4_hdmi` refuses with error 524 otherwise). So a screen
that is still waking up in that second, or that is plugged in after the login,
had no output to choose, in Settings or anywhere else, until the next login.

`ScreenSound` looks five seconds after the shell starts, and after udev says
that a screen has come or gone. When a port can be opened and the sound server
offers no output for it, twice in a row, it asks systemd to start
`wireplumber.service` again, which tries the ports again. Sound that is
playing stops for about a second then, and a Bluetooth speaker's sound is
connected again (below). It does so at most once each half a minute, once for a screen that
comes, and no more after two restarts that did not help. The shell's log says
`starting WirePlumber again`, and `the screen's sound output is back`;
`QT_LOGGING_RULES="mfruit.shell.sound.debug=true"` shows each look.

## The sound of a Bluetooth speaker

A speaker connects in two steps: the link, which is when BlueZ says that it is
connected, and the sound (A2DP) over it. When a tap in Settings connects it,
BlueZ does both. When the speaker makes the link, as many do when they are
switched on or when the computer comes back, it may leave the sound to the
computer; and when WirePlumber is started again, the sound goes and the link
stays. Neither BlueZ nor WirePlumber, as they are set, connects the sound
then: the speaker is connected, and Settings has no output for it.

`SpeakerSound`, which `Bluetooth` tells what BlueZ says, asks BlueZ to connect
the sound (`ConnectProfile`) of a speaker that has been without it for five
seconds, and once more ten seconds after an answer that did not help. Then it
leaves it until the next link, or until sound that had lasted half a minute
goes. It is for devices that are paired, trusted, and take sound but do not
give it, which a phone or a computer does. It never makes a link: a speaker
that the person disconnected, or that plays for a phone, stays there. The
shell's log says `a Bluetooth speaker is linked without its sound`.

## MFruit.Shell

| Type | What it gives QML | Where from |
|---|---|---|
| `Apps` | The installed apps, from the desktop files in the XDG data directories (`OnlyShowIn`, `NotShowIn`, `TryExec` and `Hidden` honoured, names in the person's language), and `launch(id)` | The files, watched for changes: `~/.local/share/applications/`, then mFruit OS's `/usr/share/mfruitos/applications/`, then `/usr/share/applications/` and the rest of `XDG_DATA_DIRS`. A file in an earlier folder wins over one of the same name in a later one, so mFruit OS hides an entry with a copy that says `Hidden=true` (as `mfruitos-desktop` does for PCManFM's Desktop Preferences), and a person's own copy brings it back |
| `Windows` | The open app windows: app ID, title, focused, minimised, maximised; `showing`, what shows of them (none, windows, or a maximised or full-screen one); `activeAppId`, the app ID of the window in front (empty when none is); `activate`, `minimize`, `close`; `recent()`, most recently used first, and `activateWindow(id)`, `closeWindow(id)` for the switcher | labwc, through `wlr-foreign-toplevel-management` (version 3) |
| `DockApps` | The dock's list: pinned apps first, then the others with windows | `Apps`, `Windows`, and `Dock/pinned` in `mfruitos/shell.conf` |
| `Network` | `kind` (`wifi`, `ethernet`, `other`, `none`), `strength`, `name`, `wifiEnabled`; `setWifiEnabled` | NetworkManager's primary connection, on the system bus |
| `Bluetooth` | `powered`, `connected` (how many devices), `connectedNames` (their names, sorted); `setPowered`. It also has the sound of a speaker connected that linked without it (above) | BlueZ, on the system bus |
| `Volume` | `volume` (0 to 1), `muted`; `setVolume`, `setMuted` | The sound server's default output, through libpulse (PipeWire's `pipewire-pulse`, or PulseAudio) |
| `ScreenSound` | Nothing: it brings back the sound output of a screen on HDMI (above) | ALSA's HDMI cards, the sound server's cards through libpulse, udev's `drm` events; WirePlumber through systemd's `TryRestartUnit` on the session bus |
| `Displays` | `arrangements` (each with its name, and whether it is in use and possible), `arrangement`, `mainScreen`, and the question: `asking`, `secondsLeft`; `arrange(value)`, `keep`, `goBack`; `settled()` when the screens have changed | The compositor, through `wlr-output-management` on a connection of its own; `~/.config/mfruitos/main-screen`, watched; `DisplayServer` in `desktop/common`, shared with Settings |
| `HatButton` | `pressed()`, then `clicked()` or `held()`; `swallow` | The kernel's input device that udev has marked with `MFRUITOS_BUTTON` (or the file `MFRUIT_SHELL_BUTTON`) |
| `SecurityWarnings` | Nothing: it shows the warnings as notifications | `org.mfruitos.Light1` on the system bus |
| `StartupApps` | `begin()`, once the desktop is there: opens the apps of `~/.config/autostart` one after another, once a login, and tells of one that added itself | The files there, and a mark in the service's runtime folder ([design](../../docs/superpowers/specs/2027-01-02-startup-apps-page-design.md)) |
| `Locker` | `available`, `screenOff`; `now`; `look`, which `looked(locked)` answers | The person's systemd, which starts `mfruitos-lock.service`; GSettings, for how long the screen has to be off |
| `Rest` | `available`, `dark`, `resting`, `fadeTime`; `now`, `end` | The compositor, through `ext-idle-notify` and `wlr-output-power-management`; GSettings |
| `Brightness` | `available`, `brightness` (0 to 1); `setBrightness`, `rescan` | The backlight in `/sys/class/backlight` (or `MFRUIT_SHELL_BACKLIGHT`), its `actual_brightness` watched for changes; set through systemd-logind's `Session.SetBrightness` on the system bus |
| `Power` | `hasBattery`, `percentage`, `charging`, `batteryLow`, `batteryCritical`, `underVoltage` | UPower's display device; the kernel's low-voltage alarms (`/sys/class/hwmon/*/in*_lcrit_alarm`, which Raspberry Pi's firmware driver gives) |
| `Icons` | `url(name)`: an icon from the icon theme (`mFruit`, then what it inherits, then `hicolor`), or none; SVG icons through Qt's SVG icon engine (`qt6-svg-plugins`). The image provider gives each as a square tile of the size asked for, so all icons look alike in their squircles: one that fills its square to the edges fills the tile; one of another shape (a round logo, a sheet of paper, letters) sits smaller in the middle of a light plate, as a Mac does with such icons. An app with no icon gets the first letter of its name on a colour (AppIcon) | The icon themes in `~/.icons` and `icons/` in each XDG data folder, which the shell adds to Qt's search paths itself |
| `HomeLayout` | The home screen's apps and folders with their page and place; `move`, `makeFolder`, `addToFolder`, `takeOutOfFolder`, `renameFolder`, `commit` (save) | `Apps`, the pinned apps, and `mfruitos/home.json` |
| `AppSearch` | The apps that match `query`, best first | `Apps` |
| `ShellService` | `toggleSearchRequested()`, `switchRequested(step)`, `toggleSwitcherRequested()`, `toggleControlCentreRequested()`, `toggleScreensRequested()`, `toggleNotificationsRequested()`, when something calls `ToggleSearch`, `NextWindow` or `PreviousWindow`, `ToggleSwitcher`, `ToggleControlCentre`, `ToggleScreens`, `ToggleNotifications`; `altHeld()`. `ShowApp` brings an app's window forward | `org.mfruitos.Shell` at `/org/mfruitos/Shell` on the session bus |
| `Appearance` | `dark`, `accent`, `wallpaper`, `ownPicture`; `setDark` | GNOME's `org.gnome.desktop.interface` and `org.gnome.desktop.background` in GSettings, watched for changes (`DesktopLook` in `desktop/common`, shared with Settings); names the theme for both in `gtk-theme` and in labwc's `rc.xml` |
| `InputSettings` | | The mouse, the trackpad and the keyboard as chosen on Settings' Keyboard & Mouse page (GNOME's settings and `org.mfruitos.desktop.input`, `InputChoices`): written into the person's `rc.xml` (`<libinput>`, `<keyboard>`, `<mouse>`) and `environment` (`XKB_DEFAULT_*`), then `SIGHUP` to labwc. Nothing is written until something is chosen |
| `DeskChoices` | `dockSize`, `magnification`, `withWindows`, `runningApps`, `homeIconSize`, `homeIconScale`, `doubleClick`, `edgeSplit` | What was chosen on Settings' Desktop & Dock page: `org.mfruitos.desktop.dock` and GNOME's `org.gnome.desktop.wm.preferences`, watched for changes (`desktop/common`, shared with Settings) |
| `WindowSettings` | | labwc's part of those, written into the person's `rc.xml`: a `<context name="Title">` with the double-click, and `<snapping><range>`; then `SIGHUP` to labwc. Nothing is written until something is chosen |
| `AccessChoices` | `textScale`, `pointerSize`, `reduceMotion`, `highContrast`, `zoomLens`, `keyboardAlways` | GNOME's settings and `org.mfruitos.desktop.a11y`, watched for changes; `Appearance` writes what labwc does of them to `~/.config/labwc/rc.xml` and `environment` |
| `SessionControl` | `canLogOut`, `canReboot`, `canPowerOff`; `logOut`, `reboot`, `powerOff`, `act` | labwc (`$LABWC_PID`) and systemd-logind |
| `Keyboard` | `available` (squeekboard is installed and its autostart file is there), `running`, `visible`; `toggle` | `sm.puri.OSK0` at `/sm/puri/OSK0` on the session bus (its owner watched, its `Visible` followed); the autostart folder, watched for changes; the keyboards connected, from udev and its events (`KeyboardDevices`); sets GNOME's `screen-keyboard-enabled` in GSettings |
| `PasswordAgent` | `asking`, `request`, `message`, `people`, `person`, `question`, `answerVisible`, `checking`, `problem`; `answer`, `choose`, `cancel`; `wrong()` | polkit, whose authentication agent it is for the session (`PolkitAgent`, through `libpolkit-agent-1`) |
| `KeyringAgent` | `asking`, `request`, `kind`, `title`, `message`, `choice`, `choiceChosen`, `continueText`, `cancelText`, `takesPasscode`, `checking`, `problem`; `answer`, `cancel`; `wrong()` | `gnome-keyring` and other programs that ask for a secret through GNOME's prompter (`KeyringPrompter`, through `libgcr-4`) |
| `Notifications` | The notifications, newest first, `count`, `unread`, `doNotDisturb`, and `banners`, the ones showing as banners; `dismiss`, `hideBanner`, `invoke`, `clear`, `markRead` | `org.freedesktop.Notifications` at `/org/freedesktop/Notifications` on the session bus |

Nothing is polled. Each value follows the D-Bus `PropertiesChanged` signals
of its service, the sound server's events, or the kernel's notification on
the alarm file; a service that starts or stops later is noticed too. The
status bar leaves out what is not there, such as a battery on a Pi that has
none, or Bluetooth with no adapter.

The dock starts an app as Raspberry Pi OS's desktop would, from its desktop
file's `Exec`, in a systemd scope of its own in `app.slice`
(`systemd-run --user --scope`), so that it lives on when the shell is
restarted. Without a systemd user manager it starts the app directly. A
window is matched to its app by its app ID: the desktop file's name, its
`StartupWMClass`, the last part of a reverse-DNS name, or the program's
name.

An app that runs in a terminal (`Terminal=true`, such as htop) would show as
the terminal. The shell has the terminal open with the app's name as its
title (`-T`, which Debian's policy asks of every `x-terminal-emulator`), and
a terminal's window that appears with the name of such an app is that app's
for as long as it is open, so it has its own place in the dock. (labwc names
an X11 window by its class, and Zutty's is always `Zutty`.) The shell also
points `XENVIRONMENT` at `terminal-light.xresources` or
`terminal-dark.xresources`, for the colours of light or dark, for such apps
and for terminals themselves, unless the person has `~/.Xdefaults` or an
`XENVIRONMENT` of their own. A window already open keeps the colours it
started with. An app in a terminal has its program's name in `RESOURCE_NAME`
(`htop`), under which Zutty and xterm look the colours up: the lines that
start with `htop*` in those files are htop's own, an orange line for
what is chosen under a quiet grey header.

The dock's menu changes which apps are pinned. They are kept in
`~/.config/mfruitos/shell.conf`, as desktop file names:

```ini
[Dock]
pinned=chromium.desktop, org.thonny.Thonny.desktop, pcmanfm.desktop
```

The debug messages of `mfruit.shell.*` (`QT_LOGGING_RULES="mfruit.shell.*.debug=true"`)
say what the shell reads: the status values, the windows and the dock's list,
the home screen's layout after each change, how long search took to open,
to find the apps and to start one, what the switcher chose, what Control
Centre changed, and each notification and banner.

## Building and running

The package builds it with CMake:

```sh
cmake -S desktop/shell -B build/shell -DMFRUITOS_QML_IMPORT_PATH=$PWD/desktop/themes
cmake --build build/shell && ctest --test-dir build/shell
```

It needs Qt 6.8 (Base, Declarative with Quick Test, DBus, and Wayland with
its scanner), libpulse, GLib's GIO and polkit's agent library
(`libpolkit-agent-1-dev`). `ctest` runs `tst_apps`, `tst_home`,
`tst_notifications`, `tst_controls`, `tst_password`, `tst_keyring`, the Qt Quick tests
(offscreen, with the software renderer) and `qmllint` on every QML file, failing on any
warning. The layer-shell module ships no type information, so
`ShellWindow.qml` alone is linted without the checks that need it.

From the build, in a labwc session:

```sh
MFRUIT_SHELL_DIR=desktop/shell MFRUIT_QML_IMPORT=build/shell/qml \
    QML_IMPORT_PATH=$PWD/desktop/themes desktop/shell/mfruit-shell
```
