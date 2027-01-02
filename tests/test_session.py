"""mfruitos-session and mfruitos-shell: labwc's mFruit OS configuration, the
systemd user units, the session script (with a stand-in labwc), and the
greeter's boot-to-desktop (with a stand-in systemctl).

tests/session/run.sh runs the real thing, on Raspberry Pi OS Lite in a
container: tests/test_session_dpkg.py."""

import os
import pty
import re
import socket
import subprocess
import xml.etree.ElementTree as ET
from configparser import ConfigParser
from fnmatch import fnmatch
from pathlib import Path

import pytest

REPO = Path(__file__).resolve().parent.parent
SESSION = REPO / "desktop" / "session"
SHELL = REPO / "desktop" / "shell"
GREETER = REPO / "desktop" / "greeter"


def unit(path):
    """A systemd unit file as {section: {key: [values]}}."""
    sections = {}
    current = None
    for line in Path(path).read_text().splitlines():
        line = line.strip()
        if not line or line.startswith("#"):
            continue
        if line.startswith("["):
            current = sections.setdefault(line.strip("[]"), {})
            continue
        key, _, value = line.partition("=")
        current.setdefault(key, []).extend(value.split() if key in ("After", "Wants", "WantedBy", "BindsTo",
                                                                     "PartOf", "Requisite") else [value])
    return sections


# labwc ----------------------------------------------------------------------

def rc():
    return ET.parse(SESSION / "labwc" / "rc.xml").getroot()


def on_a_built_in_screen(check):
    """The actions of an If that asks for a built-in screen, by the names that
    isBuiltIn in desktop/common/displaylogic.cpp goes by."""
    assert check.get("name") == "If" and check.find("else") is None
    queries = [q.attrib for q in check.findall("query")]
    assert all(set(q) == {"monitor"} for q in queries), queries
    screens = {q["monitor"] for q in queries}
    assert screens == {"DSI-1", "DSI-2", "eDP-1", "LVDS-1"}
    source = (REPO / "desktop/common/displaylogic.cpp").read_text()
    source = source[source.index("bool isBuiltIn("):]
    kinds = re.findall(r'startsWith\(u"(\w+-)"_s\)', source[:source.index("\n}")])
    assert {s.rstrip("0123456789") for s in screens} == set(kinds)
    return check.find("then").findall("action")


def test_a_held_key_and_a_double_click_go_as_settings_shows():
    """Until something is chosen, Settings' Keyboard & Mouse page shows
    GNOME's defaults: labwc has the same ones."""
    schema = ET.parse(REPO / "desktop/common/tests/schemas/org.mfruitos.test.gschema.xml").getroot()

    def default(name, key):
        [found] = [s for s in schema.iter("schema") if s.get("id") == f"org.gnome.desktop.peripherals.{name}"]
        [value] = [k.findtext("default") for k in found.findall("key") if k.get("name") == key]
        return int(value.replace("uint32", ""))

    keyboard, mouse = rc().find("keyboard"), rc().find("mouse")
    assert int(keyboard.findtext("repeatRate")) == round(1000 / default("keyboard", "repeat-interval"))
    assert int(keyboard.findtext("repeatDelay")) == default("keyboard", "delay")
    assert int(mouse.findtext("doubleClickTime")) == default("mouse", "double-click")


def test_apps_open_as_windows_and_in_full_screen_on_a_built_in_screen():
    rules = rc().find("windowRules").findall("windowRule")
    # Every app (identifier="*"), but only normal windows: labwc calls a
    # native window with a parent or a fixed size a dialog.
    assert rules[0].attrib == {"identifier": "*", "type": "normal"}
    [check] = rules[0].findall("action")
    # Settings has a size of its own (desktop/settings/src/settingswindow.h).
    # Its app ID is its desktop file's name.
    assert check.get("name") == "If" and check.find("then") is None
    assert [q.attrib for q in check.findall("query")] == [{"identifier": "org.mfruitos.Settings"}]
    assert (REPO / "desktop" / "settings" / "org.mfruitos.Settings.desktop").is_file()
    [screen] = check.find("else").findall("action")
    assert [a.attrib for a in on_a_built_in_screen(screen)] == [{"name": "Maximize"}]
    # No other rule catches Settings.
    others = [r.get("identifier") for r in rules[1:]]
    assert not [i for i in others if fnmatch("org.mfruitos.settings", i.lower())], others


@pytest.mark.parametrize("folder", ["mfruit-store", "mfruit-processing"])
def test_our_apps_open_at_their_own_size(folder):
    """They asked to be maximised themselves once. labwc 0.20.2 knows no size
    to go back to for such a window."""
    assert "Maximized" not in (REPO / "applications" / folder / "src" / "main.cpp").read_text()


@pytest.mark.parametrize("window_class", ["Zutty", "XTerm", "UXTerm", "KOI8RXTerm", "Thonny"])
def test_x11_apps_that_name_no_window_type(window_class):
    """The terminals (Command, and apps that run in it) and Thonny set no window
    type, so for labwc their windows are not "normal" ones. A rule by their
    window class puts them in full screen on a built-in screen, but not their
    dialogs. Debian's x-terminal-emulator may be any of xterm's wrappers, each
    with a class of its own."""
    rules = rc().find("windowRules").findall("windowRule")
    # labwc matches with globs, in any case (labwc-config(5)).
    [rule] = [r for r in rules if r.get("identifier") != "*"
              and fnmatch(window_class.lower(), r.get("identifier").lower())]
    assert set(rule.attrib) == {"identifier"}
    [check] = rule.findall("action")
    [dialog] = on_a_built_in_screen(check)
    assert dialog.get("name") == "If"
    assert [q.attrib for q in dialog.findall("query")] == [{"type": "dialog"}]
    assert dialog.find("then") is None
    assert [a.attrib for a in dialog.find("else").findall("action")] == [{"name": "Maximize"}]


def test_window_decorations_use_the_mfruit_theme_and_inter():
    theme = rc().find("theme")
    assert theme.findtext("name") == "mFruit"
    assert theme.findtext("icon") == "mFruit"
    assert int(theme.findtext("cornerRadius")) > 0
    fonts = theme.findall("font")
    assert {f.get("place") for f in fonts} == {"ActiveWindow", "InactiveWindow", "MenuHeader", "MenuItem",
                                               "OnScreenDisplay"}
    assert {f.findtext("name") for f in fonts} == {"Inter"}


def test_window_buttons_are_at_the_left_and_go_in_full_screen():
    """As on a Mac: close, minimise and full screen at the left. labwc's
    maximising is mFruit OS's full screen: such a window has no title bar,
    and the shell has its buttons in the status bar."""
    theme = rc().find("theme")
    assert theme.find("titlebar").findtext("layout") == "close,iconify,max:"
    assert theme.findtext("maximizedDecoration") == "none"


def test_green_has_a_menu_for_split_screen():
    """A right click on the full screen button: labwc's buttons do not know a
    long press."""
    contexts = {c.get("name"): c for c in rc().find("mouse").findall("context")}
    [bind] = contexts["Maximize"].findall("mousebind")
    assert (bind.get("button"), bind.get("action")) == ("Right", "Click")
    assert bind.find("action").attrib == {"name": "ShowMenu", "menu": "split-menu"}
    menus = {m.get("id"): m for m in ET.parse(SESSION / "labwc" / "menu.xml").getroot().findall("menu")}
    items = [(i.get("label"), dict(i.find("action").attrib)) for i in menus["split-menu"].findall("item")]
    assert items == [("Left Half", {"name": "SnapToEdge", "direction": "left"}),
                     ("Right Half", {"name": "SnapToEdge", "direction": "right"}),
                     ("Full Screen", {"name": "Maximize"})]


def test_windows_snap_to_edges_and_corners():
    """Dragged to the left or right edge: half; to a corner: a quarter; to
    the top: full screen, with a picture of where it will go."""
    snapping = rc().find("snapping")
    assert int(snapping.find("range").findtext("inner")) > 0
    assert int(snapping.findtext("cornerRange")) > 0
    assert snapping.find("overlay").findtext("enabled") == "yes"
    assert snapping.findtext("topMaximize") == "yes"
    actions = {k.get("key"): k.find("action").attrib for k in rc().find("keyboard").findall("keybind")}
    assert actions["W-Left"] == {"name": "SnapToEdge", "direction": "left"}
    assert actions["W-Right"] == {"name": "SnapToEdge", "direction": "right"}
    assert actions["W-Up"] == {"name": "Maximize"}
    assert actions["W-Down"] == {"name": "UnSnap"}


def test_keeps_labwc_keys_and_adds_the_menu():
    keyboard = rc().find("keyboard")
    assert keyboard.find("default") is not None
    [menu_key] = [k for k in keyboard.findall("keybind") if k.get("key") == "W-Escape"]
    assert menu_key.find("action").attrib["menu"] == "root-menu"
    # Super on its own (search), Super+D, Alt+Tab and Alt+Shift+Tab (the
    # shell's switcher, in place of labwc's), Super+Tab (the switcher that
    # stays), Super+S, Super+L (the lock screen), Super+P and Super+N (tests/test_shell.py checks the
    # commands against the shell), and Ctrl+Shift+Escape (Processing).
    keys = [k.get("key") for k in keyboard.findall("keybind")]
    assert keys == ["W-Escape", "Super_L", "Super_R", "W-d", "A-Tab", "A-S-Tab", "W-Tab", "W-s", "W-l", "W-p",
                    "W-n", "C-S-Escape", "W-equal", "W-S-plus", "W-plus", "W-KP_Add", "W-minus", "W-KP_Subtract", "W-0",
                    "W-Left", "W-Right", "W-Up", "W-Down"]


def test_zoom():
    """The keys and the wheel that Settings' Accessibility page names, and the
    whole screen as the place, which the shell changes in the person's file."""
    root = rc()
    actions = {k.get("key"): k.find("action").get("name") for k in root.find("keyboard").findall("keybind")}
    assert {key for key, name in actions.items() if name == "ZoomIn"} == {"W-equal", "W-S-plus", "W-plus", "W-KP_Add"}
    assert {key for key, name in actions.items() if name == "ZoomOut"} == {"W-minus", "W-KP_Subtract"}
    assert actions["W-0"] == "ToggleMagnify"
    mouse = root.find("mouse")
    # Without it labwc has only these, and no window could be moved.
    assert mouse.find("default") is not None
    [context] = [c for c in mouse.findall("context") if c.get("name") == "All"]
    assert {(b.get("direction"), b.get("action"), b.find("action").get("name")) for b in context} == {
        ("W-Up", "Scroll", "ZoomIn"), ("W-Down", "Scroll", "ZoomOut")}
    magnifier = root.find("magnifier")
    assert magnifier.findtext("width") == magnifier.findtext("height") == "-1"
    shell = (REPO / "desktop/shell/src/appearance.cpp").read_text()
    assert 'wholeScreen = u"-1"_s' in shell


def test_ctrl_shift_escape_opens_processing():
    """Through mfruitos-core, which starts it in a unit of its own; when it is
    open, it comes forward (it has one window). It works without the shell."""
    [bind] = [k for k in rc().find("keyboard").findall("keybind") if k.get("key") == "C-S-Escape"]
    [action] = bind.findall("action")
    assert action.get("name") == "Execute"
    words = action.get("command").split()
    assert words == ["busctl", "--user", "call", "org.mfruitos.Core1", "/org/mfruitos/Core1", "org.mfruitos.Core1.Apps",
                     "Launch", "s", "org.mfruitos.Processing.desktop"]
    core = ET.parse(REPO / "platform" / "dbus" / f"{words[5]}.xml").getroot()
    [apps] = [i for i in core.findall("interface") if i.get("name") == words[5]]
    [launch] = [m for m in apps.findall("method") if m.get("name") == "Launch"]
    assert [a.get("type") for a in launch.findall("arg") if a.get("direction") != "out"] == ["s"]
    assert (REPO / "applications" / "mfruit-processing" / words[-1]).is_file()


def test_menu_has_log_out():
    menus = {m.get("id"): m for m in ET.parse(SESSION / "labwc" / "menu.xml").getroot().findall("menu")}
    assert set(menus) == {"root-menu", "client-menu", "split-menu"}
    [log_out] = menus["root-menu"].findall("item")
    assert log_out.get("label") == "Log Out"
    assert log_out.find("action").get("name") == "Exit"


def commands(path):
    return [line for line in Path(path).read_text().splitlines() if line.strip() and not line.startswith("#")]


def test_autostart_and_shutdown_drive_the_systemd_target():
    assert commands(SESSION / "labwc" / "autostart") == [
        "systemctl --user import-environment QT_QPA_PLATFORMTHEME",
        "systemctl --user --no-block start mfruitos-session.target",
    ]
    assert commands(SESSION / "labwc" / "shutdown") == [
        "systemctl --user stop graphical-session.target",
        "systemctl --user unset-environment QT_QPA_PLATFORMTHEME",
    ]


def test_environment_makes_qt_follow_gtk():
    env = dict(line.split("=", 1) for line in commands(SESSION / "labwc" / "environment"))
    assert env == {"QT_QPA_PLATFORMTHEME": "gtk3", "XCURSOR_THEME": "Adwaita", "XCURSOR_SIZE": "24"}


def test_wayland_session_entry():
    entry = ConfigParser(interpolation=None)
    entry.optionxform = str
    entry.read(SESSION / "mfruitos.desktop")
    desktop = entry["Desktop Entry"]
    assert desktop["Exec"] == desktop["TryExec"] == "mfruitos-session"
    assert desktop["DesktopNames"] == "mFruit;wlroots;"


# systemd --------------------------------------------------------------------

def test_session_target_binds_the_graphical_session_and_wants_the_shell():
    target = unit(SESSION / "systemd" / "mfruitos-session.target")["Unit"]
    assert target["BindsTo"] == ["graphical-session.target"]
    assert "graphical-session-pre.target" in target["Wants"] and "graphical-session-pre.target" in target["After"]
    assert target["Wants"] == ["graphical-session-pre.target", "mfruit-shell.service",
                               "app-squeekboard@autostart.service", "mfruitos-displays.service",
                               "mfruitos-user-folders.service"]


def test_session_target_starts_the_on_screen_keyboard_as_raspi_config_says():
    """raspi-config's On-screen Keyboard option writes (or removes)
    /etc/xdg/autostart/squeekboard.desktop; systemd's XDG autostart generator
    makes app-squeekboard@autostart.service from it. labwc's autostart does
    not run XDG autostart files, so the session target asks for that unit
    by name: with no file there is no unit, and nothing starts."""
    text = (SESSION / "systemd" / "mfruitos-session.target").read_text()
    assert "raspi-config" in text and "/etc/xdg/autostart/squeekboard.desktop" in text


def test_shell_service_restarts_and_stops_with_the_session():
    service = unit(SHELL / "systemd" / "mfruit-shell.service")
    assert service["Unit"]["PartOf"] == ["graphical-session.target"]
    assert service["Unit"]["Requisite"] == ["graphical-session.target"]
    assert "graphical-session.target" in service["Unit"]["After"]
    s = service["Service"]
    assert s["ExecStart"] == ["/usr/bin/mfruit-shell"]
    assert s["Restart"] == ["on-failure"]
    # A plain `kill` is SIGTERM, which systemd counts as a clean exit unless
    # told otherwise; the shell must come back from that too, in < 3 s.
    assert s["RestartForceExitStatus"] == ["SIGTERM"]
    assert s["RestartSec"] == ["500ms"]
    # Startup apps open once a login, however often the shell restarts: the
    # mark in this folder goes when the service stops, not before.
    assert (s["RuntimeDirectory"], s["RuntimeDirectoryPreserve"]) == (["mfruit-shell"], ["restart"])
    # No [Install]: only the session target starts it.
    assert "Install" not in service


def test_nothing_shows_before_the_shell():
    """The screen stays black until the shell brings the whole desktop in at
    once (Entrance): no wallpaper on its own first."""
    assert not (SESSION / "systemd" / "mfruitos-splash.service").exists()
    control = (REPO / "packages" / "mfruitos-session" / "debian" / "control").read_text()
    assert "swaybg" not in control
    # An older session would still show it, and this shell not end it.
    shell = (REPO / "packages" / "mfruitos-shell" / "debian" / "control").read_text()
    breaks = re.search(r"^Breaks:(.*?)(?=^\S)", shell, re.M | re.S).group(1)
    assert "mfruitos-session (<< 0.8)" in breaks


def test_displays_service_puts_back_what_settings_saved():
    """kanshi, on the file that Settings' Display page writes: with no file it
    does not start, and Settings reloads it, or starts it, after saving."""
    service = unit(SESSION / "systemd" / "mfruitos-displays.service")
    u, s = service["Unit"], service["Service"]
    # %E is ~/.config for the user manager.
    config = "%E/mfruitos/displays.conf"
    assert u["ConditionPathExists"] == [config]
    assert s["ExecStart"] == [f"/usr/bin/kanshi --config {config}"]
    # kanshi reads its file again on SIGHUP.
    assert s["ExecReload"] == ["/bin/kill -HUP $MAINPID"]
    # It lives and dies with the session, and the shell starts after it.
    assert u["PartOf"] == u["Requisite"] == u["After"] == ["graphical-session.target"]
    assert u["Before"] == ["mfruit-shell.service"]
    assert s["Restart"] == ["on-failure"]
    # The same file and the same service as in Settings.
    package = REPO / "packages" / "mfruitos-session"
    settings = (REPO / "desktop" / "common" / "displayserver.cpp").read_text()
    assert 'QStandardPaths::GenericConfigLocation) + u"/mfruitos/displays.conf"_s' in settings
    assert 'u"mfruitos-displays.service"_s' in settings and 'u"ReloadOrRestartUnit"_s' in settings
    assert "session/systemd/mfruitos-displays.service" in (package / "Makefile").read_text()
    control = (package / "debian" / "control").read_text()
    assert re.search(r"^\s+kanshi,$", control, re.M)


def test_the_persons_folders_are_made_at_login():
    """labwc runs no XDG autostart files, from which other desktops make
    Desktop, Downloads, Pictures and the others."""
    service = unit(SESSION / "systemd" / "mfruitos-user-folders.service")
    assert service["Service"]["Type"] == ["oneshot"]
    assert service["Service"]["ExecStart"] == ["/usr/bin/xdg-user-dirs-update"]
    assert service["Unit"]["ConditionPathExists"] == ["/usr/bin/xdg-user-dirs-update"]
    assert service["Unit"]["PartOf"] == ["graphical-session.target"]
    # Nothing waits for it, and nothing ties it to the session's start.
    assert "Before" not in service["Unit"] and "Install" not in service
    package = REPO / "packages" / "mfruitos-session"
    assert "session/systemd/mfruitos-user-folders.service" in (package / "Makefile").read_text()
    assert re.search(r"^\s+xdg-user-dirs,$", (package / "debian" / "control").read_text(), re.M)


def test_preload_service_stays_out_of_the_way():
    """Runs beside the login screen, only when the desktop is what the Pi
    boots to; idle for the processor and the card, and as nobody."""
    service = unit(SESSION / "systemd" / "mfruitos-preload.service")
    assert service["Unit"]["After"] == ["greetd.service"]
    s = service["Service"]
    assert s["Type"] == ["oneshot"] and s["ExecStart"] == ["/usr/libexec/mfruitos-session/preload"]
    assert s["IOSchedulingClass"] == ["idle"] and s["CPUSchedulingPolicy"] == ["idle"]
    assert s["DynamicUser"] == ["yes"]
    assert service["Install"]["WantedBy"] == ["graphical.target"]
    makefile = (REPO / "packages" / "mfruitos-session" / "Makefile").read_text()
    assert "session/systemd/mfruitos-preload.service" in makefile and "session/preload" in makefile


def preload(root, *args):
    return subprocess.run(["sh", str(SESSION / "preload"), *args], capture_output=True, text=True, check=True,
                          env={"PATH": "/usr/bin:/bin", "MFRUITOS_PRELOAD_ROOT": str(root)})


def test_preload_reads_what_the_desktop_starts_from(tmp_path):
    def put(path, content=b"x"):
        file = tmp_path / path
        file.parent.mkdir(parents=True, exist_ok=True)
        file.write_bytes(content)
        return str(file)

    program = Path("/bin/true").read_bytes()  # one with libraries, for ldd
    wanted = [put("usr/bin/labwc", program), put("usr/lib/aarch64-linux-gnu/qt6/qml/MFruit/Shell/libmfruitshell.so", program),
              put("usr/lib/aarch64-linux-gnu/qt6/qml/QtQuick/Effects/libeffectsplugin.so", program),
              put("usr/share/mfruitos-shell/Main.qml"), put("etc/xdg/labwc/rc.xml"),
              put("usr/share/applications/paint.desktop", b"[Desktop Entry]\nName=Paint\nIcon=my paint\n"),
              put("usr/share/icons/hicolor/48x48/apps/my paint.png"), put("usr/share/pixmaps/my paint.svg")]
    other = [put("usr/share/icons/hicolor/48x48/apps/unused.png"), put("usr/share/doc/labwc/README")]
    files = preload(tmp_path, "--list").stdout.splitlines()
    assert set(wanted) <= set(files), set(wanted) - set(files)
    assert not set(other) & set(files)
    # The libraries of the programs, from the system: each once.
    assert any(re.search(r"/libc\.so\.6$", file) for file in files), files
    assert len(files) == len(set(files)) and all(Path(file).is_file() for file in files)
    # And it reads them.
    done = preload(tmp_path)
    assert done.stdout == "" and done.stderr == ""


def test_preload_does_nothing_where_nothing_is(tmp_path):
    done = preload(tmp_path, "--list")
    assert done.stdout == "" and done.stderr == ""
    assert preload(tmp_path).returncode == 0


# mfruitos-session -----------------------------------------------------------

@pytest.fixture
def fake_labwc(tmp_path):
    """A stand-in labwc on PATH that prints its arguments and environment."""
    bin_dir = tmp_path / "bin"
    bin_dir.mkdir()
    labwc = bin_dir / "labwc"
    labwc.write_text('#!/bin/sh\necho "ARGS $*"\nenv | sed "s/^/ENV /"\n')
    labwc.chmod(0o755)
    return bin_dir


def run_session(fake_labwc, tmp_path, keyboard, runtime):
    keyboard_file = tmp_path / "keyboard"
    keyboard_file.write_text(keyboard)
    env = {"PATH": f"{fake_labwc}:/usr/bin:/bin", "HOME": str(tmp_path),
           "MFRUITOS_KEYBOARD_FILE": str(keyboard_file), "XDG_RUNTIME_DIR": str(runtime)}
    result = subprocess.run(["sh", str(SESSION / "mfruitos-session")], env=env, capture_output=True,
                            text=True, check=True)
    args = [line[5:] for line in result.stdout.splitlines() if line.startswith("ARGS ")]
    environment = dict(line[4:].split("=", 1) for line in result.stdout.splitlines() if line.startswith("ENV "))
    return args, environment


def run_on_a_terminal(argv, env):
    """Runs argv with a pseudo-terminal as its stdin, stdout and stderr, as
    greetd runs the session on its VT; what it wrote there."""
    leader, follower = pty.openpty()
    try:
        subprocess.run(argv, env=env, stdin=follower, stdout=follower, stderr=follower, check=True, timeout=30)
    finally:
        os.close(follower)
    out = b""
    while True:
        try:
            chunk = os.read(leader, 4096)
        except OSError:
            break
        if not chunk:
            break
        out += chunk
    os.close(leader)
    return out.decode().replace("\r\n", "\n")


def test_session_keeps_the_vt_clear(tmp_path):
    # On greetd's VT the console shows until labwc draws: it is cleared and
    # its cursor hidden (home, clear the screen and what scrolled off it, hide
    # the cursor), and what labwc prints goes to the journal.
    clear = "\033[H\033[2J\033[3J\033[?25l"
    bin_dir = tmp_path / "bin"
    bin_dir.mkdir()
    for name in ("labwc", "systemd-cat"):
        (bin_dir / name).write_text(f'#!/bin/sh\necho "{name} $*"\n')
        (bin_dir / name).chmod(0o755)
    journal = tmp_path / "journal.socket"
    server = socket.socket(socket.AF_UNIX, socket.SOCK_STREAM)
    server.bind(str(journal))
    env = {"PATH": f"{bin_dir}:/usr/bin:/bin", "HOME": str(tmp_path), "MFRUITOS_KEYBOARD_FILE": "/nonexistent",
           "MFRUITOS_JOURNAL_SOCKET": str(journal)}
    try:
        out = run_on_a_terminal(["sh", str(SESSION / "mfruitos-session")], env)
    finally:
        server.close()
    assert out == clear + "systemd-cat -t labwc --stderr-priority=warning labwc --merge-config\n"
    # No journal: still cleared, and labwc prints on the terminal.
    env["MFRUITOS_JOURNAL_SOCKET"] = str(tmp_path / "none")
    assert run_on_a_terminal(["sh", str(SESSION / "mfruitos-session")], env) == clear + "labwc --merge-config\n"


def test_session_runs_labwc_with_merged_config_and_the_keyboard_layout(fake_labwc, tmp_path):
    runtime = tmp_path / "runtime"
    runtime.mkdir(mode=0o700)
    args, env = run_session(fake_labwc, tmp_path, 'XKBMODEL="pc105"\nXKBLAYOUT="gb"\nXKBVARIANT=""\n'
                            'XKBOPTIONS="ctrl:nocaps"\n', runtime)
    assert args == ["--merge-config"]
    assert env["XDG_CURRENT_DESKTOP"] == "mFruit:wlroots"
    assert env["XDG_SESSION_DESKTOP"] == "mfruitos"
    assert env["XDG_SESSION_TYPE"] == "wayland"
    assert env["XKB_DEFAULT_MODEL"] == "pc105"
    assert env["XKB_DEFAULT_LAYOUT"] == "gb"
    assert env["XKB_DEFAULT_OPTIONS"] == "ctrl:nocaps"
    assert "XKB_DEFAULT_VARIANT" not in env
    # No session bus socket: labwc is not told of one.
    assert "DBUS_SESSION_BUS_ADDRESS" not in env


def test_session_tells_labwc_of_the_session_bus(fake_labwc, tmp_path):
    runtime = tmp_path / "runtime"
    runtime.mkdir(mode=0o700)
    bus = socket.socket(socket.AF_UNIX)
    bus.bind(str(runtime / "bus"))
    try:
        _, env = run_session(fake_labwc, tmp_path, "", runtime)
    finally:
        bus.close()
    # So labwc hands WAYLAND_DISPLAY to systemd before autostart starts the
    # shell's service.
    assert env["DBUS_SESSION_BUS_ADDRESS"] == f"unix:path={runtime}/bus"


# boot-to-desktop ------------------------------------------------------------

def test_boot_to_desktop_sets_the_graphical_default_once(tmp_path):
    bin_dir = tmp_path / "bin"
    bin_dir.mkdir()
    log = tmp_path / "systemctl.log"
    systemctl = bin_dir / "systemctl"
    systemctl.write_text(f'#!/bin/sh\necho "$*" >> {log}\n')
    systemctl.chmod(0o755)
    state = tmp_path / "state"
    env = {"PATH": f"{bin_dir}:/usr/bin:/bin", "MFRUITOS_GREETER_STATE": str(state)}
    subprocess.run(["sh", str(GREETER / "boot-to-desktop")], env=env, check=True)
    assert log.read_text().splitlines() == ["set-default graphical.target", "--no-block start graphical.target"]
    assert (state / "boot-to-desktop").is_file()
    assert not (state / "boot-to-desktop.new").exists()


def test_boot_to_desktop_runs_after_raspberry_pi_first_boot_setup_until_done():
    service = unit(GREETER / "systemd" / "mfruitos-boot-to-desktop.service")
    # The mark the script leaves stops the service: a console boot chosen
    # later with raspi-config stays.
    assert service["Unit"]["ConditionPathExists"] == ["!/var/lib/mfruitos-greeter/boot-to-desktop"]
    for setup in ("cloud-final.service", "userconfig.service"):
        assert setup in service["Unit"]["After"]
    assert service["Service"]["Type"] == ["oneshot"]
    assert service["Service"]["ExecStart"] == ["/usr/libexec/mfruitos-greeter/boot-to-desktop"]
    assert service["Install"]["WantedBy"] == ["multi-user.target"]
    script = (GREETER / "boot-to-desktop").read_text()
    assert "${MFRUITOS_GREETER_STATE:-/var/lib/mfruitos-greeter}" in script


# Packaging ------------------------------------------------------------------

@pytest.mark.parametrize("package,folder", [("mfruitos-session", "session"), ("mfruitos-shell", "shell"),
                                            ("mfruitos-greeter", "greeter"), ("mfruitos-lock", "lock"),
                                            ("mfruitos-desktop-theme", "system")])
def test_packages_link_to_their_code(package, folder):
    link = REPO / "packages" / package / folder
    assert link.is_symlink()
    assert link.resolve().is_relative_to(REPO / "desktop")


def test_the_greeter_starts_the_session_package_and_the_session_the_shell():
    def depends(package):
        control = (REPO / "packages" / package / "debian" / "control").read_text()
        binary = control.split("\nPackage: ", 1)[1]
        # The field runs to the next line that does not start with a space.
        field = re.split(r"\n(?=\S)", binary.split("\nDepends:", 1)[1], maxsplit=1)[0]
        return {d.strip().split(" ")[0] for d in field.replace("\n", " ").split(",") if d.strip()}
    assert {"greetd", "cage", "mfruitos-session"} <= depends("mfruitos-greeter")
    assert {"labwc", "mfruitos-shell", "mfruitos-desktop-theme", "xwayland"} <= depends("mfruitos-session")
    assert {"mfruitos-theme", "qml6-module-org-kde-layershell", "qt6-wayland"} <= depends("mfruitos-shell")
    assert "mfruitos-desktop-theme" not in depends("mfruitos-shell")  # only Recommends


def test_scripts_are_executable():
    for path in (SESSION / "mfruitos-session", SHELL / "mfruit-shell", GREETER / "mfruitos-greeter",
                 GREETER / "greeter-session", GREETER / "boot-to-desktop", GREETER / "start-greetd"):
        assert os.access(path, os.X_OK), path


def test_the_desktop_does_not_wait_for_the_portals_launchers():
    """xdg-desktop-portal rewrites the launchers that web apps have made
    before a session's own programs start, in case one starts by itself. Here
    none does, so the target that the shell waits for does not wait for it: a
    target waits for what it wants unless either says DefaultDependencies=no."""
    name = "xdg-desktop-portal-rewrite-launchers.service.d/mfruitos.conf"
    lines = [line for line in (REPO / "desktop/session/systemd" / name).read_text().splitlines()
             if line and not line.startswith("#")]
    assert lines == ["[Unit]", "DefaultDependencies=no"]
    makefile = (REPO / "packages/mfruitos-session/Makefile").read_text()
    assert f"install -m 0644 session/systemd/{name} $(USER_UNITS)/{name.split('/')[0]}/" in makefile
