# Status bar like a Mac's menu bar: small menus, Control Centre button, on-screen keyboard

Asked for by the owner on 2026-12-24: "make changes to the status bar too, add
more icons for controlling settings, and control centre button, and an
on-screen keyboard to the top right following MacOS style. And also increase
the size of the status bar a little bit make it look nicer and optimise it to
the apps and the whole home-screen". Approved on 2026-12-25: "go ahead, small
menus under each icon like a Mac".

Builds on branch `control-centre-gallery` (theme 0.7, shell 0.11: the
`bellSlash` glyph, `Brightness`, the new Control Centre).

## Intent

The bar today is 32 pixels on every screen, with 13-pixel text and 16-pixel
icons. The time is on the left, and a click on the left half opens
Notification Centre. The icons on the right only show state, and a click
anywhere on the right half opens Control Centre. The owner wants it to feel
like a Mac's menu bar: a little taller and sized to the screen, every icon a
button with its own small menu, a Control Centre button, and a keyboard
button that brings up an on-screen keyboard that types into every app.

## Goals

- A taller bar, sized to the screen like the app icons are.
- On the left, the name of the app in front, in bold, as a Mac shows it.
- On the right, in this order:
  - Do Not Disturb, while it is on;
  - Search;
  - Keyboard;
  - Wi-Fi (or the wired network);
  - Bluetooth;
  - Sound;
  - the low-voltage warning, when there is one;
  - Battery, when there is one;
  - the Control Centre button;
  - the date and time.
- Wi-Fi, Bluetooth, Sound and Battery each drop a small frosted menu under
  them. Search opens search, Keyboard shows or hides the on-screen keyboard,
  the Control Centre button opens Control Centre, and the date and time open
  Notification Centre.
- One menu or panel at a time. A click on another item in the bar switches
  to it, even while a panel is open. This also fixes the device-check
  finding that Control Centre could not be opened while Notification Centre
  was open.

## Non-goals

- Choosing or joining a Wi-Fi network (passwords) and pairing Bluetooth
  devices: that is the Settings app's work (Prompt 06). The menus turn
  things on and off and show what is connected.
- App menus (File, Edit…). Wayland gives the shell no access to other apps'
  menus.
- A keyboard drawn by the shell, and an mFruit look for the keyboard (see
  Approaches).
- The login screen's keyboard.

## Anti-goals

- A bar that polls. Every value comes from D-Bus signals, the sound server's
  events or the compositor, as now.
- Menus that end up under apps or in Alt+Tab: they are layer-shell surfaces.
- An on-screen keyboard that types only into the shell's own fields.

## Constraints

- Qt 6.8 (Trixie). Layer shell through LayerShellQt, as for every surface.
- "Use Raspberry Pi's own interfaces for settings ... Do not invent
  parallel tools" (AGENTS.md). Nothing in the UI runs as root.
- No Apple glyphs: the new glyphs (keyboard, Control Centre's switches) are
  original line drawings on the theme's 24-pixel grid.

## Approaches

For the on-screen keyboard:

1. **Squeekboard, Raspberry Pi's on-screen keyboard (chosen).** Raspberry Pi
   OS uses it with labwc. Its package sets it up through raspi-config: the
   On-screen Keyboard option writes `/etc/xdg/autostart/squeekboard.desktop`
   to start it always (`sbout`), only with a touch screen (`sbtest`, the
   default), or never (the file is removed). It types into every Wayland
   app through the input-method and virtual-keyboard protocols. It is shown
   and hidden over D-Bus: `sm.puri.OSK0` at `/sm/puri/OSK0`, `SetVisible(b)`
   and the `Visible` property. Its look is its own: it picks its style from
   the GTK theme when it starts, and only Adwaita's dark style is built in
   besides its default.
2. **A keyboard drawn by the shell in QML.** It would type into the shell's
   own fields only, unless the shell also spoke the virtual-keyboard
   protocol. That would build a second keyboard beside the one Raspberry Pi
   ships, which AGENTS.md rules out. It would look like mFruit, but it
   costs far more.
3. **wvkbd** (also in Trixie). It is smaller, but it is not what Raspberry
   Pi uses and not what raspi-config sets up.

For the menus:

- **One menu surface per screen (chosen).** Each is an overlay layer-shell
  surface the size of the screen. It is transparent, and it takes the
  pointer everywhere except over the bar, so that a click beside the menu
  closes it while a click or hover on the bar reaches the bar. The menu
  card sits under the icon that opened it.
- A surface only as big as the card was rejected: a click on an app beside
  it would not close it, and layer shell has no popup grab for it.

## Design

### The bar

- **Height:** `sizes.statusBar(width, height)` in `sizes.js`, beside the app
  icon rule. It is 3.5% of the screen's shorter side, from 32 to 44 pixels:
  38 on a 1080-line screen, 32 on a 720-line one.
- **Text:** 37% of the height, from 13 to 16 pixels.
- **Glyphs:** 47% of the height, from 16 to 20 pixels.
- Everything that uses the bar's height already follows it: maximised apps
  (its exclusive zone), the home screen's top inset, Control Centre,
  Notification Centre and the banners. Their tests check them at the new
  heights.
- **Left:** the name of the app whose window has focus, emphasised. It comes
  from the window's app ID through `Apps.idForAppId` and `Apps.entry`. A
  window with no desktop file shows its app ID. With no focused window, or
  with every window minimised or closed, it says "Home". The name does
  nothing when clicked.
- **Right:** in the order of the Goals. An icon whose menu can turn
  something on shows even while it is off, faint, so that its menu stays in
  reach:
  - the Wi-Fi icon whenever there is Wi-Fi hardware, with the wired glyph
    instead while a wired network is the connection;
  - the Bluetooth icon whenever there is an adapter. The date and time use the locale's short day and date ("Thu 24 Dec")
  and its short time.
- **Buttons:** each item but Do Not Disturb, the low-voltage warning and the
  app's name is a button. It has a hover highlight (a rounded rectangle in
  the theme's fill colour) and a pressed state. While its menu or panel is
  open, the highlight stays.
- **Hover:** while a menu is open, moving the pointer onto another icon that
  has a menu opens that one instead, as on a Mac.
- **Gone:** the halves that opened Notification Centre and Control Centre.

### The menus

- **Card:** about 280 pixels wide (scaled like the bar's text), on the
  regular material over the cached blurred wallpaper, with the panel radius.
  It sits 4 pixels under the bar. Its right edge lines up with the icon's
  right edge, and it is kept on the screen.
- **Motion:** it fades in quickly and has no slide under Reduce Motion.
- **Closing:** Escape, a click beside it, a second click on its icon, or
  another menu or panel opening. The menu surface takes the keyboard while
  it shows. Tab moves through its controls, Space flips a switch, and the
  arrow keys move a slider.
- **Wi-Fi:**
  - a "Wi-Fi" row with a Toggle;
  - while on and connected, the network's name with its signal glyph and a
    check mark;
  - while on and not connected, "Not connected";
  - on a wired network, an "Ethernet" row saying "Connected".
- **Bluetooth:** a "Bluetooth" row with a Toggle, then the connected
  devices' names, or "No devices connected". `Bluetooth` gains
  `connectedNames` from BlueZ's `Alias`, then `Name`, of each connected
  device.
- **Sound:** "Sound" and the volume Slider, then a "Mute" row with a Toggle.
  Moving the slider while muted unmutes, as in Control Centre.
- **Battery:** the percentage, "Charging" or "On battery", and "Low" in red
  when it is low.

### One at a time

- The menus join `only()` in Main.qml with search, the switcher, Control
  Centre and Notification Centre. Opening any of them closes the others.
- Control Centre and Notification Centre also leave the bar out of their
  input region (`InputRegion`), and their dimming starts under the bar. A
  click on the Control Centre button or the clock while either is open then
  reaches the bar and switches, or closes the panel when it is its own.

### The on-screen keyboard

- **Packages:** `mfruitos-desktop` depends on `squeekboard`. On the image
  that is Raspberry Pi's build, which sets up raspi-config's choice.
- **Start with the session:** `mfruitos-session.target` wants
  `app-squeekboard@autostart.service`, the unit systemd's XDG autostart
  generator makes from `/etc/xdg/autostart/squeekboard.desktop`. So
  raspi-config's On-screen Keyboard option decides whether it starts with
  the session: always, with a touch screen, or not at all. No other autostart
  entry starts.
- **`Keyboard` singleton (C++):**
  - It watches `sm.puri.OSK0` on the session bus (`QDBusServiceWatcher`) for
    `running`, and follows `Visible` through `PropertiesChanged`.
  - `available` is true when `squeekboard` is installed and raspi-config has
    not turned the keyboard off, that is while the autostart file exists.
    The file is watched, not polled. The paths are overridable for tests.
  - `toggle()` sends `SetVisible` with the opposite of `Visible` when
    squeekboard is running. When it is not, it starts `sbout` (or
    `squeekboard` where there is no `sbout`) in its own systemd scope, as
    the shell starts apps, and sends `SetVisible(true)` once the name
    appears.
- **The button:** shows only while `available`, and is highlighted while the
  keyboard shows.
- **Where it shows:** squeekboard puts itself along the bottom of the screen,
  full width, over the dock. Maximised apps make room for it.
- **Typing with a physical keyboard plugged in:** squeekboard hides itself
  again when the focus moves to another text field. That is its own rule.

### Glyphs (theme 0.8)

- `keyboard`: a rounded rectangle with two rows of key dots and a space bar.
- `switches`: two pill switches, one above the other, knobs at opposite
  ends.

### Versions

- `mfruitos-theme` 0.8;
- `mfruitos-shell` 0.12 (depends on theme 0.8);
- `mfruitos-session` 0.7;
- `mfruitos-desktop` 0.3 (depends on `squeekboard`).

## Left to the builder

- The QML split between windows and testable items (as
  `ControlCentre`/`ControlCentrePanel`).
- The exact hover and pressed colours, from the theme's tokens.
- How the session test stands in for squeekboard (a small D-Bus service on
  the test's session bus) and for the autostart file.
- Accessible names and roles for every button and menu.
