# Desktop & Dock page (Settings)

Approved by the owner on 2027-01-02.

## What it is for

Having the dock, the home screen and the windows' two habits as the person
likes them. Until now only the apps in the dock and their order could be
changed. Everything is at first as it was.

## The page

- **Dock**
  - *Size* and *Grow Under the Pointer* (Off to Large): sliders. The dock
    follows while they move, and comes in front of the windows for it.
  - *With Windows Open*: **Behind Windows** (as before: it comes up at the
    bottom edge), **Always Visible** (windows stop above it), **Hidden** (away
    on the empty desktop too, until the pointer or a finger is at the edge).
  - *Show Running Apps*: off, the dock has only the apps kept in it.
  - *Put the Dock Back*: its first apps, size and habits. Asks first.
- **Home Screen**
  - *Icon Size*: Small, Medium, Large.
  - *Put the Apps Back*: the first arrangement and size. Asks first.
- **Windows**
  - *Double-Click the Title Bar*: Full Screen, Minimise, Nothing.
  - *Drag to an Edge to Split*.

Neither button removes an app from the computer.

## Where the choices are

GSettings, through `DeskChoices` (`desktop/common`), shared by Settings and
the shell. GNOME's key where it has one:

| Choice | Key |
|---|---|
| Double-click | `org.gnome.desktop.wm.preferences action-double-click-titlebar` |
| The rest | `org.mfruitos.desktop.dock`: `size`, `magnification`, `with-windows`, `running-apps`, `home-icon-size`, `edge-split` |

GTK apps that draw their own title bar read GNOME's key too. The shell writes
the two that are labwc's into the person's `rc.xml` (`WindowSettings`), as it
does for the mouse. Which apps are in the dock and where they are on the home
screen is the shell's own; Settings asks it to put them back over D-Bus
(`org.mfruitos.Shell ResetDock`, `ResetHome`).

## Rules

- Always Visible: the dock reserves its room, except while the on-screen
  keyboard shows, which would leave an app on a small screen no room. A window
  that is moved over it stays under it.
- Hidden: an app dragged from the home screen to the bottom brings it up.
  With nothing else there, the strip at the edge that brings it up is taller,
  for a finger.
- However large it is set, the dock still gets smaller to fit its apps.
- Larger home screen icons can move apps to the next page. The person's own
  pages are not written over by that: with smaller icons they are back.
- labwc's file is written once something of it was chosen. What the person
  wrote there stays, and wins when it comes later in the file.

## Left out

The dock at the left or the right: growing, dragging and the menus are made
for the bottom. Hot corners: easily set off on a touch screen, and a window's
close button is near one.
