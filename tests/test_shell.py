"""mfruit-shell's source: the status bar, the dock, the home screen,
search, the app switcher, Control Centre and notifications. The C++ and the QML have their own tests (desktop/shell/tests/, run
by the package build) and the whole shell runs in labwc in
tests/test_session_dpkg.py; this checks what holds the pieces together."""

import json
import re
import xml.etree.ElementTree as ET
from configparser import ConfigParser
from pathlib import Path

REPO = Path(__file__).resolve().parent.parent
SHELL = REPO / "desktop" / "shell"
PACKAGE = REPO / "packages" / "mfruitos-shell"
GLYPH = REPO / "desktop" / "themes" / "MFruit" / "Glyph.qml"
PROTOCOL = SHELL / "protocols" / "wlr-foreign-toplevel-management-unstable-v1.xml"
CMAKE = (SHELL / "CMakeLists.txt").read_text()


def cmake_list(pattern):
    """The words of the first CMake list that `pattern` (a regex with one
    group) finds."""
    match = re.search(pattern, CMAKE, re.S)
    assert match, pattern
    return match.group(1).split()


def test_every_qml_file_is_installed_and_linted():
    files = sorted(p.name for p in SHELL.glob("*.qml"))
    scripts = sorted(p.name for p in SHELL.glob("*.js"))
    # Settings has ScreensPicture.qml too, and the login and lock screens the
    # others: here they are links.
    shared = {name: f"login/{name}" for name in ("LinkButton.qml", "PasscodePane.qml", "PasswordField.qml",
                                                 "WaitPane.qml")}
    shared["ScreensPicture.qml"] = "ScreensPicture.qml"
    assert sorted(shared) == [f for f in files if (SHELL / f).is_symlink()]
    for name, path in shared.items():
        assert (SHELL / name).resolve() == REPO / "desktop" / "common" / "qml" / path
    installed = re.search(r"set\(shell_qml ([^)]*)\)", re.sub(r"#.*", "", CMAKE)).group(1).split()
    assert sorted(installed) == sorted(
        [f for f in files if f not in shared] + scripts + [f'"${{common_dir}}/qml/{f}"' for f in shared.values()])
    # Strict lint for all but ShellWindow.qml, which has its own test.
    linted = cmake_list(r"foreach\(file ([^)]*)\)")
    assert sorted(linted + ["ShellWindow.qml"]) == files
    assert "add_test(NAME qmllint-ShellWindow.qml" in CMAKE


def test_the_home_screen_and_the_dock_share_one_icon_size():
    # One rule (sizes.js) for an app's icon on the home screen and in the
    # dock, so the two match until a person chooses another size for one.
    assert ".pragma library" in (SHELL / "sizes.js").read_text()
    for name, line in (("Dock.qml", "readonly property int screenIconSize: Math.round(Sizes.appIcon(screenWidth, screenHeight) * iconScale)"),
                       ("HomeScreen.qml", "readonly property int iconSize: Math.round(Sizes.appIcon(width, height) * iconScale)")):
        qml = (SHELL / name).read_text()
        assert 'import "sizes.js" as Sizes' in qml, name
        assert line in qml, name
        assert "property real iconScale: 1\n" in qml, name


def test_every_source_file_is_built():
    listed = set(re.findall(r"\bsrc/(\w+\.(?:h|cpp))\b", CMAKE))
    assert listed == {p.name for p in (SHELL / "src").iterdir()}


def test_the_protocol_is_the_one_the_code_binds():
    root = ET.parse(PROTOCOL).getroot()
    assert root.get("name") == "wlr_foreign_toplevel_management_unstable_v1"
    versions = {i.get("name"): int(i.get("version")) for i in root.iter("interface")}
    assert versions == {"zwlr_foreign_toplevel_manager_v1": 3, "zwlr_foreign_toplevel_handle_v1": 3}
    assert "QWaylandClientExtensionTemplate<ToplevelManager>(3)" in (SHELL / "src" / "windows.cpp").read_text()
    # It is not ours: debian/copyright gives its own licence.
    copyright = (PACKAGE / "debian" / "copyright").read_text()
    assert f"Files: shell/protocols/{PROTOCOL.name}\nCopyright: 2018 Ilia Bozhinov\nLicense: HPND-sell-variant" \
        in copyright
    assert "\nLicense: HPND-sell-variant\n Permission to use, copy, modify, distribute, and sell" in copyright


def test_shell_conf_pins_what_the_code_pins_without_it():
    config = ConfigParser()
    config.read(SHELL / "shell.conf")
    pinned = [app.strip() for app in config["Dock"]["pinned"].split(",")]
    code = (SHELL / "src" / "pinned.cpp").read_text()
    body = code.split("Pinned::defaults()", 1)[1].split("\n}", 1)[0]
    assert re.findall(r'u"([^"]+\.desktop)"_s', body) == pinned
    # Raspberry Pi OS's file manager, browsers, terminal and editors.
    assert {"pcmanfm.desktop", "chromium.desktop", "lxterminal.desktop", "org.thonny.Thonny.desktop"} <= set(pinned)


def test_shell_uses_glyphs_that_exist():
    names = set(re.findall(r"^        (\w+): \{$", GLYPH.read_text(), re.M))
    used = set()
    for path in SHELL.glob("*.qml"):
        text = path.read_text()
        # Glyph { name: ... } (StatusBar.qml picks one with expressions) ...
        for block in re.findall(r"\bGlyph \{(.*?)\n\s*\}", text, re.S):
            for line in re.findall(r"^\s*name: (.+)$", block, re.M):
                used |= set(re.findall(r'"(\w+)"', line))
        # ... and the components' glyph properties (ControlCentreTile,
        # NotificationBanner, Slider).
        used |= set(re.findall(r'^\s*(?:glyph|startGlyph|endGlyph): "(\w+)"$', text, re.M))
    assert {"wifi", "bluetooth", "moon", "sun", "speakerSlash", "bell", "xmark"} <= used
    assert used <= names, used - names


def test_status_sources_poll_nothing():
    # Each follows signals (D-Bus), events (the sound server) or the
    # kernel's notifications (the low-voltage alarm): no timers.
    for name in ("network", "bluetooth", "power", "volume"):
        code = (SHELL / "src" / f"{name}.cpp").read_text() + (SHELL / "src" / f"{name}.h").read_text()
        for word in ("QTimer", "startTimer", "sleep(", "QElapsedTimer"):
            assert word not in code, (name, word)
    assert "Timer" not in (SHELL / "StatusBar.qml").read_text()
    # The clock wakes once a minute, at the minute, and when the clock is
    # set, with the kernel's timer: QML has none.
    assert "Timer {" not in (SHELL / "Main.qml").read_text()
    clock = (REPO / "desktop" / "common" / "wallclock.cpp").read_text()
    assert "TFD_TIMER_ABSTIME | TFD_TIMER_CANCEL_ON_SET" in clock
    for word in ("QTimer", "startTimer", "sleep("):
        assert word not in clock, word


def test_shell_surfaces_are_layer_surfaces():
    # The background is over what PCManFM draws by itself on the background
    # layer when a screen comes or goes.
    for qml, scope, layer in (("Background.qml", "mfruit-shell-background", "BottomLayer"),
                              ("StatusBar.qml", "mfruit-shell-status-bar", "TopLayer"),
                              ("Dock.qml", "mfruit-shell-dock", "BottomLayer"),
                              ("DockFront.qml", "mfruit-shell-dock-front", "TopLayer"),
                              ("HomeFolder.qml", "mfruit-shell-folder", "TopLayer"),
                              ("StatusMenu.qml", "mfruit-shell-menu", "OverlayLayer"),
                              ("Search.qml", "mfruit-shell-search", "OverlayLayer"),
                              ("Switcher.qml", "mfruit-shell-switcher", "OverlayLayer"),
                              ("ControlCentre.qml", "mfruit-shell-control-centre", "OverlayLayer"),
                              ("NotificationCentre.qml", "mfruit-shell-notification-centre", "OverlayLayer"),
                              ("Banners.qml", "mfruit-shell-banners", "OverlayLayer"),
                              ("PasswordPrompt.qml", "mfruit-shell-password", "OverlayLayer")):
        text = (SHELL / qml).read_text()
        assert text.split("{", 1)[0].rstrip().endswith("ShellWindow"), qml
        assert f'scope: "{scope}"' in text and f"layer: ShellWindow.{layer}" in text, qml
    # The status bar keeps maximised apps clear of it. The dock reserves
    # nothing unless it was chosen to be always visible: maximised apps reach
    # the bottom edge, over the dock on the desktop. The one in front comes over them when brought forward, and
    # with no window showing takes no input.
    assert "exclusiveZone: height" in (SHELL / "StatusBar.qml").read_text()
    assert "exclusiveZone: reserves ? dockHeight : 0" in (SHELL / "Dock.qml").read_text()
    # The one in front never reserves; it lies over the other one's space.
    front = (SHELL / "DockFront.qml").read_text()
    assert "exclusiveZone: dock.reserves ? -1 : 0" in front
    assert "front: true" in front and "root.dock.showing === Windows.Maximised && !root.dock.reserves ? DockShelf.Hide" in front
    # By what shows on its own screen, not on any.
    assert "Windows.showingOn(Screen.name)" in (SHELL / "Dock.qml").read_text() and "Windows.showing " not in front
    assert "active: shelf.mode !== DockShelf.Rest" in front
    # Search is over everything and takes the keyboard while it shows.
    for qml in ("Search.qml", "Switcher.qml", "ControlCentre.qml", "NotificationCentre.qml"):
        text = (SHELL / qml).read_text()
        assert "ShellWindow.ExclusiveKeyboard" in text and "exclusiveZone: -1" in text, qml
        assert "visible: false" in text, qml
    # Banners sit under the status bar, over apps, and leave the keyboard to
    # them; they are there only while there is one to show.
    banners = (SHELL / "Banners.qml").read_text()
    assert "edges: ShellWindow.TopEdge | ShellWindow.RightEdge\n" in banners and "exclusiveZone: 0" in banners
    assert "keyboard: ShellWindow.NoKeyboard" in banners and "visible: hasScreen && stack.busy" in banners
    # They take clicks where the cards are, not beside them, and make way for
    # Notification Centre, which is in the same place.
    # The blur stays: a card destroyed after it crashes Qt Quick Shapes.
    assert "active: root.used\n" in banners and "used = false" not in banners
    assert "InputRegion {" in banners and "active: stack.inputRect.height > 0" in banners
    main = (SHELL / "Main.qml").read_text()
    assert "covered: shell.notificationCentre.showing" in main
    # Notification Centre dims nothing, and lets go of the keyboard and the
    # clicks when it closes, before it has slid out.
    centre = (SHELL / "NotificationCentre.qml").read_text()
    assert "scrim" not in centre and "active: root.showing" in centre
    assert "keyboard: showing ? ShellWindow.ExclusiveKeyboard : ShellWindow.NoKeyboard" in centre
    # The password prompt takes the keyboard too, and shows only while someone
    # is asked. The compositor keeps it clear of the on-screen keyboard, which
    # it is typed on without another: its exclusive zone is 0, not -1.
    prompt = (SHELL / "PasswordPrompt.qml").read_text()
    assert "keyboard: ShellWindow.ExclusiveKeyboard" in prompt and "exclusiveZone: 0" in prompt
    assert "visible: hasScreen && PasswordAgent.asking" in prompt
    # An open folder is over the apps too, under the status bar and clear of
    # the on-screen keyboard. It takes the keyboard (Escape, and its name)
    # and the taps only while it is open, not while it fades away, and there
    # is no surface at all without a folder.
    folder = (SHELL / "HomeFolder.qml").read_text()
    assert "exclusiveZone: 0" in folder
    assert "keyboard: open ? ShellWindow.ExclusiveKeyboard : ShellWindow.NoKeyboard" in folder
    assert "visible: home !== null && home.folderShown" in folder
    assert "InputRegion {" in folder and "active: root.open" in folder
    # The home screen itself never takes the keyboard.
    for qml in ("Background.qml", "StatusBar.qml", "Dock.qml", "DockFront.qml"):
        assert "keyboard:" not in (SHELL / qml).read_text(), qml
    # ShellWindow's names are LayerShellQt's values.
    window = (SHELL / "ShellWindow.qml").read_text()
    assert "NoKeyboard = 0" in window and "ExclusiveKeyboard = 1" in window and "OnDemandKeyboard = 2" in window
    assert "LayerShell.Window.keyboardInteractivity: keyboard" in window


def test_keys_call_the_shells_service():
    # labwc's keybinds (mfruitos-session) name the service, object, interface
    # and method that ShellService exports.
    rc = ET.parse(REPO / "desktop" / "session" / "labwc" / "rc.xml").getroot()
    binds = {k.get("key"): k for k in rc.find("keyboard").findall("keybind")}
    service = (SHELL / "src" / "shellservice.cpp").read_text() + (SHELL / "src" / "shellservice.h").read_text()
    methods = {}
    for key in ("Super_L", "Super_R", "A-Tab", "A-S-Tab", "W-Tab", "W-s", "W-p", "W-n"):
        bind = binds[key]
        # Super on its own on release, and so not when Super was half of a
        # shortcut; the others on press.
        assert bind.get("onRelease") == ("yes" if key.startswith("Super") else None), key
        [action] = bind.findall("action")
        assert action.get("name") == "Execute"
        words = action.get("command").split()
        assert words[:3] == ["busctl", "--user", "call"], words
        name, path, interface, method = words[3:]
        assert f'u"{name}"_s' in service and f'u"{path}"_s' in service, (name, path)
        assert f'Q_CLASSINFO("D-Bus Interface", "{interface}")' in service
        assert f"Q_SCRIPTABLE void {method}()" in service
        methods[key] = method
    assert methods == {"Super_L": "ToggleSearch", "Super_R": "ToggleSearch", "A-Tab": "NextWindow",
                       "A-S-Tab": "PreviousWindow", "W-Tab": "ToggleSwitcher", "W-s": "ToggleControlCentre",
                       "W-p": "ToggleScreens", "W-n": "ToggleNotifications"}
    assert [a.get("name") for a in binds["W-d"].findall("action")] == ["ToggleShowDesktop"]


def test_apps_with_one_window_ask_for_it_as_the_shell_offers():
    """Settings, mFruit Store and GPIO & Sensors have one window, which only the
    shell can bring forward: the call in desktop/common/onewindow.cpp is a method of the shell's."""
    service = (SHELL / "src" / "shellservice.cpp").read_text() + (SHELL / "src" / "shellservice.h").read_text()
    asks = (REPO / "desktop" / "common" / "onewindow.cpp").read_text()
    for name in ("org.mfruitos.Shell", "/org/mfruitos/Shell"):
        assert f'u"{name}"_s' in service and f'u"{name}"_s' in asks, name
    assert 'createMethodCall(shellName, shellPath, shellName, u"ShowApp"_s)' in asks
    assert "Q_SCRIPTABLE bool ShowApp(const QString &desktopId);" in service
    # It asks by its desktop file, which has the app's name.
    assert 'show << QString(m_app + u".desktop"_s);' in asks
    for folder in ("desktop/settings", "applications/mfruit-store", "applications/mfruit-processing",
                   "applications/gpio-sensors"):
        main = (REPO / folder / "src" / "main.cpp").read_text()
        [app] = re.findall(r'OneWindow one\(u"([^"]+)"_s', main)
        assert (REPO / folder / f"{app}.desktop").is_file(), app


def test_home_json_folders_name_real_categories():
    rules = json.loads((SHELL / "home.json").read_text())
    assert rules["version"] == 1 and set(rules) == {"version", "folders"}
    # Main and additional categories of the Desktop Menu Specification.
    known = {"AudioVideo", "Audio", "Video", "Development", "Education", "Game", "Graphics", "Network",
             "Office", "Science", "Settings", "System", "Utility"}
    for folder in rules["folders"]:
        assert folder["name"] and set(folder["categories"]) <= known, folder
    assert "install(FILES home.json DESTINATION \"${CMAKE_INSTALL_FULL_SYSCONFDIR}/xdg/mfruitos\")" in CMAKE
    # The code reads it from the XDG config directories, and saves the
    # person's layout in theirs.
    code = (SHELL / "src" / "homelayout.cpp").read_text()
    assert "QStandardPaths::GenericConfigLocation" in code and 'u"mfruitos/home.json"_s' in code
    assert "QSaveFile" in code


def luminance(colour):
    parts = [int(colour[i:i + 2], 16) / 255 for i in (1, 3, 5)]
    red, green, blue = [p / 12.92 if p <= 0.03928 else ((p + 0.055) / 1.055) ** 2.4 for p in parts]
    return 0.2126 * red + 0.7152 * green + 0.0722 * blue


def contrast(one, other):
    light, dark = sorted((luminance(one), luminance(other)), reverse=True)
    return (light + 0.05) / (dark + 0.05)


def test_terminal_colours_read_well():
    # The files Apps::launchEnvironment names, installed with the shell.
    assert "install(FILES terminal-light.xresources terminal-dark.xresources" in CMAKE
    for name in ("light", "dark"):
        text = (SHELL / f"terminal-{name}.xresources").read_text()
        values = dict(re.findall(r"^\*(\w+): (\S+)$", text, re.M))
        assert set(values) == {"bg", "fg", "cr", "border"} | {f"color{i}" for i in range(16)}, name
        background = values["bg"]
        assert (luminance(background) > 0.5) == (name == "light")
        assert contrast(values["fg"], background) >= 7
        # The cursor is in the accent, and nothing else is but Processing's
        # own: another accent takes its place wherever it is (Apps).
        assert values["cr"] == {"light": "#b94d00", "dark": "#ff9a3c"}[name]
        assert set(re.findall(rf"^(\S+): {values['cr']}$", text, re.M)) - {"*cr"} \
            == {"htop*color6", "htop*color14"}, name
        # Text in every colour but black on the background (WCAG AA), and
        # black text on green and on cyan, htop's header and chosen line.
        for i in range(1, 16):
            assert contrast(values[f"color{i}"], background) >= 4.5, (name, i)
        for i in (2, 6):
            assert contrast(values["color0"], values[f"color{i}"]) >= 4, (name, i)
        # Processing's own: htop writes labels and bars in cyan and green, and
        # in black on a band of each. All of it reads as well (WCAG AA), and
        # its red still stands out from them.
        own = dict(re.findall(r"^htop\*(\w+): (#[0-9a-f]{6})$", text, re.M))
        assert set(own) <= set(values) and {"color2", "color5", "color6"} <= set(own), name
        assert text.count("htop*") == len(own), name
        used = values | own
        for i in (*range(1, 7), *range(9, 15)):
            assert contrast(used[f"color{i}"], background) >= 4.5, (name, i)
        for i in (2, 6):
            assert contrast(used["color0"], used[f"color{i}"]) >= 4.5, (name, i)
        assert len({used[f"color{i}"] for i in (1, 2, 3, 6)}) == 4, name


def test_build_version_is_the_changelogs():
    version = re.search(r"project\(mfruitos-shell VERSION (\S+)", CMAKE).group(1)
    assert (PACKAGE / "debian" / "changelog").read_text().startswith(f"mfruitos-shell ({version}) ")


def test_qml_tests_run_offscreen_in_the_build():
    for test in ("home", "homefolder", "search", "switcher", "controlcentre", "notifications", "dock", "dockmenu",
                 "statusbar", "entrance", "password", "powerchoices", "powerquestion"):
        assert (SHELL / "tests" / "qml" / f"tst_{test}.qml").exists(), test
    assert "add_test(NAME qml COMMAND tst_qml)" in CMAKE
    assert "QT_QPA_PLATFORM=offscreen;QT_QUICK_BACKEND=software" in CMAKE
    names = cmake_list(r"foreach\(name ([^)]*)\)")
    assert names == ["apps", "home", "notifications", "quiethours", "controls", "inputsettings", "windowsettings", "icons", "password", "screensound",
                     "speakersound", "rest", "locker", "windows", "startupapps"]
    for name in names:
        assert (SHELL / "tests" / f"tst_{name}.cpp").exists(), name
    for name in ("hatbutton", "securitywarnings"):
        assert f"add_test(NAME {name} COMMAND tst_{name})" in CMAKE


def test_control_centre_and_the_sound_menu_offer_the_same_devices():
    # The list, and the server's devices behind it, are Settings' too: the
    # names are the same everywhere (desktop/common/soundlogic.cpp).
    for name in ("ControlCentre.qml", "StatusMenu.qml"):
        text = (SHELL / name).read_text()
        for line in ("outputs: Volume.outputs", "inputs: Volume.inputs",
                     "onOutputChosen: device => Volume.chooseOutput(device)",
                     "onInputChosen: device => Volume.chooseInput(device)"):
            assert line in text, (name, line)
    for name in ("ControlCentrePanel.qml", "StatusMenuPanel.qml"):
        assert (SHELL / name).read_text().count("SoundList {") == 2, name
    # The build's test uses a sound server of its own, never the computer's.
    assert "MockSound::isolate();" in (SHELL / "tests" / "tst_volume.cpp").read_text()
    assert "add_test(NAME volume COMMAND tst_volume)" in CMAKE


def test_apps_get_the_sessions_qt_settings_back():
    # The launcher sets QT_QPA_PLATFORM and drops QT_QPA_PLATFORMTHEME for
    # the shell, after keeping the session's values for the apps it starts.
    # Apps::appEnvironment puts them back (tst_apps checks how).
    launcher = (SHELL / "mfruit-shell").read_text()
    for name in ("QT_QPA_PLATFORM", "QT_QPA_PLATFORMTHEME"):
        keep = f'export MFRUIT_SESSION_{name}="${{{name}-}}"'
        assert keep in launcher, keep
    assert launcher.index("MFRUIT_SESSION_QT_QPA_PLATFORMTHEME") < launcher.index("unset QT_QPA_PLATFORMTHEME")
    code = (SHELL / "src" / "apps.cpp").read_text()
    assert 'u"MFRUIT_SESSION_"_s + name' in code
    assert '{u"QT_QPA_PLATFORM"_s, u"QT_QPA_PLATFORMTHEME"_s}' in code


def test_the_desktop_comes_in_as_one():
    # One Entrance per screen, for all three surfaces (tst_entrance); it
    # starts once each has drawn and the wallpaper and the icons have their
    # pictures.
    main = (SHELL / "Main.qml").read_text()
    ready = main.split("ready: ", 1)[1].split("onDoneChanged", 1)[0]
    assert re.findall(r"perScreen\.(\w+\.\w+)", ready) == ["background.drawn", "statusBar.drawn", "dock.drawn",
                                                           "background.loaded", "statusBar.loaded", "dock.loaded"]
    # Each has the wallpaper, the bar and the dock a blurred one.
    assert "readonly property bool loaded: wallpaper.settled" in (SHELL / "Background.qml").read_text()
    for qml in ("StatusBar.qml", "Dock.qml"):
        assert re.search(r"property (?:alias|bool) loaded: .*blurred\.settled", (SHELL / qml).read_text()), qml
    assert main.count("entrance: perScreen.entrance") == 3
    # The same black over each, so all of the screen is as bright as the rest
    # at any moment; the dock, which has round, soft edges, is darkened by as
    # much, and only until it is in place.
    for qml in ("Background.qml", "StatusBar.qml"):
        assert re.search(r'color: "black"\s+opacity: root\.entrance\.cover\s+visible: opacity > 0',
                         (SHELL / qml).read_text()), qml
    dock = (SHELL / "Dock.qml").read_text()
    assert "layer.enabled: !root.entrance.done" in dock
    assert re.search(r'colorizationColor: "black"\s+colorization: root\.entrance\.cover', dock)
    for qml in ("Background.qml", "StatusBar.qml", "Dock.qml"):
        assert "FirstFrame {" in (SHELL / qml).read_text(), qml
    # Only the dock moves as well, up from the bottom edge.
    assert "(1 - root.entrance.place) * hiddenOffset" in dock
    for qml in ("Background.qml", "StatusBar.qml"):
        assert "entrance.place" not in (SHELL / qml).read_text(), qml
    entrance = (SHELL / "Entrance.qml").read_text()
    assert len(re.findall(r"^\s+(?:NumberAnimation|Spring|SpringAnimation) \{", entrance, re.M)) == 1
    # Nothing shows before it: the session no longer puts up a wallpaper of
    # its own first.
    assert not (SHELL / "src" / "splash.h").exists()


def test_apps_start_in_scopes_of_their_own():
    # So they live on when the shell is restarted, and systemd can tell them
    # apart.
    code = (SHELL / "src" / "apps.cpp").read_text()
    for part in ('u"--user"_s', 'u"--scope"_s', 'u"--slice=app.slice"_s', 'u"--unit=app-mfruit-'):
        assert part in code, part


def test_package_builds_the_shell_with_cmake():
    control = (PACKAGE / "debian" / "control").read_text()
    assert "Architecture: any" in control and "${shlibs:Depends}" in control
    # Banners that slide in from the right are mfruitos-theme 0.16's, and an
    # older desktop theme would leave GTK apps without the theme that the
    # shell names.
    assert re.search(r"mfruitos-theme \(>= 0\.16\)", control)
    assert re.search(r"^Breaks:.*?mfruitos-desktop-theme \(<< 0\.6\)", control, re.M | re.S)
    for build in ("cmake", "gsettings-desktop-schemas", "libasound2-dev", "libglib2.0-dev", "libpulse-dev",
                  "libudev-dev", "qt6-base-dev", "qt6-base-private-dev", "qt6-declarative-dev", "qt6-wayland-dev",
                  "qt6-wayland-dev-tools", "qt6-wayland-private-dev",
                  # Its plugin, for the test of when text is typed.
                  "qt6-wayland <!nocheck>",
                  "qml6-module-org-kde-layershell", "qml6-module-qttest"):
        assert re.search(rf"^\s+{re.escape(build)},?$", control.split("\n\n", 1)[0], re.M), build
    rules = (PACKAGE / "debian" / "rules").read_text()
    assert "--buildsystem=cmake --sourcedirectory=shell" in rules
    assert not (PACKAGE / "Makefile").exists()
    # The shell's QML needs what mfruitos-theme 0.6 added (AppIcon's letter
    # for an app with no picture): it depends on that version, or a later
    # one the theme's changelog has.
    changelog = (REPO / "packages" / "mfruitos-theme" / "debian" / "changelog").read_text()
    versions = re.findall(r"^mfruitos-theme \(([^)]+)\)", changelog, re.M)
    needed = re.search(r"mfruitos-theme \(>= ([^)]+)\)", control).group(1)
    assert needed in versions and versions.index(needed) <= versions.index("0.6"), needed
