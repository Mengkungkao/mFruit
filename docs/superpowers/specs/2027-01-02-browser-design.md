# mFruit Browser

Asked for by the owner on 2027-01-02. They approved the look (from drawings),
WebKitGTK as the engine, GTK as its toolkit, and that it starts with a speed
test ([the numbers](../../testing/browser-speed.md)).

## Why

Chromium is made for a monitor. On the Whisplay HAT its tabs and address bar
take a large part of a small screen, at the top, where a thumb does not reach,
and its address bar cannot be moved. On a monitor it does not look like the
rest of the desktop.

## What the person sees

- **Upright small screen (the HAT), as on a phone.** The page fills the
  screen. At the bottom floats a glass bar: the address in a capsule, and
  under it Back, Forward, Share, Bookmarks and Tabs. Scrolling down shrinks it
  to a small pill with the site's name; scrolling up or a tap brings it back.
- **Lying small screen.** One slim bar at the top: Back, Forward, the address,
  Share, Bookmarks, Tabs.
- **Monitor, between a tablet and a laptop.** Window buttons, sidebar button,
  Back, Forward, the address in the middle, Downloads, Share, New Tab, Tabs;
  under it a row of round tabs, when there is more than one. The sidebar has
  Tabs, Bookmarks, History and Downloads.
- **Tabs as cards**, with a picture of each page, at every size.
- **Start page:** favourites as icons, and pages to open again.
- It follows Dark Mode and the accent of Settings, and fades in when it opens.

The layout follows the window's size, not the kind of screen: below 600 points
wide it is the phone's, and below 520 high the slim bar.

## Approaches

1. **A new browser on WebKitGTK 6** (chosen). Debian's security team updates
   the engine. It needs GTK, so it is an exception to "Qt 6 and QML".
2. Chromium in mFruit colours. Small, but the address bar stays at the top.
3. A QML browser on Qt WebEngine. Fits the toolkit, but Debian's security team
   does not update that engine.

Chromium stays installed, for websites that need it.

## How

- A C program, `mfruit-browser`, with GTK 4, libadwaita and WebKitGTK 6, as
  the decision of 2026-12-24 asks (compiled, not Python). The package is
  `mfruitos-browser`, the app `org.mfruitos.Browser`.
- `address.c` decides whether what was typed is an address or a search. It
  knows nothing of GTK and has the most tests, as a mistake there sends words
  to the wrong place.
- `library.c` keeps bookmarks, history and the open tabs, in files of the
  person's own (`~/.local/share/mfruit-browser`), written anew beside the old
  one and then put in its place: the Pi is often switched off without warning.
- `graphics.c` helps GTK find the graphics chip (see the speed test).
- Passwords for websites are not saved in the first version, so it never asks
  for the login keyring.
- A website gets the camera, the microphone or the location only after the
  person says so, each time. A page whose certificate is wrong is not shown.

## First version

Pages, the address bar, tabs, the start page, bookmarks, history, downloads and
the three layouts. Later: find on the page, private tabs, reader, saved
passwords, adding an app to the home screen.

## What would make it a failure

- Scrolling that is slower than Chromium's on the HAT.
- A search for words that were meant as an address, or the other way round.
- Bookmarks lost after the power was cut.
