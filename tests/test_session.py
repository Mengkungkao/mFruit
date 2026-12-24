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


def test_apps_open_maximised_but_dialogs_do_not():
    rules = rc().find("windowRules").findall("windowRule")
    maximise = [r for r in rules if [a.get("name") for a in r.findall("action")] == ["Maximize"]]
    assert len(maximise) == 1
    # Every app (identifier="*"), but only normal windows: labwc calls a
    # native window with a parent or a fixed size a dialog.
    assert maximise[0].attrib == {"identifier": "*", "type": "normal"}


def test_window_decorations_use_the_mfruit_theme_and_inter():
    theme = rc().find("theme")
    assert theme.findtext("name") == "mFruit"
    assert theme.findtext("icon") == "mFruit"
    assert int(theme.findtext("cornerRadius")) > 0
    fonts = theme.findall("font")
    assert {f.get("place") for f in fonts} == {"ActiveWindow", "InactiveWindow", "MenuHeader", "MenuItem",
                                               "OnScreenDisplay"}
    assert {f.findtext("name") for f in fonts} == {"Inter"}
    # Restore (maximise) is a title bar button: maximised apps stay normal
    # windows.
    assert "max" in theme.find("titlebar").findtext("layout").split(":")[1].split(",")


def test_keeps_labwc_keys_and_adds_the_menu():
    keyboard = rc().find("keyboard")
    assert keyboard.find("default") is not None
    [menu_key] = [k for k in keyboard.findall("keybind") if k.get("key") == "W-Escape"]
    assert menu_key.find("action").attrib["menu"] == "root-menu"
    # Super on its own (search), Super+D, Alt+Tab and Alt+Shift+Tab (the
    # shell's switcher, in place of labwc's), Super+Tab (the switcher that
    # stays), Super+S and Super+N (tests/test_shell.py checks the commands
    # against the shell).
    keys = [k.get("key") for k in keyboard.findall("keybind")]
    assert keys == ["W-Escape", "Super_L", "Super_R", "W-d", "A-Tab", "A-S-Tab", "W-Tab", "W-s", "W-n"]


def test_menu_has_log_out():
    menus = {m.get("id"): m for m in ET.parse(SESSION / "labwc" / "menu.xml").getroot().findall("menu")}
    assert set(menus) == {"root-menu", "client-menu"}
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
    assert target["Wants"] == ["graphical-session-pre.target", "mfruitos-splash.service", "mfruit-shell.service",
                               "app-squeekboard@autostart.service"]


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
    # No [Install]: only the session target starts it.
    assert "Install" not in service


def test_splash_shows_the_kept_wallpaper_until_the_shell_draws():
    """swaybg shows the picture of the wallpaper that the shell keeps
    (Splash::picturePath, $XDG_CACHE_HOME/mfruitos/wallpaper.png), from
    before the shell starts; the shell stops it. No picture, no splash."""
    service = unit(SESSION / "systemd" / "mfruitos-splash.service")
    assert service["Unit"]["PartOf"] == ["graphical-session.target"]
    assert service["Unit"]["Requisite"] == ["graphical-session.target"]
    assert "graphical-session.target" in service["Unit"]["After"]
    assert service["Unit"]["Before"] == ["mfruit-shell.service"]
    assert service["Unit"]["ConditionFileNotEmpty"] == ["%C/mfruitos/wallpaper.png"]
    assert service["Service"]["ExecStart"] == ["/usr/bin/swaybg --mode fill --image %C/mfruitos/wallpaper.png"]
    assert "Restart" not in service["Service"] and "Install" not in service
    # The name the shell stops, and the picture it writes.
    splash = (SHELL / "src" / "splash.h").read_text() + (SHELL / "src" / "splash.cpp").read_text()
    assert '"mfruitos-splash.service"' in splash
    assert 'u"/mfruitos/wallpaper.png"_s' in splash and "GenericCacheLocation" in splash
    control = (REPO / "packages" / "mfruitos-session" / "debian" / "control").read_text()
    assert "swaybg," in control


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
                                            ("mfruitos-greeter", "greeter"),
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
                 GREETER / "greeter-session", GREETER / "boot-to-desktop"):
        assert os.access(path, os.X_OK), path
