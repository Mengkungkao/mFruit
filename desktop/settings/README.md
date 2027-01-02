# mfruit-settings

The mFruit OS Settings app: a list of pages in groups, with a search field
above it. In a wide window the list is a sidebar with the page that is open
beside it, as on a Mac or an iPad; in a narrow one pages slide in over the
list from the right, as on a phone. It is a C++ program (`src/`); its views are QML (`qml/`), in the
module `MFruit.Settings`, which the build links into it, drawn with the
[MFruit module](../themes/MFruit/README.md).

```sh
mfruit-settings                    # the list
mfruit-settings raspberry-pi       # a page
mfruit-settings raspberry-pi/i2c   # a page, at one of its settings
mfruit-settings --list             # what can be opened (no screen needed)
```

## What it does

- **One window**: started again, from the home screen, search or a terminal,
  Settings comes forward, at the page that was asked for, and the second
  program ends. The first has the name `org.mfruitos.Settings` on the session
  bus, whose `Open` takes the page; the shell brings the window forward
  (`ShowApp`), as a Wayland window cannot do that itself.
- **Its size**: a window in the middle of the screen, three quarters of its
  width and height and up to 980 by 860, so that the dock stays in sight;
  labwc's rule that maximises apps leaves Settings out (`mfruitos-session`).
  On a screen smaller than 800 by 640 it fills the screen. It follows the
  screen when its size, scale or rotation changes, as the Display page can do,
  unless a person gave it another size that still fits, or maximised it.
- **Wide, from 720 pixels**: the list stands on the left, three tenths of the
  window and at most 280 pixels wide, as mFruit Store's sidebar does, with the
  current page marked; the page is on the right. A tap on another page shows
  it in the place of the one there, at once, with a short fade. There is
  always a page: General at first, with the keyboard in the list.
  Return in the list goes into the page, Escape goes back to its row, and Up
  and Down stay in the list. Sheets and questions cover the whole window.
- **Narrow**: one column, as the next two points tell. When the window crosses
  720 pixels the page that is open stays, the same one, with what was typed on
  it; one that nobody chose makes way for the list.
- **The list**: who is logged in, with their picture, or their initials, as
  on the lock screen, the search field, and the pages in three groups, each
  with its icon, a glyph on a squircle of its colour: Wi-Fi and Bluetooth;
  General, Accessibility, Appearance, Desktop & Dock, Display, Keyboard &
  Mouse, Lock Screen, Notifications and Sound; Raspberry Pi.
  There is no title: the window's bar says Settings. The account opens the
  Users page, which has no row of its own (`"hidden"` in `pages.json`); search
  finds it.
- **Users**: the person's own picture, name and password, and a way to their
  passcode; then the other people who can log in. Add User makes one; a tap on
  one changes their name, whether they are an administrator or their password,
  or deletes them, keeping their files unless the person says otherwise. All
  through `mfruitos-system` (0.18), which asks for an administrator's password
  each time; the picture and the person's own password need none but their own
  ([design](../../docs/superpowers/specs/2027-01-02-users-page-design.md)).
- **General** is a short list of its own: About, Software Update, Storage,
  Startup Apps, Default Apps and Date & Time. They open over it, with "General" to go back, beside the list
  too. From search or the command line a page in it opens at once, and back is
  to where the person was.
- **Pages** slide in from the right over the list, which moves a third of
  the way left and dims under them, as on a phone. The back button (with the
  name of the page it goes back to), Escape, Alt+Left, the Back key, the
  mouse's back button and, on a touch screen, a swipe from the left edge
  slide the page out again; a short, slow swipe springs back. The keyboard
  comes back to the row that opened it. Under Reduce Motion pages fade in
  and out instead.
- **The on-screen keyboard** comes up only for a text field that was asked
  for: no field has the focus when Settings opens, nor when the lists of
  countries and time zones do. Typing on a keyboard goes into the search
  field all the same. While it shows, a window takes the room there is over
  it (`KeyboardWatch`), for the compositor leaves windows under it that are
  not maximised, and a sheet scrolls to the field that is typed into.
- **Search**, as you type: pages, and the settings on them with their
  page's name under them. It ignores case and accents and reads "Wi-Fi",
  "wi fi" and "wifi" alike; every word typed must begin a word of the name
  or of a keyword ("hostname" finds Name on About; "tempe", Temperature),
  or, from three letters, be inside one. A name that begins with what was
  typed comes first. Down and Up move through what was found, Return opens
  it (Return in the field opens the first), Escape clears the field.
  Ctrl+F goes to the field from anywhere. With nothing
  found, it says so.
- **A page** begins with a line: its icon, its name and what it is for. Only
  the pages that are open exist. Settings logs how long each took, from being
  opened to its first frame ("showed sound after 85 ms").
- **A page opened at a setting**, from search or the command line, scrolls
  to it and lights it up for a moment; opening the page on top at another
  setting lights that one up instead of opening it again.

- **Wi-Fi**:
  - The switch turns Wi-Fi off and on (NetworkManager's `WirelessEnabled`);
    the keyboard starts on it, so Space flips it. The list of pages shows
    the network joined beside Wi-Fi, or Off, or Not Connected.
  - The network joined, with a checkmark, a lock when it is secured and its
    signal in three arcs; under it the networks in range, one row a name
    (the strongest access point), sorted by name, while a spinner shows a
    scan under way. The page asks NetworkManager to scan when it opens and
    every 10 seconds while it shows.
  - The (i) beside the network joined, or a tap on it, opens its details:
    **Auto-Join**, whether the computer joins it by itself (NetworkManager's
    `connection.autoconnect`; the password stays); the computer's IP
    address, the router and the name servers (IPv4), the band and the Wi-Fi
    radio's own address; and **Forget This Network…**.
  - A tap joins a network: one joined before at once; an open one at once;
    a secured one (WPA2 or WPA3 Personal) with its password, asked for on a
    sheet whose Join stays greyed out until the password can be right (8 to
    63 characters, or 64 hexadecimal digits). A wrong password brings the
    sheet back saying so. **Other…** joins a network that does not show its
    name. A new network is saved for everyone on the computer, as Raspberry
    Pi OS's network menu does, and taken away again if joining fails.
    Networks that need a user name (WPA Enterprise) or use WEP say they
    cannot be joined from here.
  - **Known Networks**, the ones NetworkManager has saved: tapping one asks
    whether to forget it.
  - **Wi-Fi Country**, from the tz database's list (as raspi-config shows
    it), searchable; `mfruitos-system` sets it with raspi-config.
  - NetworkManager and `mfruitos-system` ask polkit: an administrator at the
    screen may change these; anyone else is asked for an administrator's
    password by the shell's prompt. A wrong one says only an administrator can;
    when they put the prompt away, nothing changes and nothing is said.
    NetworkManager does not tell the two apart, so before a new network is
    joined, or one is forgotten or its Auto-Join changed, Settings asks
    polkit itself.

- **Bluetooth**:
  - The switch turns Bluetooth off and on (every adapter, as Control Centre
    does), and lifts rfkill's block first when there is one, as Raspberry Pi
    OS can leave it. The list of pages shows what is connected beside
    Bluetooth, or Off, or Not Connected. It is not kept over a restart:
    BlueZ turns its adapters on when it starts.
  - **My Devices**, the ones paired with the computer, with the battery of
    those that report it: a tap connects one, or opens its details once it
    is connected; the (i) button opens them too, with Disconnect and Forget
    This Device.
  - **Nearby Devices**, looked for while the page shows and not after. With a
    Bluetooth speaker or headphones connected, only once, for about 10
    seconds, after a tap on Search for Devices and a question: a search
    breaks up their sound, as the radio leaves them for it. The ones that do not say a name are left out. A tap pairs one, trusts it, so
    that it connects by itself from then on, and connects it. A phone that
    offers nothing to connect to is just paired.
  - A device that needs a code gets a sheet: a code to type on a keyboard,
    its digits lighting up as they are typed; one to compare with a
    phone's; or the PIN of an old device. Cancel, Escape and leaving the
    page cancel the pairing. The agent that BlueZ asks is registered only
    meanwhile, and answers only BlueZ, about that device.
  - Pairing is started here: other devices do not find the computer. There
    is no sending of files.

- **Sound**:
  - **Output**, what sound can play on now, with a checkmark on the one in
    use. A tap chooses one: what is playing moves there, and the sound server
    keeps the choice. The list of pages shows it beside Sound.
  - The names are ones a person knows, not the sound server's ("Built-in
    Audio Digital Stereo"): a screen on HDMI by its own name, Headphones for
    the jack, a USB or Bluetooth device by its name, a sound HAT by its
    card's; two of the same name are numbered. An output that nothing is
    plugged in to is left out, unless it is in use.
  - **Volume** of that output, from 0 to 100%, and Mute. The keyboard starts
    on the slider, whose arrow keys move it by 5%. Moving it while muted
    brings the sound back, as in Control Centre.
  - **Input**, the same for the microphones.
  - It all goes through the sound server (PipeWire's `pipewire-pulse`) with
    libpulse, as the shell's volume. The server's events say when something
    changes; an answer from before the last change made here is dropped, so
    that the slider does not jump back while it is moved.

- **Display**:
  - With several screens connected, **how they work together**, as pictures to
    choose from: Extend, Duplicate, or only one of them. One that cannot be
    is dimmed, with the reason: Duplicate needs a size that all of them have.
    The pictures have the screens' own shapes, upright or lying, on the side
    where they stand (`shapes` of `DisplayServer`); a small screen is drawn
    larger than it is. They are all in one row, or two in each.
  - While they extend the desktop, **Arrangement** shows them where they
    stand, drawn to size: drag one to the other side, above or below, or move
    it with the arrow keys. Under it is which one is the **main screen**, where
    search, Notification Centre and banners open.
  - A group for each screen, by its own name, with its **Resolution**,
    **Refresh Rate**, **Scale** and **Rotation**. A row opens a sheet with the
    choices, the one in use with a checkmark; a row with nothing to choose
    only tells. The list of pages shows the resolution beside Display, or how
    many screens there are.
  - The resolutions and rates are the ones the screen reports, its own marked
    Recommended; the scales, 100% to 300%, the ones that leave the desktop at
    least 800 × 480 to draw on. A resolution too small for the scale in use
    lowers the scale.
  - After a change of resolution, refresh rate, rotation or arrangement the page **asks
    whether to keep it**. With no answer in 20 seconds, with Go Back or Escape,
    and when Settings is closed, the screen goes back to how it was, and
    nothing of the change was saved. A scale is applied and saved at once.
  - It goes through the compositor, with `wlr-output-management` (what
    `wlr-randr` and `kanshi` use too), on a Wayland connection of its own, and
    follows its events: a screen plugged in appears by itself.
  - What is kept is written to `~/.config/mfruitos/displays.conf`, a
    [kanshi](https://git.sr.ht/~emersion/kanshi) profile for each set of
    screens, first the arrangement in use, then the last extended one, and one
    for each screen by itself. `mfruitos-displays.service`
    ([mfruitos-session](../session/README.md)) puts it back at the next login;
    Settings asks systemd to reload it. A person's own
    `~/.config/kanshi/config` is left alone.
  - How a built-in screen (on a DSI port) is turned goes for every set of
    screens that it is in, and the file ends with profiles for it beside any
    other. An HDMI port that says nothing makes no profile beside it: it may
    be forced on with nothing plugged in.
  - The login screen stays at each screen's own resolution, and a monitor is
    upright there. A built-in screen is turned there, and in the boot splash,
    as it was last set: `panelRotation` of
    [mfruitos-system](../../platform/system/README.md).

- **Accessibility**: Text Size, the keys for Zoom and whether it shows the
    whole screen, Increase Contrast, Reduce Motion, Pointer Size, and the
    on-screen keyboard for every text field. Kept in GNOME's settings
    (`AccessChoices`, [desktop/common](../common)) and followed at once by
    Settings, mFruit Store and Processing, and by the shell, which has labwc
    follow. The text size is kept once the slider is let go.
- **Keyboard & Mouse**: Pointer Speed, Scroll Speed, Natural Scrolling, Main
    Button and Double-Click Speed, with a row to try it; Tap to Click and
    Natural Scrolling for a trackpad, while one is connected; the keyboard's
    Layout, Key Repeat, Delay Until Repeat, Caps Lock Key, and Swap Control and
    Command, with a field to try them. Kept in GNOME's settings
    (`InputChoices`, [desktop/common](../common)); the shell has labwc follow
    at once. A slider's value is kept once it is let go.
  - **Layout** is the login screen's too, through `mfruitos-system` (0.17,
    `keyboardLayout`), which asks who is no administrator for a password.
    When that is refused the page says which one the login screen has.
  - A layout without the letters a to z has English (US) beside it on the
    desktop, with Super and Space to switch, and the login screen keeps the one
    it had: a password could not be typed otherwise.
  - Restore Defaults leaves the layout.
- **Desktop & Dock**: the dock's Size, Grow Under the Pointer, and With
    Windows Open Behind Windows, Always Visible or Hidden; Show Running Apps;
    the home screen's Icon Size; what a Double-Click on the Title Bar does;
    and Drag to an Edge to Split. Kept in GSettings (`DeskChoices`,
    [desktop/common](../common)); the shell follows at once, and the dock
    comes in front while its sliders move. Put the Dock Back and Put the Apps
    Back ask first, then ask the shell (`DeskShell`), whose own those are.
- **Notifications**: Do Not Disturb, the same as Control Centre's; Turn On by
    Itself, from one time of the day to another; Show Banners For 5 or 10
    seconds or until closed, with one to try; and for each app that has sent a
    notification Banners, Quietly (straight to Notification Centre) or Off.
    Kept in GNOME's settings (`NotificationChoices`,
    [desktop/common](../common)); the shell follows at once, and turns Do Not
    Disturb on and off. What the shell itself warns of always shows.
- **Lock Screen**: Turn Off the Screen, after 1 minute to 1 hour, or never.
    Kept in GNOME's settings (`RestChoices`, `desktop/common`); the shell does
    it. Passcode: Turn On, Change and Turn Off, each with the person's own
    password on the sheet, which `mfruitos-system` (0.22) checks and nobody
    keeps (`PasscodeSettings`). The passcode opens their saved passwords too;
    the page says so when one from before 0.22 does not yet. The page asks for
    the passcode or the password each time it is opened, and shows nothing of
    these before (`LockGate`, `mfruitos-system` 0.19); who has no password is
    not asked.
- **Appearance**:
  - **Light and Dark**, on two small pictures of the desktop with the
    wallpaper and accent in use. It is Control Centre's Dark Mode; the list of
    pages shows which it is beside Appearance.
  - **Accent Colour**: the MFruit module's nine.
  - **Wallpaper**: Accent, a gradient that follows the accent colour; the
    drawings in `backgrounds/mfruitos/` of the data folders, `NAME-light.*`
    with `NAME-dark.*`; and Your Picture, once there is one. **Choose a
    Picture…** opens a sheet with the pictures themselves (`PictureChooser`):
    those in Pictures, Downloads, Desktop, the home folder and what is plugged
    in, the newest first, and the folders there. A tap on one shows it large in
    the place of the others, and **Choose** takes it. It opens in Pictures, or
    in the first of them that has any. It fits every window Settings has, and
    neither the sheet nor Choose moves for a picture; the desktop's own file
    chooser (GTK's) is 554 pixels wide at least and grows with the picture,
    with its button at the far end, and a Whisplay HAT Plus upright has 480.
  - Settings keeps **its own copy** of a picture, in
    `~/.local/share/mfruitos/wallpapers/`: turned upright, in sRGB, no larger
    than the screens need, as a JPEG (a PNG when some of it is transparent).
    It is made off the window's thread. The next picture takes its place; the
    person's own file is only read.
  - Everything applies at once. It is all kept in GNOME's settings
    (GSettings), and the [shell](../shell/README.md) applies it, so a change
    made elsewhere, with `gsettings` too, shows here as well.
  - Each group is one stop for Tab; the arrow keys go along it, and Space or
    Enter chooses.

- **Date & Time**:
  - The time and date now, following a change of the clock or the time zone
    at once (`WallClock`, [desktop/common](../common), shared with the shell).
  - **Time Zone**: the places of the tz database with their countries, to
    search by either, each with the time there now. `mfruitos-system` changes
    it, and it takes effect at once.
  - **24-Hour Time**: GNOME's setting `clock-format`, which the shell and
    other apps follow. Until it is touched, the time is written as the region
    does.
  - **Set Automatically**: whether the clock sets itself from the network,
    and under it whether it has been: the kernel's word, as `timedatectl`
    gives it. With it off, **Date** and **Time** set the clock by hand, and
    the page says so when the computer has no clock that runs while it is
    off.

- **Raspberry Pi**:
  - **I2C**, **SPI**, the **Serial Port** (off, on, or with a login console)
    and the **Camera**, which take effect after a restart, and **SSH** and
    **VNC**, which work at once and say how to reach this computer. The first
    time, turning VNC on installs wayvnc, which takes a few minutes.
  - **Start To**: the desktop or a text console. **Log In Automatically**: the
    person using Settings, without a password, on either.
  - While something waits for a restart, a bar at the bottom of the page says
    what, with **Restart Now** (`RestartBar`, which any page can have:
    `DetailPage`'s `restartSystem`).
  - All of it through `mfruitos-system`, which runs raspi-config; what it
    cannot read is greyed out.

- **Software Update**:
  - Opening it looks for updates, from every archive apt knows, and lists what
    installing them does: what is updated or added, what has to be removed,
    and how much there is to download.
  - **Update Now** installs all of it, with how far it is, and asks first if
    something is removed. **Stop** is there while it downloads. It goes on
    when Settings is closed, and is picked up again.
  - PackageKit does it, with apt: only signed packages, and configuration
    files that were changed here are kept. An administrator at the screen
    needs no password for it, by a polkit rule of `mfruitos-system` (0.6).
  - After an update of the kernel, the firmware or the desktop, the bar with
    **Restart Now** comes up.
  - General shows how many updates the daily check of `mfruitos-update`
    found, and the list of pages beside General.

- **About**: what computer this is.
  - **Name** can be changed, through `mfruitos-system` as an administrator
    may; it waits for a restart.
  - The model, the memory on the board, the version of mFruit OS and the
    kernel.
  - The processor's **temperature**, and **Throttling**: whether a weak power
    supply or heat slows the computer down, now or earlier, with what helps.
    Both are looked at every three seconds.

- **Storage**: what uses the space on this computer.
  - **How much is in use**, with a bar, is there at once. What uses it is
    counted then, in a thread, and stops when the page is left: **Apps**, the
    packages of the programs on the home screen with those built from the same
    source, `/opt`, `/usr/local` and Flatpak's; **Your Files**, the home
    folder; **Downloaded Packages**, what apt keeps; the **Bin**; and
    **System**, the rest, so that the parts add up. A file with several names
    counts once, links are not followed, and other file systems are left out.
  - Apps opens mFruit Store and Your Files the file manager, through
    `mfruitos-core`.
  - **Clear** removes the packages apt has downloaded, through
    `mfruitos-system` (0.10), which asks for an administrator's password.
    **Empty…** removes what is in the Bin, after a question, and never
    follows a link out of it.
  - **USB drives** that are connected, each with **Eject**, through UDisks: it
    closes every part of the drive and turns it off. One the system runs from
    is not there.

## Files

| File | What |
|---|---|
| `pages.json` | The pages, in their groups, those inside another page too, and the settings on each: IDs, names, glyphs, colours, summaries and the keywords search uses |
| `src/main.cpp` | The program: its command line, the window |
| `src/catalog.*` | `Catalog`: reads and checks `pages.json` |
| `src/search.*` | `SettingsSearch` (a list model) and the matching and ranking; how text is compared is `../common/searchtext.*`, shared with mFruit Store |
| `src/navigator.*` | `Navigator`: which pages are open, the last on top or one at a time; the view follows its signals |
| `src/logging.*` | The log category `mfruit.settings` |
| `src/wifi.*` | `Wifi`: Wi-Fi from NetworkManager on the system bus, and `WifiNetworks`, the networks in range as a list model |
| `../common/polkitask.*` | Asks polkit whether the program may do something, so that it knows a refusal from a password prompt that was put away; shared with mFruit Store |
| `src/wifilogic.*` | What Wi-Fi decides without NetworkManager: security from an access point's flags, a frequency's band, what is wrong with a password, signal bars, one row a name, a new connection's settings, why a join failed |
| `src/bluetooth.*` | `Bluetooth`: adapters, devices, pairing and connecting, from BlueZ on the system bus, and `BluetoothDevices`, a list model |
| `src/bluetoothagent.*` | BlueZ's pairing agent (`org.bluez.Agent1`): what BlueZ asks while a device is being paired |
| `src/bluetoothlogic.*` | What Bluetooth decides without BlueZ: a device's name and status, pairing codes and PINs, why something failed |
| `src/sound.*` | `Sound`: the Sound page's `SoundServer`, and what the list says beside Sound |
| `../common/soundserver.*` | `SoundServer`: outputs, inputs and their volumes, from the sound server through libpulse, and `SoundDevices`, a list model; shared with the shell |
| `../common/soundlogic.*` | What it decides without the server: which devices to offer and what to call them |
| `src/displaysettings.*` | `DisplaySettings`: the Display page's `DisplayServer` |
| `../common/displayserver.*` | `DisplayServer`: the screens, changing them, the question with its countdown, and what is kept, from the compositor through `wlr-output-management`; and `Screens`, a list model; shared with the shell |
| `../common/displaylogic.*` | What it decides without the compositor: the choices for a screen, what to call it, where the others go when one changes size, `kanshi`'s profiles |
| `src/appearancesettings.*` | `AppearanceSettings`: how the desktop looks, from GNOME's settings through `DesktopLook` ([desktop/common](../common), shared with the shell), and `Wallpapers`, a list model |
| `src/ownpicture.*` | The copy of the person's own wallpaper, and the round one of themselves |
| `src/users.*` | `Users`: who can log in and changing them, through `mfruitos-system`, and the person's picture, through AccountsService |
| `src/passwordchange.*` | Changes the person's own password with `passwd`, which asks for the old one |
| `../common/personpicture.*` | Where a person's picture is, if they have one; shared with the login and lock screens |
| `../common/protocols/wlr-output-management-unstable-v1.xml` | The Wayland protocol, from wlroots; `outputprotocol.cmake` makes C code of it |
| `src/rfkill.*` | Lifts rfkill's block on Bluetooth; the same code as the shell's |
| `src/systemsettings.*` | `SystemSettings`: the computer's settings from `mfruitos-system` (`org.mfruitos.System1`), such as the Wi-Fi country, the time zone and the Raspberry Pi's interfaces, its clock, what waits for a restart, restarting, and clearing the packages apt has downloaded |
| `src/timezones.*` | `TimeZones`: the places of the tz database, with their countries, the search and the time there |
| `src/clockstate.*` | `ClockState`: whether the kernel says the clock was set from the network, and whether the computer has a clock of its own |
| `../common/softwareupdates.*` | `SoftwareUpdates`: finding updates and installing them, through PackageKit. Shared with mFruit Store |
| `../common/updatelogic.*` | What it decides without PackageKit: which updates want a restart, their order, and what to say of an error |
| `src/computerinfo.*` | `ComputerInfo`: the model, the memory, the version, the kernel and the temperature, from the kernel's files and os-release |
| `src/computerlogic.*` | What About makes of them: the memory as it is sold, the firmware's flags in words, what a name may be |
| `src/storage.*` | `Storage`: how much is in use and by what, counted in a thread, and emptying the Bin. It runs `dpkg-query`, which only reads |
| `src/storagelogic.*` | What Storage does without the page: sizes in words, how much a folder takes up, which packages are apps, emptying a Bin |
| `src/drives.*` | `Drives`: the USB drives that are connected, and ejecting one, through UDisks on the system bus |
| `src/applauncher.*` | Opens another app through `mfruitos-core`, as the home screen does |
| `../common/packagekit.*`, `../common/packagelogic.*` | `PackageKitTransaction`: one question to PackageKit or one installation, on the system bus, which waits while something else has apt's lock; and what PackageKit's numbers and errors mean. Shared with mFruit Store, as are the next two rows |
| `../common/onewindow.*` | `OneWindow`: the app opened again shows the window there is |
| `../common/qml/` | `StackPage`: a page of the stack, with its slide, the dimming under the page above and the fade under Reduce Motion; `BackSwipe`: the swipe from the left edge that leaves it; `NavigationBar`: the bar with the back button and the title; `ProgressRow`: a row with a bar, or a spinner while how far it is is not known; `InfoRow`: a row that only tells something |
| `src/countries.*`, `src/countrylist.*` | The countries of the tz database's `iso3166.tab`, and `CountryList` for QML, with its search |
| `qml/Main.qml` | The window |
| `qml/SettingsView.qml` | Everything in it: the list and the page side by side, or the stack of pages; the keys |
| `qml/RootPage.qml` | The list and search, also as the sidebar |
| `qml/SidebarRow.qml` | A row of the sidebar |
| `qml/DetailPage.qml` | A page's frame: its heading, its settings, its sheets and alerts, the setting lit up, the swipe back |
| `qml/WifiPage.qml` | Wi-Fi, with its details, password, Other Network and country sheets |
| `qml/NetworkRow.qml` | A network in a list: checkmark, spinner, lock, signal, the (i) button |
| `qml/BluetoothPage.qml` | Bluetooth, with its details, code and PIN sheets |
| `qml/DeviceRow.qml` | A Bluetooth device in a list: its status, a spinner, the (i) button |
| `qml/SoundPage.qml` | Sound: the output, the volume, the input |
| `qml/SliderRow.qml` | A row with a slider, for a volume |
| `qml/ScreenLayout.qml` | Display's Arrangement: the screens drawn to size, to drag |
| `../common/qml/ScreensPicture.qml` | A small picture of an arrangement; shared with the shell |
| `qml/DisplayPage.qml` | Display: how the screens work together, a group for each screen, and the question whether to keep a change |
| `qml/ChoiceSheet.qml` | A sheet with one setting's choices |
| `qml/AccessibilityPage.qml` | Accessibility |
| `qml/KeyboardPage.qml` | Keyboard & Mouse, with its sheet of layouts |
| `qml/NotificationsPage.qml` | Notifications |
| `qml/DesktopDockPage.qml` | Desktop & Dock |
| `src/deskshell.*` | Asks the shell to put the dock and the home screen back |
| `src/notificationapps.*` | The apps that have sent a notification, with their names and icons, and one to try |
| `qml/StepRow.qml` | A row with a slider that goes through a few values, with words at its ends |
| `qml/LockScreenPage.qml` | Lock Screen |
| `qml/LockGate.qml` | What the Lock Screen page shows before the passcode or the password |
| `qml/StartupAppsPage.qml` | Startup Apps, with the sheet to add one |
| `src/startupapps.*` | `StartupApps`: the files of `~/.config/autostart`, and the apps that can be added |
| `qml/DefaultAppsPage.qml` | Default Apps, which offers mFruit Store too |
| `src/defaultapps.*` | `DefaultApps`: which app opens each kind of link and file (GIO, `~/.config/mimeapps.list`), and the apps that can be chosen |
| `qml/AccountHeader.qml` | Who is logged in, at the top of the list |
| `qml/UsersPage.qml`, `qml/AddUserSheet.qml` | Users, with its sheets |
| `qml/PasscodeSheet.qml` | Choosing a passcode, typed twice, or turning it off, with the password |
| `src/passcodesettings.*` | The passcode, through `mfruitos-system` |
| `qml/AppearancePage.qml` | Appearance: light and dark, the accent colours, the wallpapers |
| `qml/ChoiceGrid.qml`, `qml/ChoiceTile.qml` | Choices beside each other, of which one is in use, and one of them |
| `qml/DesktopPreview.qml` | A small picture of the desktop, or of a wallpaper |
| `qml/PictureChooser.qml`, `src/picturefolder.*` | The sheet to choose a picture in, loaded when it is first opened, and the places and folders it shows |
| `qml/DateTimePage.qml` | Date & Time, with its time zone, date and time sheets |
| `qml/RaspberryPiPage.qml` | Raspberry Pi: the interfaces, remote access and how it starts |
| `qml/RestartBar.qml` | The bar with Restart Now, while a change waits for a restart |
| `qml/SoftwareUpdatePage.qml` | Software Update: what there is, installing it, and how far it is |
| `qml/AboutPage.qml` | About, with its name sheet |
| `qml/GeneralPage.qml` | General: the pages inside it |
| `qml/StoragePage.qml` | Storage: what uses the space, the Bin, and the USB drives |
| `qml/SpaceRow.qml` | How much is in use, in words and as a bar in colours |
| `qml/ActionRow.qml` | A row that tells something, with a button for it at its end |
| `qml/InfoButton.qml` | The (i) at the end of a row, which opens the details |
| `qml/NumberColumn.qml` | A number with a button above and one below it, for a date or a time |
| `qml/EntryField.qml` | A field for a name or a password on a sheet |
| `qml/FieldsForm.qml` | The texts and fields of a sheet, which scroll to the field typed into |
| `../common/qml/typing.js` | What a key types, for lists with a search field; shared with mFruit Store |
| `src/keyboardwatch.*` | Whether squeekboard shows, from the session bus |
| `org.mfruitos.Settings.desktop`, `org.mfruitos.Settings.svg` | The desktop file and the icon |
| `mfruit-settings.1` | The manual page |
| `tests/tst_settings.cpp` | Unit tests (Qt Test): the catalog, search, the navigator |
| `tests/tst_wifilogic.cpp` | Unit tests: `WifiLogic`, the countries, the networks model changing row by row |
| `tests/tst_wifi.cpp` | `Wifi` and `SystemSettings` against the stand-ins (`tests/mockbus.*`): python-dbusmock's NetworkManager, polkit, and a `mfruitos-system` that keeps the settings it is given, on a private bus that plays the system bus |
| `tests/tst_bluetoothlogic.cpp` | Unit tests: `BluetoothLogic` |
| `tests/tst_bluetooth.cpp` | `Bluetooth` and its agent against `tests/mockbluez.*`, a stand-in for BlueZ on that bus that holds a pairing open and asks the agent for codes, which python-dbusmock's cannot |
| `tests/tst_soundlogic.cpp` | Unit tests: `SoundLogic` |
| `tests/tst_sound.cpp` | `Sound` against `../common/tests/mocksound.*`, a PulseAudio of the tests' own, in a folder of its own, with outputs and inputs that do nothing |
| `tests/tst_displaylogic.cpp` | Unit tests: `DisplayLogic` |
| `tests/tst_display.cpp` | `DisplaySettings` against `../common/tests/mockscreens.*`, a Wayland compositor of the tests' own that has only this protocol and screens that are not there, and a stand-in for systemd; and the real `kanshi` on that compositor, with what Settings kept |
| `tests/tst_accessibility.cpp` | `AccessChoices` and `ScreenKeyboard` against GNOME's settings in memory |
| `tests/tst_inputs.cpp` | `InputChoices` against GNOME's settings in memory, and `KeyboardLayouts` with a list of its own and the one installed |
| `tests/tst_notificationchoices.cpp` | `NotificationChoices` against GNOME's settings in memory |
| `tests/tst_deskchoices.cpp` | `DeskChoices` against the settings in memory |
| `tests/tst_deskshell.cpp` | `DeskShell` with a stand-in for the shell on a private session bus |
| `tests/tst_users.cpp` | `Users` against `tests/mockpeople.*`, a stand-in for `mfruitos-system` and AccountsService, and `PasswordChange` with a stand-in for `passwd` |
| `tests/tst_startupapps.cpp` | `StartupApps` with desktop files of the test's own |
| `tests/tst_defaultapps.cpp` | `DefaultApps` with desktop files and lists of the test's own |
| `tests/tst_notificationapps.cpp` | `NotificationApps` with desktop files of the test's own, and a stand-in for the shell on a private session bus |
| `tests/tst_appearance.cpp` | `AppearanceSettings` and the copy of a picture against `tests/mocklook.*`: GNOME's settings in memory, and folders of the tests' own |
| `tests/tst_clock.cpp` | `WallClock`: 12 and 24 hours in many regions, waking when the clock is set, and a time zone that is replaced |
| `tests/tst_datetime.cpp` | The time zones and their search, `ClockState`, and setting the clock through the stand-in for `mfruitos-system` |
| `tests/tst_computer.cpp` | `computerlogic`, and `ComputerInfo` against `tests/mockcomputer.h`, files that stand for a Raspberry Pi 4's |
| `tests/tst_system.cpp` | What waits for a restart, restarting, and the firmware's flags, through the stand-in for `mfruitos-system` |
| `tests/tst_updatelogic.cpp` | Unit tests: `updatelogic` |
| `tests/tst_updates.cpp` | `SoftwareUpdates` against `tests/mockpackagekit.*`, a stand-in for PackageKit that installs nothing and goes step by step as the test says |
| `tests/tst_storagelogic.cpp` | Unit tests: `StorageLogic`, on folders of the tests' own with hard links, links out of them and folders that cannot be read |
| `tests/tst_storage.cpp` | `Storage` on such folders (`tests/mockplaces.*`) with a stand-in for `dpkg-query`, and `Drives` against `tests/mockudisks.*`, a stand-in for UDisks with drives that are not there |
| `tests/tst_qml.cpp`, `tests/qml/tst_*.qml` | The window with the mouse, the keyboard and a finger, and each page against the same stand-ins (Qt Quick Test, off screen) |

The window's Wayland app ID is `org.mfruitos.Settings`, the desktop file's
name, so the dock matches its window to its icon.

## Build and test

It needs Qt 6.8 (as Debian Trixie ships it), GLib, libpulse, libwayland (with
`wayland-scanner`) and, for the QML tests and `qmllint`, the folder that holds
the MFruit module. The D-Bus tests need `dbus-daemon` and `python3-dbusmock`,
the sound tests `pulseaudio` and `pactl`, one of the screen tests `kanshi`,
and skip without them; the tests never reach the computer's own system bus,
its sound, its screens or its settings.

```sh
cmake -S desktop/settings -B build/settings -DMFRUITOS_QML_IMPORT_PATH=$PWD/desktop/themes
cmake --build build/settings && ctest --test-dir build/settings
```

`QT_LOGGING_RULES=mfruit.settings.debug=true` logs each page shown, each
search with what it found, what Wi-Fi sees and does (the networks in
range by name, the network joined, each join, Auto-Join), what Bluetooth does (how
many devices, never a pairing code), what PackageKit found and how an
installation ended, what the sound server says (the
output and input in use, and how loud), what the compositor says of each
screen and what is chosen on Appearance (never the name of a person's
picture), as the session and device tests read them.
