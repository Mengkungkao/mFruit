"""The mFruit OS desktop packages, installed with apt on Raspberry Pi OS Lite:
mfruitos-greeter, mfruitos-session, mfruitos-shell, mfruitos-desktop-theme,
mfruitos-theme, mfruitos-core, mfruitos-settings, mfruitos-store and
mfruitos-processing, mfruitos-lock, with
labwc, cage, greetd and Qt from Raspberry Pi OS's own sources.

tests/session/run.sh runs this in a container made from the official image,
as root, after tests/session/inside.sh has installed the packages. There is
no screen and no systemd there, so labwc and cage run on wlroots' headless
backend with the software renderer, Qt Quick draws in software, and the
tests start the shell themselves, as mfruit-shell.service would, and a D-Bus
session bus for the person, as dbus-user-session would. What the
status bar shows comes from stand-ins (tests/statusmocks.py: NetworkManager,
UPower and BlueZ on a bus of their own, and a hardware monitor) and a
PulseAudio with a silent output. Keys come from wtype (labwc's keybinds see
them as from a keyboard) and notifications from notify-send. Pictures go to
$MFRUITOS_TEST_OUT/session/.
"""

import contextlib
import fcntl
import gzip
import hashlib
import json
import os
import pwd
import re
import shutil
import signal
import struct
import subprocess
import tempfile
import threading
import time
import zlib
from datetime import datetime, timedelta
from functools import partial
from http.server import SimpleHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path

import pytest

from desktoptools import FILE_MANAGER_PROBE, GTK_PROBE, PALETTE_PROBE, css_errors
from fake_greetd import FakeGreetd
from qmltools import close_to, read_png
from statusmocks import StatusMocks
from virtual_mouse import VirtualMouse

REPO = Path(__file__).resolve().parent.parent
OUT = Path(os.environ.get("MFRUITOS_TEST_OUT", "/tmp/session-test")) / "session"
WINDOW_PROBE = REPO / "tests" / "qml" / "window-probe.qml"
THONNY_PROBE = REPO / "tests" / "session" / "thonny_probe.py"
THONNY_MENU_PROBE = REPO / "tests" / "session" / "thonny_menu_probe.py"
ICON_PROBE = REPO / "tests" / "qml" / "icon-probe.qml"
TEXT_FIELD = REPO / "tests" / "gtk" / "text-field.py"
PACKAGES = ["mfruitos-greeter", "mfruitos-session", "mfruitos-shell", "mfruitos-desktop-theme", "mfruitos-theme",
            "mfruitos-core", "mfruitos-settings", "mfruitos-store", "mfruitos-processing", "mfruitos-hardware",
            "mfruitos-gpio", "mfruitos-lock", "mfruitos-mdeveloper", "mfruitos-browser"]
PERSON = "mfruit-test"
# The colours of the MFruit tokens (light) that the pictures should show.
# The window buttons: danger, warning and success of the dark look.
WINDOW_BUTTONS = {"close": (0xff, 0x61, 0x57), "minimise": (0xf5, 0xc4, 0x43), "full screen": (0x3c, 0xcf, 0x6a)}
TITLE_BAR = (0xf5, 0xf4, 0xf2)       # secondaryBackground; the thin material's plain colour too
WINDOW_PROBE_COLOUR = (0x3c, 0x4f, 0xa2)
SECOND_PROBE_COLOUR = (0x2f, 0x8f, 0x5b)  # a second window, for the switcher
ACCENT = (0xb9, 0x4d, 0x00)           # light; a Control Centre tile that is on
HTOP_HEADER = (0x6a, 0x67, 0x63)      # light; the header of htop's list
DARK_ACCENT = (0xff, 0x9a, 0x3c)      # the greeter is dark
ORANGE = (0xf0, 0x8a, 0x24)           # the low-voltage bolt
RED = (0xe5, 0x37, 0x2c)              # a low battery
GRAY = (0x8a, 0x87, 0x82)             # a notification with no app icon
# An app icon with no picture shows its name's first letter on one of eight
# hues, picked by the name (AppIcon.qml): blue, indigo, purple, pink, red,
# orange, green, teal.
HUES = [(0x2f, 0x74, 0xe8), (0x5b, 0x51, 0xe0), (0x9b, 0x4d, 0xd6), (0xe8, 0x40, 0x79),
        (0xe5, 0x37, 0x2c), (0xf0, 0x8a, 0x24), (0x28, 0xa7, 0x45), (0x15, 0x97, 0xad)]


def letter_colour(name):
    """The colour of the icon of an app called name that has no picture."""
    number = 0
    for c in name:
        number = (number * 31 + ord(c)) % 65521
    return HUES[number % len(HUES)]


PROBE_ICON = letter_colour("Session Probe")
MARKER_ICON = letter_colour("Marker Pen")
# The status bar's stand-in system bus and hardware monitor; the shell's user
# reaches them here.
STATUS_DIR = Path("/tmp/mfruit-status")
# What the stand-ins for polkit and systemd are told, and what they were asked
# (tests/fakepolkit.py).
SYSTEM_DIR = STATUS_DIR / "system"
# Joining and forgetting networks, which Settings asks polkit about.
ALLOWED = {"org.freedesktop.NetworkManager.settings.modify.system": "yes"}
# An app for the dock: the window probe, which Qt's qml tool shows with the
# app ID org.qt-project.qml.
PROBE_DESKTOP = f"""[Desktop Entry]
Type=Application
Name=Session Probe
Exec=/usr/lib/qt6/bin/qml {WINDOW_PROBE}
Icon=mfruit-session-probe
StartupWMClass=org.qt-project.qml
"""
# An app for the home screen and search: it leaves a file, and no window.
MARKER = Path("/tmp/mfruit-search-marker")
MARKER_DESKTOP = f"""[Desktop Entry]
Type=Application
Name=Marker Pen
GenericName=Drawing
Comment=Leaves a mark, for the session test
Exec=/usr/bin/touch {MARKER}
"""
# An app that runs in a terminal: htop, whose own entry mFruit OS hides.
TERMINAL_APP = "mfruit-busy-list.desktop"
TERMINAL_DESKTOP = """[Desktop Entry]
Type=Application
Name=Busy List
Comment=htop in a terminal, for the session test
Icon=htop
Exec=htop
Terminal=true
"""
SEARCH_LOG = re.compile(r'search: "([^"]*)" -> (\d+) apps in ([\d.]+) ms')

pytestmark = [
    pytest.mark.skipif(os.environ.get("MFRUITOS_SESSION_TEST") != "1",
                       reason="needs the packages installed: run tests/session/run.sh"),
    pytest.mark.skipif(os.environ.get("MFRUITOS_SESSION_TEST") == "1" and os.geteuid() != 0,
                       reason="makes a user: needs root"),
]

# labwc's own way to pull a screen's cable out, and to push one in, on keys, in
# the person's own settings.
CABLE = """<?xml version="1.0"?>
<labwc_config>
  <keyboard>
    <keybind key="W-F11"><action name="VirtualOutputRemove" output_name="{screen}"/></keybind>
    <keybind key="W-F12"><action name="VirtualOutputAdd" output_name="{screen}"/></keybind>
  </keyboard>
</labwc_config>
"""
HEADLESS = {
    "WLR_BACKENDS": "headless",
    "WLR_RENDERER": "pixman",
    "WLR_LIBINPUT_NO_DEVICES": "1",
    "WLR_HEADLESS_OUTPUTS": "1",
    "QT_QUICK_BACKEND": "software",
}


def run(*args, **kw):
    kw.setdefault("check", True)
    return subprocess.run(args, capture_output=True, text=True, **kw)


def files_of(package):
    return set(run("dpkg", "-L", package).stdout.split())


# What the packages install ---------------------------------------------------

def test_packages_are_installed():
    for package in PACKAGES:
        status = run("dpkg-query", "-W", "-f", "${db:Status-Status}", package).stdout
        assert status == "installed", (package, status)


def test_mdeveloper_files():
    files = files_of("mfruitos-mdeveloper")
    for path in ("/usr/bin/mdeveloper", "/usr/share/applications/org.mfruitos.MDeveloper.desktop",
                 "/usr/share/icons/hicolor/scalable/apps/org.mfruitos.MDeveloper.svg",
                 "/usr/share/mfruit-mdeveloper/app/web/static/index.html",
                 "/usr/share/man/man1/mdeveloper.1.gz"):
        assert path in files and Path(path).is_file(), path
    version = run("dpkg-query", "-W", "-f", "${Version}", "mfruitos-mdeveloper").stdout.strip()
    assert run("mdeveloper", "--version").stdout.strip() == f"mDeveloper {version}"
    static = Path("/usr/share/mfruit-mdeveloper/app/web/static")
    for asset in re.findall(r'(?:src|href)="/static/([^"]+)"', (static / "index.html").read_text()):
        assert (static / asset).is_file(), asset


def test_session_files():
    files = files_of("mfruitos-session")
    for path in ("/usr/bin/mfruitos-session", "/usr/share/wayland-sessions/mfruitos.desktop",
                 "/usr/lib/systemd/user/mfruitos-session.target", "/usr/lib/systemd/user/mfruitos-displays.service",
                 "/usr/lib/systemd/user/mfruitos-user-folders.service",
                 "/usr/lib/systemd/user/xdg-desktop-portal-rewrite-launchers.service.d/mfruitos.conf",
                 "/usr/lib/systemd/system/mfruitos-preload.service",
                 "/usr/libexec/mfruitos-session/preload",
                 "/usr/share/man/man1/mfruitos-session.1.gz",
                 *(f"/etc/xdg/labwc/{name}" for name in ("rc.xml", "menu.xml", "environment", "autostart",
                                                          "shutdown"))):
        assert path in files, path
        assert Path(path).exists(), path
    # labwc's own files are conffiles: a person's change to them survives an
    # upgrade.
    conffiles = Path("/var/lib/dpkg/info/mfruitos-session.conffiles").read_text().split()
    assert "/etc/xdg/labwc/rc.xml" in conffiles


def test_shell_files():
    files = files_of("mfruitos-shell")
    module = "/usr/lib/aarch64-linux-gnu/qt6/qml/MFruit/Shell"
    for path in ("/usr/bin/mfruit-shell", "/usr/lib/systemd/user/mfruit-shell.service", "/etc/xdg/mfruitos/shell.conf",
                 "/etc/xdg/mfruitos/home.json",
                 *(f"/usr/share/mfruitos-shell/{name}.qml"
                   for name in ("Main", "ShellWindow", "Background", "Wallpaper", "HomeLabel", "StatusBar", "Dock",
                                "DockFront", "HomeScreen", "HomeCell", "FolderIcon", "FolderView", "HomeFolder",
                                "Search",
                                "SearchPanel", "PasswordPrompt", "PasswordPanel")),
                 "/usr/share/mfruitos-shell/sizes.js",
                 "/usr/share/mfruitos-shell/terminal-light.xresources",
                 "/usr/share/mfruitos-shell/terminal-dark.xresources",
                 f"{module}/qmldir", f"{module}/libmfruitshell.so", f"{module}/mfruitshell.qmltypes"):
        assert path in files, path
    # The dock's settings are a conffile: a change to them survives an
    # upgrade.
    conffiles = Path("/var/lib/dpkg/info/mfruitos-shell.conffiles").read_text().split()
    assert "/etc/xdg/mfruitos/shell.conf" in conffiles
    assert "/etc/xdg/mfruitos/home.json" in conffiles


def test_core_files():
    files = files_of("mfruitos-core")
    for path in ("/usr/libexec/mfruitos-core",
                 "/usr/share/dbus-1/interfaces/org.mfruitos.Core1.Apps.xml",
                 "/usr/share/dbus-1/interfaces/org.mfruitos.Core1.Settings.xml",
                 "/usr/share/dbus-1/services/org.mfruitos.Core1.service",
                 "/usr/lib/systemd/user/mfruitos-core.service"):
        assert path in files, path
    # A program in C on GLib: no Python.
    assert Path("/usr/libexec/mfruitos-core").read_bytes()[:4] == b"\x7fELF"
    depends = run("dpkg-query", "-W", "-f", "${Depends}", "mfruitos-core").stdout
    assert "libglib2.0-0" in depends and "python" not in depends, depends
    version = run("dpkg-query", "-W", "-f", "${Version}", "mfruitos-core").stdout.strip()
    assert run("/usr/libexec/mfruitos-core", "--version").stdout.strip() == f"mfruitos-core {version}"


def test_the_login_screen_does_not_wait_for_the_network(tmp_path):
    """The generator, as systemd runs it, on the systemd of this Raspberry Pi
    OS: its unit is one that the generator knows."""
    unit = Path("/usr/lib/systemd/system/systemd-user-sessions.service").read_text()
    assert re.search(r"^After=.*\bnetwork\.target\b", unit, re.M), unit
    folders = [tmp_path / name for name in ("generator", "generator.early", "generator.late")]
    for folder in folders:
        folder.mkdir()
    subprocess.run(["/usr/lib/systemd/system-generators/mfruitos-login-generator", *map(str, folders)],
                   env={"PATH": "/usr/bin:/bin"}, check=True)
    made = (folders[1] / "systemd-user-sessions.service").read_text()
    assert not re.search(r"^After=.*(?<![\w-])network\.target(?![\w.])", made, re.M), made
    kept = [line for line in made.splitlines() if not line.startswith("# mFruit OS:")]
    before = [line for line in unit.splitlines()]
    assert len(kept) == len(before) and sum(a != b for a, b in zip(kept, before)) == 1, made


def test_greeter_files_and_greetd():
    files = files_of("mfruitos-greeter")
    for path in ("/usr/bin/mfruitos-greeter", "/usr/share/mfruitos-greeter/Main.qml",
                 "/usr/libexec/mfruitos-greeter/greeter-session", "/usr/libexec/mfruitos-greeter/boot-to-desktop",
                 "/usr/libexec/mfruitos-greeter/start-greetd",
                 "/usr/libexec/mfruitos-greeter/plymouth-quit",
                 "/usr/lib/systemd/system-generators/mfruitos-login-generator",
                 "/etc/greetd/mfruitos.toml", "/usr/lib/systemd/system/greetd.service.d/mfruitos-greeter.conf",
                 "/usr/lib/systemd/system/plymouth-quit.service.d/mfruitos-greeter.conf",
                 "/usr/lib/systemd/system/mfruitos-boot-to-desktop.service",
                 "/usr/lib/aarch64-linux-gnu/qt6/qml/MFruit/Greeter/qmldir"):
        assert path in files, path
    # The drop-in runs start-greetd, which becomes the greetd that greetd's
    # package installs, with our file.
    dropin = Path("/usr/lib/systemd/system/greetd.service.d/mfruitos-greeter.conf").read_text()
    [command] = [line.split("=", 1)[1] for line in dropin.splitlines() if line.startswith("ExecStart=/")]
    assert command == "/usr/libexec/mfruitos-greeter/start-greetd" and os.access(command, os.X_OK)
    starter = Path(command).read_text()
    [program] = re.findall(r"^greetd=\$\{MFRUITOS_GREETD:-(.*)\}$", starter, re.M)
    [config] = re.findall(r"^config=\$\{MFRUITOS_GREETD_CONFIG:-(.*)\}$", starter, re.M)
    assert os.access(program, os.X_OK) and Path(config).is_file()
    # greetd's package made its user, and the greeter runs as it.
    pwd.getpwnam("_greetd")
    assert 'user = "_greetd"' in Path(config).read_text()


def test_greetd_and_boot_to_desktop_are_enabled():
    # greetd's package enables it as the display manager; ours enables the
    # one-off service that makes the graphical target the default.
    assert Path("/etc/systemd/system/display-manager.service").resolve().name == "greetd.service"
    wants = Path("/etc/systemd/system/multi-user.target.wants/mfruitos-boot-to-desktop.service")
    assert wants.is_symlink()


def test_system_unit_loads():
    # greetd.service with our drop-in, which stops the text login on tty1.
    system = run("systemd-analyze", "verify", "--man=no",
                 "/usr/lib/systemd/system/mfruitos-boot-to-desktop.service", "greetd.service", check=False)
    assert system.returncode == 0, system.stdout + system.stderr


def test_user_units_load(person):
    entry, runtime = person
    user = run("runuser", "-u", entry.pw_name, "--", "env", f"XDG_RUNTIME_DIR={runtime}", f"HOME={entry.pw_dir}",
               "systemd-analyze", "--user", "verify", "--man=no", "/usr/lib/systemd/user/mfruitos-session.target",
               "/usr/lib/systemd/user/mfruit-shell.service", "/usr/lib/systemd/user/mfruitos-displays.service",
               "/usr/lib/systemd/user/mfruitos-user-folders.service", check=False)
    assert user.returncode == 0, user.stdout + user.stderr


def test_the_persons_folders(person):
    """What mfruitos-user-folders.service runs at login, in a home folder that
    has none of them, as after the first start: and once more, when one was
    removed."""
    entry, runtime = person
    unit = Path("/usr/lib/systemd/user/mfruitos-user-folders.service").read_text()
    command = re.search(r"^ExecStart=(.+)$", unit, re.M).group(1).split()
    home = Path(entry.pw_dir) / "first-login"
    home.mkdir()
    os.chown(home, entry.pw_uid, entry.pw_gid)
    environment = ["env", "-u", "XDG_CONFIG_HOME", f"HOME={home}", f"XDG_RUNTIME_DIR={runtime}"]
    try:
        for again in (False, True):
            run("runuser", "-u", entry.pw_name, "--", *environment, *command)
            folders = {path.name for path in home.iterdir() if path.is_dir() and not path.name.startswith(".")}
            assert {"Desktop", "Downloads", "Documents"} <= folders, folders
            assert ("Pictures" in folders) != again, folders
            if not again:
                (home / "Pictures").rmdir()
    finally:
        shutil.rmtree(home)


def test_gtk_defaults_come_from_gsettings():
    env = dict(os.environ, GSETTINGS_BACKEND="memory")
    get = lambda schema, key: run("gsettings", "get", schema, key, env=env).stdout.strip()  # noqa: E731
    assert get("org.gnome.desktop.interface", "gtk-theme") == "'mFruit'"
    assert get("org.gnome.desktop.interface", "icon-theme") == "'mFruit'"
    assert get("org.gnome.desktop.interface", "cursor-theme") == "'Adwaita'"
    assert get("org.gnome.desktop.interface", "font-name") == "'Inter 11'"
    # What Settings' Appearance page starts from: the orange accent, and no
    # picture, for the shell's gradient.
    assert get("org.gnome.desktop.interface", "accent-color") == "'orange'"
    assert get("org.gnome.desktop.background", "picture-uri") == "''"
    assert get("org.gnome.desktop.background", "picture-uri-dark") == "''"


def test_wallpapers_are_installed():
    folder = Path("/usr/share/backgrounds/mfruitos")
    names = {path.name for path in folder.iterdir()}
    assert names == {f"{name}-{scheme}.svg" for name in ("citrus", "dusk", "hills", "orchard", "stone")
                     for scheme in ("light", "dark")}


def test_inter_is_the_sans_serif_font():
    assert run("fc-match", "sans-serif").stdout.split(":")[1].strip().startswith('"Inter"')


def test_labwc_knows_every_theme_key():
    manual = Path("/usr/share/man/man5/labwc-theme.5.gz")
    if not manual.exists():
        pytest.skip("labwc-theme(5) is not installed")
    text = gzip.decompress(manual.read_bytes()).decode().replace("\\-", "-").replace("\\&", "")
    themes = [path.name for path in Path("/usr/share/themes").glob("mFruit*")]
    assert len(themes) == 36 and {"mFruit", "mFruit-Dark", "mFruit-Blue-Dark", "mFruit-Contrast"} <= set(themes), themes
    for theme in themes:
        for line in Path(f"/usr/share/themes/{theme}/labwc/themerc").read_text().splitlines():
            if line.strip() and not line.startswith("#"):
                key = line.split(":", 1)[0]
                assert key in text, f"{theme}: labwc {run('labwc', '--version').stdout.strip()} has no {key}"


# The session in labwc ----------------------------------------------------------

@pytest.fixture(scope="module")
def person():
    """A person to log in as, with a runtime directory as logind would make."""
    try:
        entry = pwd.getpwnam(PERSON)
    except KeyError:
        run("useradd", "--create-home", "--shell", "/bin/bash", "--comment", "Session Test", PERSON)
        entry = pwd.getpwnam(PERSON)
    runtime = Path(f"/run/user/{entry.pw_uid}")
    runtime.mkdir(parents=True, exist_ok=True)
    os.chown(runtime, entry.pw_uid, entry.pw_gid)
    runtime.chmod(0o700)
    return entry, runtime


def as_user(entry, runtime, argv, extra, log):
    env = {"PATH": "/usr/local/bin:/usr/bin:/bin", "HOME": entry.pw_dir, "USER": entry.pw_name,
           "LOGNAME": entry.pw_name, "LANG": "C.UTF-8", "XDG_RUNTIME_DIR": str(runtime), **extra}
    return subprocess.Popen(["runuser", "-u", entry.pw_name, "--", "env", "-i",
                             *(f"{k}={v}" for k, v in env.items()), *argv],
                            stdout=log, stderr=subprocess.STDOUT)


def wait_for_socket(runtime, process, log_path, seconds=30):
    deadline = time.monotonic() + seconds
    while time.monotonic() < deadline:
        sockets = sorted(p.name for p in runtime.glob("wayland-*") if p.is_socket())
        if sockets:
            return sockets[0]
        if process.poll() is not None:
            break
        time.sleep(0.2)
    raise AssertionError(f"no Wayland socket in {runtime}:\n{Path(log_path).read_text()}")


def wait_for(predicate, seconds=30):
    deadline = time.monotonic() + seconds
    while time.monotonic() < deadline:
        if predicate():
            return True
        time.sleep(0.2)
    return False


def stop(process):
    if process.poll() is None:
        process.terminate()
        try:
            process.wait(10)
        except subprocess.TimeoutExpired:
            process.kill()
            process.wait()


def grim(runtime, display, path):
    env = dict(os.environ, XDG_RUNTIME_DIR=str(runtime), WAYLAND_DISPLAY=display)
    result = run("grim", str(path), env=env, check=False)
    assert result.returncode == 0, result.stderr
    return read_png(path)


def session_bus_environment(runtime):
    return {"DBUS_SESSION_BUS_ADDRESS": f"unix:path={runtime}/bus"}


@pytest.fixture(scope="module")
def session_bus(person):
    """The person's D-Bus session bus at $XDG_RUNTIME_DIR/bus, where
    dbus-user-session puts it: the shell's service goes on it, and labwc's
    Super keybind calls it with busctl --user."""
    entry, runtime = person
    OUT.mkdir(parents=True, exist_ok=True)
    log_path = OUT / "session-bus.log"
    log = open(log_path, "w")
    address = session_bus_environment(runtime)["DBUS_SESSION_BUS_ADDRESS"]
    bus = as_user(entry, runtime, ["dbus-daemon", "--session", "--nofork", "--nopidfile", f"--address={address}"], {},
                  log)
    try:
        assert wait_for(lambda: (runtime / "bus").is_socket()), log_path.read_text()
        yield address
    finally:
        stop(bus)
        log.close()


def as_person(entry, runtime, display, *argv):
    """A command as the person, in the session (Wayland and the session bus)."""
    env = {"PATH": "/usr/bin:/bin", "HOME": entry.pw_dir, "XDG_RUNTIME_DIR": str(runtime), "WAYLAND_DISPLAY": display,
           **session_bus_environment(runtime)}
    return run("runuser", "-u", entry.pw_name, "--", "env", "-i", *(f"{k}={v}" for k, v in env.items()), *argv,
               check=False)


LABWC_RC = Path("/etc/xdg/labwc/rc.xml")


@contextlib.contextmanager
def built_in_screens():
    """labwc's rules with the headless screens for built-in ones, on which
    apps open in full screen. on_a_monitor() has them as they are."""
    shipped = LABWC_RC.read_text()
    assert shipped.count('monitor="DSI-1"') == shipped.count('monitor="DSI-2"') == 4
    LABWC_RC.write_text(shipped.replace('monitor="DSI-', 'monitor="HEADLESS-'))
    try:
        yield
    finally:
        LABWC_RC.write_text(shipped)


@contextlib.contextmanager
def on_a_monitor(entry):
    """The screens are monitors, on which apps open as windows."""
    def labwc_reads(text):
        LABWC_RC.write_text(text)
        os.kill(int(labwc_pid(entry)), signal.SIGHUP)
        time.sleep(1)

    built_in = LABWC_RC.read_text()
    assert 'monitor="HEADLESS-1"' in built_in
    labwc_reads(built_in.replace('monitor="HEADLESS-', 'monitor="DSI-'))
    try:
        yield
    finally:
        labwc_reads(built_in)


@pytest.fixture(scope="module")
def session(person, session_bus):
    """mfruitos-session, as greetd would start it, on a headless screen, which
    is a built-in one to labwc's rules."""
    with built_in_screens():
        yield from start_session(person, session_bus)


def start_session(person, session_bus):
    entry, runtime = person
    OUT.mkdir(parents=True, exist_ok=True)
    log_path = OUT / "labwc.log"
    log = open(log_path, "w")
    labwc = as_user(entry, runtime, ["mfruitos-session"], {**HEADLESS, **session_bus_environment(runtime)}, log)
    try:
        display = wait_for_socket(runtime, labwc, log_path)
        yield entry, runtime, display
    finally:
        stop(labwc)
        log.close()


def pactl(entry, runtime, *args):
    return run("runuser", "-u", entry.pw_name, "--", "env", f"XDG_RUNTIME_DIR={runtime}", f"HOME={entry.pw_dir}",
               "pactl", *args)


@pytest.fixture(scope="module")
def status(person):
    """What the status bar reads, made up: Wi-Fi at 72%, a battery at 15%
    and low, Bluetooth on with a keyboard connected, the low-voltage alarm
    on, and the sound at 40%. And a stand-in for polkit, for which the shell
    asks for passwords: there is no login session here for the real one."""
    entry, runtime = person
    OUT.mkdir(parents=True, exist_ok=True)
    shutil.rmtree(STATUS_DIR, ignore_errors=True)
    STATUS_DIR.mkdir(mode=0o755)
    SYSTEM_DIR.mkdir()
    (SYSTEM_DIR / "polkit.json").write_text(json.dumps(ALLOWED))
    mocks = StatusMocks(STATUS_DIR)
    polkit = None
    log_path = OUT / "pulseaudio.log"
    log = open(log_path, "w")
    # PulseAudio as the person, with one output that plays nothing.
    sound = as_user(entry, runtime, ["pulseaudio", "-n", "--daemonize=no", "--exit-idle-time=-1",
                                     "--log-target=stderr", "--load=module-native-protocol-unix",
                                     "--load=module-null-sink"], {}, log)
    try:
        mocks.start()
        assert wait_for(lambda: (runtime / "pulse" / "native").is_socket()), log_path.read_text()
        pactl(entry, runtime, "set-sink-volume", "@DEFAULT_SINK@", "40%")
        mocks.wifi("mFruitNet", 72)
        mocks.battery(15, 3)
        mocks.bluetooth(True)
        mocks.under_voltage(True)
        with open(OUT / "polkit.log", "w") as polkit_log:
            polkit = subprocess.Popen(["python3", "-u", str(REPO / "tests" / "fakepolkit.py"), str(SYSTEM_DIR),
                                       "org.freedesktop.PolicyKit1"],
                                      env=dict(os.environ, DBUS_SYSTEM_BUS_ADDRESS=mocks.address),
                                      stdout=polkit_log, stderr=polkit_log)
        assert wait_for(lambda: mocks.bus.name_has_owner("org.freedesktop.PolicyKit1"))
        yield mocks
    finally:
        if polkit:
            stop(polkit)
        stop(sound)
        log.close()
        mocks.stop()
        for path in STATUS_DIR.glob("*.log"):
            shutil.copy(path, OUT / f"status-{path.name}")


def labwc_pid(entry):
    found = run("pgrep", "-u", entry.pw_name, "-x", "labwc", check=False).stdout.split()
    assert len(found) == 1, found
    return found[0]


def x_display(entry, pid):
    """The X display labwc listens on for Xwayland, which it starts with the
    first X11 app: the X socket among its open files. Those are read as the
    person: root in the container may not look into others' processes."""
    # find leaves out a file that labwc closes meanwhile, and then fails.
    found = run("runuser", "-u", entry.pw_name, "--", "find", f"/proc/{pid}/fd", "-lname", "socket:*",
                "-printf", "%l\\n", check=False)
    sockets = set(re.findall(r"socket:\[(\d+)\]", found.stdout))
    assert sockets, found.stderr
    for line in Path("/proc/net/unix").read_text().splitlines()[1:]:
        fields = line.split()
        found = re.fullmatch(r"@?/tmp/\.X11-unix/X(\d+)", fields[7]) if len(fields) > 7 else None
        if found and fields[6] in sockets:
            return f":{found.group(1)}"
    raise AssertionError(f"labwc ({pid}) listens on no X display: is xwayland installed?")


BUTTONS = {}


def hat_button(log_path, down):
    """The button of the HAT goes down, or up, as the kernel says it."""
    seconds = time.monotonic()
    when = (int(seconds), int(seconds % 1 * 1000000))
    os.write(BUTTONS[log_path.with_name("button")],
             struct.pack("@llHHi", *when, 1, 0x100, int(down)) + struct.pack("@llHHi", *when, 0, 0, 0))


def start_shell(entry, runtime, display, status, log_path, extra=None):
    """mfruit-shell, as its service would run it, with the stand-ins, its
    debug messages, and its Wayland requests in the log. labwc hands its
    process ID to the service (LABWC_PID), for Dark Mode and Log Out, and its
    X display (DISPLAY), for X11 apps. There is no logind to say which login
    session it asks for passwords in (MFRUIT_SHELL_SESSION). The headless
    screen has a port (MFRUIT_SHELL_DRM), as a monitor has: it can turn off.
    A pipe stands for the button of a HAT (hat_button). extra: more of its
    environment."""
    log = open(log_path, "w")
    ports = log_path.with_name("ports")
    (ports / "card0-HEADLESS-1").mkdir(parents=True, exist_ok=True)
    for folder in (ports, *ports.iterdir()):
        folder.chmod(0o755)
    pipe = log_path.with_name("button")
    if not pipe.exists():
        os.mkfifo(pipe)
        os.chown(pipe, entry.pw_uid, entry.pw_gid)
    # Open for as long as the tests run: a pipe nobody writes to has ended.
    BUTTONS.setdefault(pipe, os.open(pipe, os.O_RDWR | os.O_CLOEXEC))
    process = as_user(entry, runtime, ["mfruit-shell"],
                      {"WAYLAND_DISPLAY": display, "WAYLAND_DEBUG": "1", "QT_QUICK_BACKEND": "software",
                       "LABWC_PID": labwc_pid(entry), "DISPLAY": x_display(entry, labwc_pid(entry)),
                       "MFRUIT_SHELL_SESSION": "c1", "MFRUIT_SHELL_DRM": str(ports),
                       "MFRUIT_SHELL_BUTTON": str(pipe),
                       "QT_LOGGING_RULES": "mfruit.shell.*.debug=true", **status.environment(),
                       **session_bus_environment(runtime), **(extra or {})}, log)
    text = lambda: log_path.read_text(errors="replace")  # noqa: E731
    # In place: the bar, the dock and the home screen have come in.
    assert wait_for(lambda: all(f"{part} on" in text() for part in ("background", "status bar", "dock",
                                                                     "home screen", "in place"))), text()
    time.sleep(1)
    return process, log


def shell_pid(entry):
    """The shell's own process: as_user's runuser is its parent."""
    found = run("pgrep", "-u", entry.pw_name, "-f", "mfruitos-shell/Main.qml", check=False).stdout.split()
    assert len(found) == 1, found
    return int(found[0])


def write_as(entry, name, text):
    """A file of the person's own, by its name in their home folder."""
    home = Path(entry.pw_dir)
    path = home / name
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_text(text)
    for part in (path, *path.relative_to(home).parents):
        os.chown(home / part, entry.pw_uid, entry.pw_gid)
    return path


def add_probe_apps(entry):
    """The session probe pinned in the dock, and Marker Pen, which is on the
    home screen."""
    write_as(entry, ".local/share/applications/mfruit-session-probe.desktop", PROBE_DESKTOP)
    write_as(entry, ".local/share/applications/mfruit-marker.desktop", MARKER_DESKTOP)
    write_as(entry, f".local/share/applications/{TERMINAL_APP}", TERMINAL_DESKTOP)
    # An app that is not installed is left out.
    write_as(entry, ".config/mfruitos/shell.conf",
             "[Dock]\npinned=mfruit-session-probe.desktop, not-installed.desktop\n")


@pytest.fixture(scope="module")
def shell(session, status):
    """mfruit-shell, with the session probe pinned in the dock."""
    entry, runtime, display = session
    add_probe_apps(entry)
    log_path = OUT / "shell.log"
    process, log = start_shell(entry, runtime, display, status, log_path)
    try:
        yield process, log_path
    finally:
        stop(process)
        log.close()


# An error in a QML file: "…/StatusBar.qml:105: TypeError: …".
QML_ERROR = re.compile(r"\w+\.qml:\d+(?::\d+)?: \w*Error: .*")
LAYER_SURFACE = re.compile(r'zwlr_layer_shell_v1[@#]\d+\.get_layer_surface\(new id zwlr_layer_surface_v1[@#]\d+, '
                           r'wl_surface[@#]\d+, (?:wl_output[@#]\d+|nil), (\d+), "([^"]*)"\)')
NEW_LAYER_SURFACE = re.compile(r'get_layer_surface\(new id zwlr_layer_surface_v1[@#](\d+), [^"]*"([^"]*)"\)')


def layer_requests(log, request):
    """The last value of one request (set_anchor, set_exclusive_zone, ...)
    that the shell sent for each of its layer surfaces, by scope."""
    scopes = dict(NEW_LAYER_SURFACE.findall(log))
    values = {}
    for surface, value in re.findall(rf"zwlr_layer_surface_v1[@#](\d+)\.{request}\((-?\d+)\)", log):
        values[scopes.get(surface, surface)] = int(value)
    return values


def zones(log_path):
    return layer_requests(log_path.read_text(errors="replace"), "set_exclusive_zone")


def dock_height(log_path):
    """How far the dock reaches up from the screen's bottom edge, its shelf
    and the gap under it, as the shell last said."""
    heights = re.findall(r"mfruit-shell: dock on \S+, (\d+) pixels tall", log_path.read_text(errors="replace"))
    assert heights, log_path.read_text(errors="replace")[-4000:]
    return int(heights[-1])


def check_surfaces(log):
    # The background and the dock on layer 1 (bottom), under apps, and the
    # status bar and the dock in front on layer 2 (top), over them; on the one
    # headless screen.
    surfaces = LAYER_SURFACE.findall(log)
    assert sorted(surfaces) == [("1", "mfruit-shell-background"), ("1", "mfruit-shell-dock"),
                                ("2", "mfruit-shell-dock-front"), ("2", "mfruit-shell-status-bar")], log[-4000:]
    # In one layer, the one that is made later is over the other.
    names = [name for _, name in surfaces]
    assert names.index("mfruit-shell-background") < names.index("mfruit-shell-dock"), names
    # Never an app window: it would sit among apps and in Alt+Tab.
    assert "get_toplevel" not in log
    # Nothing in the shell's QML went wrong while it started.
    assert QML_ERROR.findall(log) == []
    for part in ("background", "status bar", "dock", "home screen"):
        assert f"mfruit-shell: {part} on HEADLESS-1" in log, part
    # It is on the session bus, for the Super key and the others, and it is
    # the session's notification server. The switcher, Control Centre,
    # Notification Centre, the banners, an open folder and the password
    # prompt make no surface until they show.
    assert "search: on the session bus as \"org.mfruitos.Shell\"" in log, log[-4000:]
    assert "notifications: on the session bus as \"org.freedesktop.Notifications\"" in log, log[-4000:]


def test_labwc_reads_the_mfruit_configuration(session):
    log = (OUT / "labwc.log").read_text(errors="replace")
    complaints = [line for line in log.splitlines()
                  if re.search(r"(rc\.xml|menu\.xml|themerc|labwc/environment)", line)
                  and re.search(r"error|invalid|unknown|cannot|failed", line, re.I)]
    assert complaints == [], log


def test_shell_surfaces_are_layer_surfaces(shell):
    process, log_path = shell
    log = log_path.read_text(errors="replace")
    check_surfaces(log)
    # The background fills the screen and reserves nothing; the status bar
    # spans the top and keeps apps clear of it; the dock, on the desktop and
    # in front, sits in the middle of the bottom and reserves nothing, so
    # maximised apps reach the bottom edge, over the dock on the desktop;
    # none takes the keyboard.
    assert layer_requests(log, "set_anchor") == {"mfruit-shell-background": 15, "mfruit-shell-status-bar": 13,
                                                 "mfruit-shell-dock": 2, "mfruit-shell-dock-front": 2}
    reserved = layer_requests(log, "set_exclusive_zone")
    assert reserved["mfruit-shell-background"] == -1, reserved
    assert 24 <= reserved["mfruit-shell-status-bar"] <= 48, reserved
    assert reserved["mfruit-shell-dock"] == 0 and reserved["mfruit-shell-dock-front"] == 0, reserved
    assert 40 <= dock_height(log_path) <= 80
    assert set(layer_requests(log, "set_keyboard_interactivity").values()) == {0}
    assert process.poll() is None, "the shell has quit"


def test_dock_reads_the_compositors_windows_and_the_pinned_apps(shell):
    _, log_path = shell
    log = log_path.read_text(errors="replace")
    assert "windows: foreign toplevel manager bound" in log, log[-4000:]
    # The pinned app that is installed, and not the one that is not.
    assert "dock: mfruit-session-probe.desktop [pinned]" in log, log[-4000:]
    assert "not-installed" not in log.split("dock:", 1)[1]


def test_status_bar_shows_what_the_services_say(shell):
    _, log_path = shell
    log = log_path.read_text(errors="replace")
    for line in ("network: wifi strength 72 name mFruitNet", "bluetooth: on connected 1", "volume: 40% not muted",
                 "power: battery 15 not charging warning level 3 under-voltage"):
        assert line in log, (line, log[-4000:])


def count(rows, colour, tolerance, x0, x1, y0, y1):
    return sum(1 for row in rows[y0:y1] for px in row[x0:x1] if close_to(px, colour, tolerance))


def test_shell_draws_the_desktop(session, shell):
    _, runtime, display = session
    _, log_path = shell
    width, height, rows = grim(runtime, display, OUT / "shell.png")
    bar, dock = zones(log_path)["mfruit-shell-status-bar"], dock_height(log_path)
    # The status bar: the thin material's plain colour (Qt Quick's software
    # renderer does not blur) with the time on the left, and on the right the
    # orange low-voltage bolt and the red of a low battery.
    assert close_to(rows[4][4], TITLE_BAR, 8), rows[4][4]
    assert close_to(rows[4][width - 5], TITLE_BAR, 8), rows[4][width - 5]
    assert count(rows, (0x14, 0x13, 0x12), 60, 0, width // 4, 0, bar) > 20
    assert count(rows, ORANGE, 24, width * 3 // 4, width, 0, bar) > 5
    assert count(rows, RED, 24, width * 3 // 4, width, 0, bar) > 5
    # The dock, in the middle of the bottom: the material, and the probe's
    # icon, its letter on its colour for want of a picture. Beside it, the
    # wallpaper.
    assert close_to(rows[height - dock + 3][width // 2], TITLE_BAR, 12), rows[height - dock + 3][width // 2]
    assert count(rows, PROBE_ICON, 24, width // 2 - dock, width // 2 + dock, height - dock, height) > 100
    beside = rows[height - dock // 2][width // 2 - 3 * dock]
    assert not close_to(beside, TITLE_BAR, 12) and not close_to(beside, PROBE_ICON, 24), beside


def test_preload_covers_what_the_shell_has_open(session, shell):
    """The files read into memory beside the login screen
    (mfruitos-preload.service, on from the start) are those the desktop
    starts from: labwc's program, the shell's module and QML, and most of
    the libraries either has open (the login screen brings the rest)."""
    entry, _, _ = session
    assert Path("/etc/systemd/system/graphical.target.wants/mfruitos-preload.service").is_symlink()
    listed = {os.path.realpath(line) for line in run("runuser", "-u", "nobody", "--",
                                                     "/usr/libexec/mfruitos-session/preload", "--list").stdout.splitlines()}
    for path in ("/usr/bin/labwc", "/usr/lib/qt6/bin/qml", "/usr/share/mfruitos-shell/Main.qml", "/etc/xdg/labwc/rc.xml"):
        assert os.path.realpath(path) in listed, path
    open_now = set()
    for pid in (labwc_pid(entry), shell_pid(entry)):
        maps = run("runuser", "-u", entry.pw_name, "--", "cat", f"/proc/{pid}/maps").stdout
        open_now |= set(re.findall(r"\s(/usr/lib/\S+\.so[.\d]*)$", maps, re.M))
    missing = sorted(open_now - listed)
    (OUT / "preload-missing.txt").write_text("\n".join(missing) + "\n")
    assert any(path.endswith("libmfruitshell.so") for path in open_now & listed)
    assert len(open_now & listed) > 0.5 * len(open_now), missing


def home_layouts(log):
    """The home screen's pages after each change: "[A, B, Folder{C, D}] [E]"."""
    return re.findall(r"^.*\bhome: (\[.*\])$", log, re.M)


def test_home_screen_shows_the_apps(session, shell):
    _, runtime, display = session
    _, log_path = shell
    log = log_path.read_text(errors="replace")
    layouts = home_layouts(log)
    assert layouts, log[-4000:]
    # The installed app is on it; the app pinned in the dock is not.
    assert "Marker Pen" in layouts[-1] and "Session Probe" not in layouts[-1], layouts[-1]
    # Marker Pen's icon, its letter on its colour for want of a picture,
    # among the wallpaper between the status bar and the dock.
    width, height, rows = grim(runtime, display, OUT / "home.png")
    bar, dock = zones(log_path)["mfruit-shell-status-bar"], dock_height(log_path)
    assert count(rows, MARKER_ICON, 24, 0, width, bar, height - dock) > 400


@pytest.fixture(scope="module")
def app(session, shell):
    entry, runtime, display = session
    log_path = OUT / "app.log"
    log = open(log_path, "w")
    process = as_user(entry, runtime, ["/usr/lib/qt6/bin/qml", str(WINDOW_PROBE)],
                      {"WAYLAND_DISPLAY": display, "WAYLAND_DEBUG": "1", "QT_QPA_PLATFORM": "wayland",
                       "QT_QUICK_BACKEND": "software"}, log)
    try:
        assert wait_for(lambda: re.search(r"xdg_toplevel[@#]\d+\.configure\([1-9]",
                                          log_path.read_text(errors="replace"))), log_path.read_text()
        time.sleep(1.5)
        yield process, log_path
    finally:
        stop(process)
        log.close()


def app_sizes(log):
    """The screen's size, and the sizes labwc gave the app's window. A screen
    that was pulled out can come back in another size: the last one counts."""
    screen = [(int(w), int(h)) for w, h in re.findall(r"wl_output[@#]\d+\.mode\(\d+, (\d+), (\d+), \d+\)", log)][-1]
    sizes = [(int(w), int(h)) for w, h in re.findall(r"xdg_toplevel[@#]\d+\.configure\((\d+), (\d+),", log)]
    return screen, [size for size in sizes if size != (0, 0)]


def clear_of_the_shell(log, reserved):
    """Whether the app's last size is the screen's less the status bar's:
    under it, with no title bar, and down to the bottom edge, where the dock
    hides. Without the shell it would have the status bar's room too."""
    (out_w, out_h), sizes = app_sizes(log)
    width, height = sizes[-1]
    free = out_h - reserved["mfruit-shell-status-bar"] - reserved["mfruit-shell-dock"]
    return out_w - 2 <= width <= out_w and free - 2 <= height <= free


def test_apps_open_in_full_screen_on_a_built_in_screen(shell, app):
    _, log_path = app
    log = log_path.read_text(errors="replace")
    # As wide as the screen, and as tall as what the status bar leaves, though
    # the app asked for 480 by 320.
    assert clear_of_the_shell(log, zones(shell[1])), (app_sizes(log), zones(shell[1]))
    # labwc draws the title bar when it has one (server-side decorations).
    assert re.search(r"zxdg_toplevel_decoration_v1[@#]\d+\.configure\(2\)", log), log[-4000:]


def test_no_title_bar_in_full_screen(session, shell, app):
    _, runtime, display = session
    # With the app's window maximised, the dock is under it, and the one in
    # front waits below the edge.
    assert wait_for(lambda: "mfruit-shell: dock hidden on HEADLESS-1" in shell[1].read_text(errors="replace"), 10), \
        shell[1].read_text(errors="replace")[-4000:]
    time.sleep(1)
    width, height, rows = grim(runtime, display, OUT / "app.png")
    bar = zones(shell[1])["mfruit-shell-status-bar"]
    # The app right under the status bar, and down to the bottom edge, where
    # the dock was, the middle too.
    for x, y in ((width // 5, bar + 3), (width // 2, height // 2), (3, height - 3), (width // 2, height - 3),
                 (width // 2, height - dock_height(shell[1]) // 2)):
        assert close_to(rows[y][x], WINDOW_PROBE_COLOUR, 8), (x, y, rows[y][x])
    # The status bar is still drawn over the top.
    assert count(rows, ORANGE, 24, width * 3 // 4, width, 0, bar) > 5


def probe_at(rows):
    """Where the probe's window is in a picture: left, top, right, bottom."""
    xs, ys = set(), set()
    for y, row in enumerate(rows):
        across = [x for x, px in enumerate(row) if close_to(px, WINDOW_PROBE_COLOUR, 8)]
        if len(across) > 40:
            xs |= {across[0], across[-1]}
            ys.add(y)
    assert ys, "no window"
    return min(xs), min(ys), max(xs), max(ys)


def title_bar_of_probe(session, name):
    """The colour of the title bar over the probe's window, which is in full
    screen, without one, and for this a plain window (its n and m keys)."""
    _, runtime, display = session
    press(session, "n")
    time.sleep(1)
    _, _, rows = grim(runtime, display, OUT / f"{name}.png")
    left, top, right, _ = probe_at(rows)
    press(session, "m")
    time.sleep(1)
    return rows[top - 6][(left + right) // 2 + 120]


def title_bar_over(rows):
    """The title bar over the probe's window: the theme's colour, with the
    three round buttons at its left, and none at its right. Gives where the
    middle of each is."""
    left, top, right, _ = probe_at(rows)
    bar = rows[max(0, top - 40):top]
    assert close_to(rows[top - 6][(left + right) // 2 + 120], TITLE_BAR, 8), rows[top - 6][(left + right) // 2 + 120]
    found = {}
    for button, colour in WINDOW_BUTTONS.items():
        at = [(x, top - len(bar) + y) for y, row in enumerate(bar) for x in range(left, right) if close_to(row[x], colour, 12)]
        assert len(at) > 60, (button, len(at))
        found[button] = tuple(sum(p[i] for p in at) // len(at) for i in (0, 1))
    assert left < found["close"][0] < found["minimise"][0] < found["full screen"][0] < left + 100, (left, found)
    return found


def toplevels(session, *argv):
    entry, runtime, display = session
    return as_person(entry, runtime, display, "wlrctl", "toplevel", *argv)


def test_apps_are_windows_on_a_monitor(session, shell, app):
    """As on a Mac. The window opens at its own size in the middle, with its
    buttons at the left. Green puts it in full screen, without a title bar;
    the keys make halves of it and a window again; a right click on green has
    the halves too; yellow puts it away, and red closes it. A window that
    wants more than the screen has its title bar where it can be reached."""
    entry, runtime, display = session
    _, shell_log = shell
    bar = zones(shell_log)["mfruit-shell-status-bar"]
    environment = {"WAYLAND_DISPLAY": display, "QT_QPA_PLATFORM": "wayland", "QT_QUICK_BACKEND": "software"}

    def shot(name):
        time.sleep(1.2)
        return grim(runtime, display, OUT / f"monitor-{name}.png")

    # The app of the other tests is out of the way, and back at the end.
    assert toplevels(session, "minimize", "app_id:org.qt-project.qml").returncode == 0
    process = None
    with on_a_monitor(entry), open(OUT / "monitor-app.log", "w") as log:
        try:
            process = as_user(entry, runtime, ["/usr/lib/qt6/bin/qml", str(WINDOW_PROBE)], environment, log)
            assert wait_for(lambda: "windows: " in shell_log.read_text(errors="replace"), 5)
            time.sleep(1.5)
            width, height, rows = shot("window")
            left, top, right, bottom = probe_at(rows)
            assert (right - left, bottom - top) == (479, 319), (left, top, right, bottom)
            assert abs((left + right) - width) < 6 and top > bar, (left, top, right, bottom)
            buttons = title_bar_over(rows)

            click_at(session, *buttons["full screen"])
            _, _, rows = shot("full-screen")
            left, top, right, bottom = probe_at(rows)
            assert left == 0 and top == bar and right == width - 1 and bottom == height - 1, (left, top, right, bottom)

            press_after_pointer(session, "-M", "logo", "-k", "Left", "-m", "logo")
            _, _, rows = shot("left-half")
            left, top, right, bottom = probe_at(rows)
            assert left <= 2 and abs(right - width // 2) < 6 and bottom >= height - 3, (left, top, right, bottom)
            title_bar_over(rows)
            press_after_pointer(session, "-M", "logo", "-k", "Down", "-m", "logo")
            _, _, rows = shot("window-again")
            left, top, right, bottom = probe_at(rows)
            assert (right - left, bottom - top) == (479, 319), (left, top, right, bottom)

            # The menu of green: its second line is Right Half.
            x, y = title_bar_over(rows)["full screen"]
            click_at(session, x, y, "right")
            shot("split-menu")
            press_after_pointer(session, "-k", "Down", "-k", "Down", "-k", "Return")
            _, _, rows = shot("right-half")
            left, top, right, bottom = probe_at(rows)
            assert abs(left - width // 2) < 6 and right >= width - 3 and bottom >= height - 3, (left, top, right, bottom)

            press_after_pointer(session, "-M", "logo", "-k", "Down", "-m", "logo")
            _, _, rows = shot("window-before-minimise")
            click_at(session, *title_bar_over(rows)["minimise"])
            _, _, rows = shot("minimised")
            assert not any(close_to(px, WINDOW_PROBE_COLOUR, 8) for px in rows[height // 2])
            assert toplevels(session, "focus", "app_id:org.qt-project.qml", "state:minimized").returncode == 0
        finally:
            if process:
                stop(process)
        # Taller and wider than the screen.
        large = Path("/tmp/mfruit-large-probe.qml")
        large.write_text(WINDOW_PROBE.read_text().replace("width: 480", "width: 2400").replace("height: 320", "height: 1400"))
        large.chmod(0o644)
        assert toplevels(session, "minimize", "app_id:org.qt-project.qml").returncode == 0
        process = as_user(entry, runtime, ["/usr/lib/qt6/bin/qml", str(large)], environment, log)
        try:
            time.sleep(1.5)
            _, _, rows = shot("large")
            left, top, right, bottom = probe_at(rows)
            assert top >= bar + 24 and left <= 2, (left, top, right, bottom)
            click_at(session, *title_bar_over(rows)["close"])
            assert wait_for(lambda: process.poll() is not None, 10), "red did not close it"
        finally:
            stop(process)
    mark = len(shell_log.read_text(errors="replace"))
    assert toplevels(session, "focus", "app_id:org.qt-project.qml").returncode == 0
    wait_in_log(shell_log, mark, "(active) (maximised)")


def test_dock_stays_under_windows(session, shell, app):
    """The app's window made a plain window again (the probe's n key): the
    dock stays on the desktop where the window leaves it room, and under the
    window where it covers it (t: as tall as the screen). Maximised again
    (m), the window covers it all."""
    _, runtime, display = session
    _, log_path = shell
    start = len(log_path.read_text(errors="replace"))
    press(session, "n")
    wait_in_log(log_path, start, "mfruit-shell: dock behind the windows on HEADLESS-1")
    time.sleep(1)
    width, height, rows = grim(runtime, display, OUT / "windowed.png")
    dock = dock_height(log_path)
    # The window in the middle, 480 by 320, and under it the dock with the
    # probe's icon.
    assert close_to(rows[height // 2][width // 2], WINDOW_PROBE_COLOUR, 8), rows[height // 2][width // 2]
    assert count(rows, PROBE_ICON, 24, width // 2 - dock, width // 2 + dock, height - dock, height) > 100
    title_bar_over(rows)
    # As tall as the screen, from where it was: down over the dock, which
    # stays under it.
    press(session, "t")
    seen = []

    def covered():
        width, height, rows = grim(runtime, display, OUT / "windowed-tall.png")
        seen[:] = [rows[height - dock // 2][width // 2],
                   count(rows, PROBE_ICON, 24, width // 2 - dock, width // 2 + dock, height - dock, height)]
        return close_to(seen[0], WINDOW_PROBE_COLOUR, 8) and seen[1] == 0
    assert wait_for(covered, 5), seen
    assert "dock brought forward" not in since(log_path, start)
    start = len(log_path.read_text(errors="replace"))
    press(session, "m")
    wait_in_log(log_path, start, "mfruit-shell: dock hidden on HEADLESS-1")
    time.sleep(1)


def home_page(layout):
    """What is on the first page of a layout that home_layouts gives, in
    order: each app's name, or a folder's with its apps in braces."""
    items, item, inside = [], "", 0
    for c in layout[1:]:
        if c in ",]" and not inside:
            items.append(item.strip())
            item = ""
            if c == "]":
                break
            continue
        inside += (c == "{") - (c == "}")
        item += c
    return items


def folder_icon(log_path):
    """The middle of the first folder's icon on the home screen, and its
    name."""
    log = log_path.read_text(errors="replace")
    page = home_page(home_layouts(log)[-1])
    slot = next(i for i, item in enumerate(page) if item.endswith("}"))
    grids = re.findall(r"home: grid (\d+)x(\d+) at (\d+),(\d+), cells ([\d.]+)x([\d.]+), icons (\d+)", log)
    columns, _, left, top, across, down, icon = map(float, grids[-1])
    x = left + (slot % columns + 0.5) * across
    y = top + slot // columns * down + 4 + icon / 2
    return round(x), round(y), page[slot].split("{")[0]


def test_an_open_folder_is_in_front_of_the_windows(session, shell, app):
    """A folder on the home screen opens over the apps' windows, on a surface
    of its own under the status bar, over the dimmed screen. It has the
    keyboard until it closes: with Escape, a click beside it, or something
    else that opens. Then the surface goes, and the app has the keyboard."""
    entry, runtime, display = session
    _, log_path = shell
    app_log = app[1]
    size = lambda path=log_path: len(path.read_text(errors="replace"))  # noqa: E731

    def app_in_front():
        done = as_person(entry, runtime, display, "wlrctl", "toplevel", "focus", "app_id:org.qt-project.qml")
        assert done.returncode == 0, done.stderr

    def open_folder():
        """Every window out of the way, so that the icon can be clicked."""
        start = size()
        press_after_pointer(session, "-M", "logo", "-k", "d", "-m", "logo")
        wait_in_log(log_path, start, "mfruit-shell: dock at rest on HEADLESS-1")
        x, y, name = folder_icon(log_path)
        start = size()
        click_at(session, x, y)
        log = wait_in_log(log_path, start, "folder: shown in")
        assert f"folder: open {name}\n" in log, (name, log[-3000:])
        return start

    try:
        start = open_folder()
        log = since(log_path, start)
        assert LAYER_SURFACE.findall(log) == [("2", "mfruit-shell-folder")], log[-4000:]
        assert layer_requests(log, "set_anchor")["mfruit-shell-folder"] == 15
        assert layer_requests(log, "set_exclusive_zone").get("mfruit-shell-folder", 0) == 0
        assert layer_requests(log, "set_keyboard_interactivity")["mfruit-shell-folder"] == 1
        # A window that comes now, over the whole screen, is under it.
        app_in_front()
        wait_in_log(log_path, start, "mfruit-shell: dock hidden on HEADLESS-1")
        time.sleep(1.5)
        width, height, rows = grim(runtime, display, OUT / "folder-over-app.png")
        bar = zones(log_path)["mfruit-shell-status-bar"]
        x, y, wide, tall, across, down = map(int, re.findall(
            r"folder: card at (\d+),(\d+) (\d+)x(\d+) in (\d+)x(\d+)", since(log_path, start))[-1])
        assert (across, down) == (width, height - bar)
        dimmed = rows[height // 2][8]
        assert not close_to(dimmed, WINDOW_PROBE_COLOUR, 8), "the app is not dimmed"
        assert dimmed[2] > dimmed[0], ("the app is not there", dimmed)
        for at in ((x + 6, bar + y + tall // 2), (x + wide - 6, bar + y + tall // 2)):
            assert not close_to(rows[at[1]][at[0]], dimmed, 24), ("no card over the app", at)
        # Escape: it fades away, its surface goes, and the app is as it was,
        # with the keyboard.
        start = size()
        press_after_pointer(session, "-k", "Escape")
        log = wait_in_log(log_path, start, "folder: gone")
        assert "folder: closed" in log
        width, height, rows = grim(runtime, display, OUT / "folder-closed.png")
        assert close_to(rows[height // 2][width // 2], WINDOW_PROBE_COLOUR, 8), rows[height // 2][width // 2]
        start = size(app_log)
        press(session, "x")
        wait_in_log(app_log, start, "probe: key x")

        # A click beside the card.
        open_folder()
        time.sleep(0.5)
        start = size()
        click_at(session, 8, height // 2)
        wait_in_log(log_path, start, "folder: gone")

        # Something else that opens takes its place.
        app_in_front()
        open_folder()
        start = size()
        press_after_pointer(session, "-M", "logo", "-k", "s", "-m", "logo")
        log = wait_in_log(log_path, start, "folder: gone")
        assert "control centre: open" in log, log[-3000:]
        close_control_centre(session, log_path, start)
        assert QML_ERROR.findall(log_path.read_text(errors="replace")) == []
    finally:
        app_in_front()
        time.sleep(1)


def test_dock_shows_the_app_running(shell, app):
    # The window's app ID matches the probe's StartupWMClass: the pinned
    # app has a window, and a dot.
    _, log_path = shell
    assert wait_for(lambda: "dock: mfruit-session-probe.desktop [pinned running 1 window(s)"
                    in log_path.read_text(errors="replace"), 10), log_path.read_text(errors="replace")[-4000:]
    assert "windows: org.qt-project.qml" in log_path.read_text(errors="replace")


def test_status_bar_follows_the_signals(session, status, shell, app):
    entry, runtime, display = session
    _, log_path = shell
    status.wifi_strength(20)
    status.battery_change(50, 1)
    status.bluetooth_connect(False)
    status.under_voltage(False)
    pactl(entry, runtime, "set-sink-mute", "@DEFAULT_SINK@", "1")
    for line in ("network: wifi strength 20 name mFruitNet", "bluetooth: on connected 0", "volume: 40% muted",
                 "power: battery 50 not charging warning level 1 voltage ok"):
        assert wait_for(lambda line=line: line in log_path.read_text(errors="replace"), 10), \
            (line, log_path.read_text(errors="replace")[-4000:])
    time.sleep(0.5)
    width, height, rows = grim(runtime, display, OUT / "status-changed.png")
    bar = zones(log_path)["mfruit-shell-status-bar"]
    # No bolt, and the battery is no longer red.
    assert count(rows, ORANGE, 24, width * 3 // 4, width, 0, bar) == 0
    assert count(rows, RED, 24, width * 3 // 4, width, 0, bar) == 0


def search_events(log_path, after):
    return log_path.read_text(errors="replace")[after:]


def test_super_key_opens_and_closes_search(session, shell, app):
    """The Super key, pressed and released on its own: labwc's keybind calls
    the shell's ToggleSearch over the session bus."""
    entry, runtime, display = session
    _, log_path = shell
    start = len(log_path.read_text(errors="replace"))
    pressed = as_person(entry, runtime, display, "wtype", "-k", "Super_L")
    assert pressed.returncode == 0, pressed.stderr
    assert wait_for(lambda: "search: open" in search_events(log_path, start), 5), \
        (OUT / "labwc.log").read_text(errors="replace")[-3000:] + search_events(log_path, start)[-3000:]
    log = search_events(log_path, start)
    assert "search: toggle asked for on the session bus" in log
    # Its own surface, on the overlay layer, over everything, taking the
    # keyboard.
    assert LAYER_SURFACE.findall(log) == [("3", "mfruit-shell-search")], log[-4000:]
    assert layer_requests(log, "set_keyboard_interactivity") == {"mfruit-shell-search": 1}
    assert layer_requests(log, "set_anchor") == {"mfruit-shell-search": 15}
    time.sleep(0.5)
    grim(runtime, display, OUT / "search-open.png")
    # Super again closes it.
    again = as_person(entry, runtime, display, "wtype", "-k", "Super_L")
    assert again.returncode == 0, again.stderr
    assert wait_for(lambda: "search: closed" in search_events(log_path, start), 5), search_events(log_path, start)


def test_search_finds_and_starts_an_app_quickly(session, shell, app):
    """Open search (as the Super key does), type part of a name, Return: the
    app starts. The shell's part, from the call to the app's start, is timed
    against 300 ms."""
    entry, runtime, display = session
    _, log_path = shell
    MARKER.unlink(missing_ok=True)
    start = len(log_path.read_text(errors="replace"))
    began = time.monotonic()
    call = as_person(entry, runtime, display, "busctl", "--user", "call", "org.mfruitos.Shell", "/org/mfruitos/Shell",
                     "org.mfruitos.Shell", "ToggleSearch")
    called = (time.monotonic() - began) * 1000
    assert call.returncode == 0, call.stderr
    assert wait_for(lambda: "search: shown in" in search_events(log_path, start), 5), search_events(log_path, start)
    typed = as_person(entry, runtime, display, "wtype", "mark")
    assert typed.returncode == 0, typed.stderr
    assert wait_for(lambda: 'search: "mark" -> ' in search_events(log_path, start), 5), \
        search_events(log_path, start)[-4000:]
    time.sleep(0.5)
    width, height, rows = grim(runtime, display, OUT / "search.png")
    # The result's icon, its letter on its colour for want of a picture, in
    # the card in the middle of the screen.
    assert count(rows, MARKER_ICON, 24, width // 4, width * 3 // 4, height // 6, height * 2 // 3) > 100
    entered = as_person(entry, runtime, display, "wtype", "-k", "Return")
    assert entered.returncode == 0, entered.stderr
    assert wait_for(MARKER.exists, 5), search_events(log_path, start)[-4000:]
    assert wait_for(lambda: "search: closed" in search_events(log_path, start), 5)
    log = search_events(log_path, start)
    shown = int(re.search(r"search: shown in (\d+) ms", log).group(1))
    queries = [(query, int(found), float(ms)) for query, found, ms in SEARCH_LOG.findall(log)]
    # One search a key, as the letters came.
    assert queries and queries[-1][0] == "mark" and all("mark".startswith(q) for q, _, _ in queries), queries
    assert queries[-1][1] >= 1, queries
    started = int(re.search(r"search: started mfruit-marker\.desktop in (\d+) ms", log).group(1))
    slowest = max(ms for _, _, ms in queries)
    total = called + shown + slowest + started
    (OUT / "search-times.json").write_text(json.dumps(
        {"busctl_call_ms": round(called, 1), "shown_ms": shown, "queries": queries, "started_ms": started,
         "total_ms": round(total, 1)}, indent=1) + "\n")
    assert total < 300, (called, shown, queries, started)


# The app switcher, Control Centre and notifications ----------------------------

def since(log_path, start):
    return log_path.read_text(errors="replace")[start:]


def wait_in_log(log_path, start, text, seconds=5):
    """Wait for a line from the shell after `start`, and give its log since
    then."""
    assert wait_for(lambda: text in since(log_path, start), seconds), (text, since(log_path, start)[-4000:])
    return since(log_path, start)


def press(session, *argv):
    """Keys, as from a keyboard (wtype: labwc's keybinds see them too)."""
    entry, runtime, display = session
    done = as_person(entry, runtime, display, "wtype", *argv)
    assert done.returncode == 0, done.stderr


@contextlib.contextmanager
def cable(session, screen):
    """Super+F11 pulls out this screen's cable and Super+F12 pushes one in,
    beside what the person's own rc.xml says."""
    entry = session[0]
    rc = Path(entry.pw_dir) / ".config" / "labwc" / "rc.xml"
    own = rc.read_text() if rc.exists() else None

    def read_again():
        run("pkill", "-HUP", "-u", entry.pw_name, "-x", "labwc")
        time.sleep(1)

    write_as(entry, ".config/labwc/rc.xml", CABLE.format(screen=screen))
    read_again()
    try:
        yield
    finally:
        if own is None:
            rc.unlink()
        else:
            write_as(entry, ".config/labwc/rc.xml", own)
        read_again()


def call_shell(session, method):
    """What labwc's keybinds run."""
    entry, runtime, display = session
    done = as_person(entry, runtime, display, "busctl", "--user", "call", "org.mfruitos.Shell", "/org/mfruitos/Shell",
                     "org.mfruitos.Shell", method)
    assert done.returncode == 0, done.stderr


def notify(session, *argv):
    """notify-send from a terminal, as the person; the notification's ID."""
    entry, runtime, display = session
    done = as_person(entry, runtime, display, "notify-send", "--print-id", *argv)
    assert done.returncode == 0, done.stderr
    return int(done.stdout.split()[-1])


def test_notify_send_shows_a_banner(session, shell, app):
    """Prompt 05's done-when for the notifications: notify-send from a
    terminal shows a banner."""
    entry, runtime, display = session
    _, log_path = shell
    start = len(log_path.read_text(errors="replace"))
    began = time.monotonic()
    number = notify(session, "Hello from a terminal", "Sent with notify-send")
    log = wait_in_log(log_path, start,
                      f'notifications: #{number} from "notify-send": "Hello from a terminal" banner for 5000 ms')
    shown = (time.monotonic() - began) * 1000
    assert "notifications: banners shown" in log, log
    assert f'notifications: banner for #{number} "Hello from a terminal"' in log, log
    # Its own surface, on the overlay layer over the app, at the top right
    # under the status bar (anchored to the top and the right, keeping clear
    # of the status bar's zone), never taking the keyboard.
    assert LAYER_SURFACE.findall(log) == [("3", "mfruit-shell-banners")], log[-4000:]
    assert layer_requests(log, "set_anchor") == {"mfruit-shell-banners": 1 | 8}
    assert layer_requests(log, "set_exclusive_zone") == {"mfruit-shell-banners": 0}
    assert layer_requests(log, "set_keyboard_interactivity") == {"mfruit-shell-banners": 0}
    time.sleep(1)
    width, height, rows = grim(runtime, display, OUT / "banner.png")
    bar = zones(log_path)["mfruit-shell-status-bar"]
    # The bell, grey for want of an app icon, in the banner over the app,
    # under the status bar at the right; the app beside it.
    assert count(rows, GRAY, 30, width - 380, width - 300, bar, bar + 120) > 300
    for x in (10, width // 2, width - 400):
        assert close_to(rows[bar + 60][x], WINDOW_PROBE_COLOUR, 8), (x, rows[bar + 60][x])
    # Five seconds, then it goes; the notification stays for Notification
    # Centre.
    log = wait_in_log(log_path, start, "notifications: banners gone", 10)
    assert f"notifications: #{number} banner gone" in log and f"#{number} closed" not in log, log
    (OUT / "banner-times.json").write_text(json.dumps({"notify_to_banner_ms": round(shown, 1)}) + "\n")


def test_the_pointer_holds_a_banner(session, shell, app):
    """A banner stays while the pointer is over it, although its time is up,
    and goes once the pointer leaves."""
    entry, runtime, display = session
    _, log_path = shell
    width, _, _ = grim(runtime, display, OUT / "before-held.png")
    bar = zones(log_path)["mfruit-shell-status-bar"]
    start = len(log_path.read_text(errors="replace"))
    number = notify(session, "--expire-time=1500", "--transient", "Held", "By the pointer")
    wait_in_log(log_path, start, "notifications: banners shown")
    pointer(session, "move", "-100000", "-100000")
    pointer(session, "move", str(width - 150), str(bar + 40))
    log = wait_in_log(log_path, start, f"notifications: #{number} closed")
    time.sleep(2)
    assert "notifications: banners gone" not in since(log_path, start), log[-3000:]
    grim(runtime, display, OUT / "banner-held.png")
    pointer(session, "move", "-100000", "0")
    wait_in_log(log_path, start, "notifications: banners gone")
    # The keyboard back, for the keys that follow: Shift does nothing.
    press_after_pointer(session, "-k", "Shift_L")


def test_notification_centre_keeps_them(session, shell, app):
    """Super+N (as its keybind runs): the notifications that came, then
    Escape."""
    entry, runtime, display = session
    _, log_path = shell
    start = len(log_path.read_text(errors="replace"))
    call_shell(session, "ToggleNotifications")
    log = wait_in_log(log_path, start, "notifications: centre shown in")
    assert "notifications: centre open with 1 notification(s)" in log, log
    assert LAYER_SURFACE.findall(log) == [("3", "mfruit-shell-notification-centre")], log[-4000:]
    assert layer_requests(log, "set_keyboard_interactivity") == {"mfruit-shell-notification-centre": 1}
    time.sleep(0.5)
    width, height, rows = grim(runtime, display, OUT / "notification-centre.png")
    # The notification's bell in the panel at the right; the app beside it,
    # not dimmed.
    assert count(rows, GRAY, 30, width - 390, width, 0, height // 2) > 300
    for x in (10, width // 2):
        assert close_to(rows[height // 2][x], WINDOW_PROBE_COLOUR, 8), (x, rows[height // 2][x])
    press(session, "-k", "Escape")
    wait_in_log(log_path, start, "notifications: centre closed")
    # It slides out, and a click beside it closes it too.
    time.sleep(1.5)
    _, _, rows = grim(runtime, display, OUT / "notification-centre-closed.png")
    assert close_to(rows[height // 2][width - 100], WINDOW_PROBE_COLOUR, 8), rows[height // 2][width - 100]
    start = len(log_path.read_text(errors="replace"))
    call_shell(session, "ToggleNotifications")
    wait_in_log(log_path, start, "notifications: centre shown in")
    time.sleep(1)
    click_at(session, width // 4, height // 2)
    wait_in_log(log_path, start, "notifications: centre closed")
    # The keyboard back, for the keys that follow: Shift does nothing.
    press_after_pointer(session, "-k", "Shift_L")


@pytest.fixture(scope="module")
def second_app(session, shell, app):
    """A second window, green, for the switcher to switch to."""
    entry, runtime, display = session
    probe = Path("/tmp/mfruit-second-probe.qml")
    probe.write_text(WINDOW_PROBE.read_text().replace('"mFruit session probe"', '"mFruit second probe"')
                     .replace('"#3c4fa2"', '"#2f8f5b"'))
    probe.chmod(0o644)
    log_path = OUT / "second-app.log"
    log = open(log_path, "w")
    process = as_user(entry, runtime, ["/usr/lib/qt6/bin/qml", str(probe)],
                      {"WAYLAND_DISPLAY": display, "QT_QPA_PLATFORM": "wayland", "QT_QUICK_BACKEND": "software"}, log)
    try:
        assert wait_for(lambda: "dock: mfruit-session-probe.desktop [pinned running 2 window(s)"
                        in shell[1].read_text(errors="replace"), 10), shell[1].read_text(errors="replace")[-4000:]
        time.sleep(1.5)
        yield process
    finally:
        stop(process)
        log.close()


def centre_colour(session, name):
    _, runtime, display = session
    width, height, rows = grim(runtime, display, OUT / name)
    return rows[height // 2][width // 2]


def test_alt_tab_switches_to_the_app_used_before(session, shell, app, second_app):
    """A quick Alt+Tab, as from a keyboard: labwc's keybind asks the shell,
    Alt is up before the switcher has the keyboard, and the window used
    before comes forward. Again, and the other one does."""
    _, log_path = shell
    assert close_to(centre_colour(session, "switch-before.png"), SECOND_PROBE_COLOUR, 8)
    for title, colour, picture in (("mFruit session probe", WINDOW_PROBE_COLOUR, "switch-first.png"),
                                   ("mFruit second probe", SECOND_PROBE_COLOUR, "switch-second.png")):
        start = len(log_path.read_text(errors="replace"))
        press(session, "-M", "alt", "-k", "Tab", "-m", "alt")
        log = wait_in_log(log_path, start, f'switcher: chose org.qt-project.qml "{title}"')
        assert "switcher: open with 2 window(s)" in log and "switcher: Alt was already let go" in log, log
        assert "switcher: closed" in log, log
        # Its own surface on the overlay layer, taking the keyboard: never a
        # window among the apps.
        assert LAYER_SURFACE.findall(log) == [("3", "mfruit-shell-switcher")], log[-4000:]
        assert layer_requests(log, "set_keyboard_interactivity") == {"mfruit-shell-switcher": 1}
        assert wait_for(lambda colour=colour, picture=picture:
                        close_to(centre_colour(session, picture), colour, 8), 5), (title, picture)


def test_super_tab_switcher_stays_and_closes_apps(session, shell, app, second_app):
    """Super+Tab: the switcher with no Alt to hold, which stays; Tab moves
    to the next card; Q closes that app; Escape puts the switcher away.

    (Alt held cannot be shown here: labwc tells the switcher the modifiers of
    its keyboard group, which holds the real keyboards, and wtype's virtual
    keyboard is not one of them. On a Pi the device test asks.)"""
    entry, runtime, display = session
    _, log_path = shell
    start = len(log_path.read_text(errors="replace"))
    press(session, "-M", "logo", "-k", "Tab", "-m", "logo")
    log = wait_in_log(log_path, start, "switcher: shown in")
    assert "switcher: toggle asked for on the session bus" in log, log
    assert "switcher: open with 2 window(s)" in log and "(until one is chosen)" in log, log
    assert LAYER_SURFACE.findall(log) == [("3", "mfruit-shell-switcher")], log[-4000:]
    time.sleep(0.8)
    width, height, rows = grim(runtime, display, OUT / "switcher.png")
    # It has the keyboard and stays.
    log = since(log_path, start)
    assert "Alt was already let go" not in log and "switcher: chose" not in log, log
    assert "switcher: closed" not in log, log
    # Two cards in the middle with the probe's icon, its letter on its
    # colour (both windows are the qml tool's, the Session Probe's
    # StartupWMClass), over the dimmed app.
    assert count(rows, PROBE_ICON, 20, width // 6, width * 5 // 6, height // 4, height * 3 // 4) > 3000
    # It opened on the first probe, used before the second: Tab moves to
    # the second, and Q closes it.
    press(session, "-k", "Tab")
    press(session, "-k", "q")
    log = wait_in_log(log_path, start, 'switcher: closing org.qt-project.qml "mFruit second probe"')
    assert wait_for(lambda: second_app.poll() is not None, 10), "the second probe did not close"
    assert wait_for(lambda: "dock: mfruit-session-probe.desktop [pinned running 1 window(s)"
                    in since(log_path, start), 10), since(log_path, start)[-4000:]
    time.sleep(0.5)
    assert "switcher: closed" not in since(log_path, start), since(log_path, start)
    grim(runtime, display, OUT / "switcher-one-left.png")
    press(session, "-k", "Escape")
    log = wait_in_log(log_path, start, "switcher: closed")
    assert "switcher: cancelled" in log, log
    assert wait_for(lambda: close_to(centre_colour(session, "switcher-closed.png"), WINDOW_PROBE_COLOUR, 8), 5)


def nm_wifi_enabled(status):
    import dbus
    nm = status.bus.get_object("org.freedesktop.NetworkManager", "/org/freedesktop/NetworkManager")
    return bool(nm.Get("org.freedesktop.NetworkManager", "WirelessEnabled", dbus_interface=dbus.PROPERTIES_IFACE))


def adapter_powered(status):
    import dbus
    adapter = status.bus.get_object("org.bluez", "/org/bluez/hci0")
    return bool(adapter.Get("org.bluez.Adapter1", "Powered", dbus_interface=dbus.PROPERTIES_IFACE))


def open_control_centre(session, log_path):
    start = len(log_path.read_text(errors="replace"))
    call_shell(session, "ToggleControlCentre")
    log = wait_in_log(log_path, start, "control centre: shown in")
    time.sleep(0.3)
    return start, log


def close_control_centre(session, log_path, start):
    press(session, "-k", "Escape")
    wait_in_log(log_path, start, "control centre: closed")


def test_control_centre_turns_wifi_and_bluetooth_off_and_on(session, status, shell, app):
    """Super+S (as its keybind runs), then the keyboard: Space on the Wi-Fi
    tile, which has the focus, and on the Bluetooth tile after it. The
    stand-in NetworkManager and BlueZ take the change, and the status bar
    follows their signals."""
    entry, runtime, display = session
    _, log_path = shell
    start, log = open_control_centre(session, log_path)
    assert "control centre: open" in log
    assert LAYER_SURFACE.findall(log) == [("3", "mfruit-shell-control-centre")], log[-4000:]
    assert layer_requests(log, "set_keyboard_interactivity") == {"mfruit-shell-control-centre": 1}
    assert layer_requests(log, "set_anchor") == {"mfruit-shell-control-centre": 15}
    width, height, rows = grim(runtime, display, OUT / "control-centre.png")
    # The card at the top right, Wi-Fi's and Bluetooth's glyphs on the
    # accent as they are on, over the dimmed app.
    bar = zones(log_path)["mfruit-shell-status-bar"]
    assert count(rows, ACCENT, 24, width - 360, width, bar, bar + 200) > 600
    assert not close_to(rows[height // 2][20], WINDOW_PROBE_COLOUR, 8), "the app is not dimmed"
    assert nm_wifi_enabled(status) and adapter_powered(status)
    for keys, line, changed, check in (
            (["-k", "space"], "control centre: wifi off", "network: wifi off", lambda: not nm_wifi_enabled(status)),
            (["-k", "space"], "control centre: wifi on", "network: wifi on", lambda: nm_wifi_enabled(status)),
            (["-k", "Tab", "-k", "space"], "control centre: bluetooth off", "bluetooth: off",
             lambda: not adapter_powered(status)),
            (["-k", "space"], "control centre: bluetooth on", "bluetooth: on", lambda: adapter_powered(status))):
        mark = len(log_path.read_text(errors="replace"))
        press(session, *keys)
        wait_in_log(log_path, mark, line)
        wait_in_log(log_path, mark, changed)
        assert wait_for(check, 5), line
    close_control_centre(session, log_path, start)


def test_control_centre_chooses_output_and_microphone(session, status, shell, app):
    """The arrow beside Control Centre's volume opens the outputs and the
    microphones of the session's PulseAudio, with the keyboard at the output
    in use, and the one chosen is used. Escape goes back first."""
    entry, runtime, display = session
    _, log_path = shell
    volume = re.search(r"\d+%", pactl(entry, runtime, "get-sink-volume", "null").stdout).group()
    muted = "yes" in pactl(entry, runtime, "get-sink-mute", "null").stdout
    modules = [pactl(entry, runtime, "load-module", "module-null-sink", "sink_name=jbl",
                     "sink_properties=\"device.description='JBL Flip 5' device.api=bluez\"").stdout.strip(),
               pactl(entry, runtime, "load-module", "module-null-source", "source_name=desk",
                     "description='Desk Mic'").stdout.strip(),
               pactl(entry, runtime, "load-module", "module-null-source", "source_name=usb",
                     "description='USB Mic'").stdout.strip()]
    assert all(modules), modules
    pactl(entry, runtime, "set-default-sink", "null")
    pactl(entry, runtime, "set-default-source", "desk")
    try:
        start, _ = open_control_centre(session, log_path)
        # Wi-Fi, Bluetooth, Do Not Disturb, Dark Mode, the volume, its arrow.
        press(session, *["-k", "Tab"] * 5, "-k", "space")
        time.sleep(1)
        width, _, rows = grim(runtime, display, OUT / "control-centre-output.png")
        # The one in use has the keyboard; the speaker is before it.
        press(session, "-M", "shift", "-k", "Tab", "-m", "shift")
        press(session, "-k", "space")
        wait_in_log(log_path, start, "sound: choosing output jbl")
        assert wait_for(lambda: pactl(entry, runtime, "get-default-sink").stdout.strip() == "jbl", 5)
        wait_in_log(log_path, start, "sound: output JBL Flip 5")
        # Past the other output, to the second microphone.
        press(session, *["-k", "Tab"] * 3, "-k", "space")
        wait_in_log(log_path, start, "sound: choosing input usb")
        assert wait_for(lambda: pactl(entry, runtime, "get-default-source").stdout.strip() == "usb", 5)
        time.sleep(0.5)
        grim(runtime, display, OUT / "control-centre-microphone.png")
        # The page goes, and Control Centre stays.
        press(session, "-k", "Escape")
        time.sleep(0.5)
        assert "control centre: closed" not in since(log_path, start)
        close_control_centre(session, log_path, start)
    finally:
        for module in modules:
            pactl(entry, runtime, "unload-module", module)
        pactl(entry, runtime, "set-default-sink", "null")
        pactl(entry, runtime, "set-sink-volume", "null", volume)
        pactl(entry, runtime, "set-sink-mute", "null", "1" if muted else "0")


def test_control_centre_unblocks_bluetooth_first(session, status, shell, app):
    """Bluetooth off and blocked by rfkill, as Raspberry Pi OS can leave it:
    BlueZ cannot turn the adapter on until the block is lifted. Control
    Centre writes the unblock to rfkill (a plain file here), waits for BlueZ
    to say the block has gone, and then turns the adapter on."""
    _, log_path = shell
    mark = len(log_path.read_text(errors="replace"))
    status.bluetooth_power("off-blocked", False)
    wait_in_log(log_path, mark, "bluetooth: off")
    status.rfkill.write_bytes(b"")
    start, _ = open_control_centre(session, log_path)
    try:
        # Wi-Fi has the focus, then Bluetooth.
        press(session, "-k", "Tab", "-k", "space")
        wait_in_log(log_path, start, "control centre: unblocked Bluetooth with rfkill")
        # Index 0, Bluetooth (2), every radio of the type (3), soft block off.
        assert status.rfkill.read_bytes() == b"\0\0\0\0\x02\x03\0\0"
        time.sleep(1)
        assert not adapter_powered(status), "turned on while still blocked"
        # BlueZ says the block has gone, as it does when rfkill lifts it.
        status.bluetooth_power("off", False)
        wait_in_log(log_path, start, "control centre: bluetooth /org/bluez/hci0 unblocked")
        assert wait_for(lambda: adapter_powered(status), 5)
        wait_in_log(log_path, start, "bluetooth: on")
        assert "BlueZ did not turn" not in since(log_path, start)
    finally:
        status.bluetooth_power("on", True)
        close_control_centre(session, log_path, start)


def test_a_speaker_that_links_without_its_sound_gets_it(status, shell):
    """A paired Bluetooth speaker that makes the link itself, and leaves the
    sound to the computer, has no output to choose. The shell asks BlueZ for
    the sound; also when it goes and the link stays, as when WirePlumber is
    started again; and not once the speaker is disconnected."""
    _, log_path = shell
    a2dp_sink = "0000110b-0000-1000-8000-00805f9b34fb"
    status.speaker()
    try:
        mark = len(log_path.read_text(errors="replace"))
        status.speaker_link(True)
        time.sleep(2)
        assert status.speaker_asked() == [], "the sound may be about to come by itself"
        assert wait_for(lambda: status.speaker_asked() == [a2dp_sink], 10), since(log_path, mark)
        status.speaker_sound(True)
        wait_in_log(log_path, mark, "sound: the Bluetooth speaker's sound is connected")
        time.sleep(12)
        assert status.speaker_asked() == [a2dp_sink], "it plays"

        status.speaker_sound(False)
        assert wait_for(lambda: status.speaker_asked() == [a2dp_sink] * 2, 10), since(log_path, mark)
        status.speaker_sound(True)

        # Disconnected: first the sound goes, then the link.
        status.speaker_sound(False)
        status.speaker_link(False)
        time.sleep(7)
        assert status.speaker_asked() == [a2dp_sink] * 2, "it was disconnected"
    finally:
        status.speaker_link(False)
        status.speaker_gone()


def gsetting(session, key, schema="org.gnome.desktop.interface"):
    entry, runtime, display = session
    done = as_person(entry, runtime, display, "gsettings", "get", schema, key)
    assert done.returncode == 0, done.stderr
    return done.stdout.strip()


def luminance(pixel):
    return 0.2126 * pixel[0] + 0.7152 * pixel[1] + 0.0722 * pixel[2]


def test_dark_mode_reaches_gtk_labwc_and_the_shell(session, shell, app):
    """Dark Mode in Control Centre: GNOME's color-scheme and gtk-theme in
    GSettings (for GTK apps), the labwc theme in ~/.config/labwc/rc.xml
    (for title bars), and the shell itself. Then back to light."""
    entry, runtime, display = session
    _, log_path = shell
    labwc_rc = Path(entry.pw_dir) / ".config" / "labwc" / "rc.xml"
    assert gsetting(session, "color-scheme") == "'default'" and gsetting(session, "gtk-theme") == "'mFruit'"
    start, _ = open_control_centre(session, log_path)
    # Wi-Fi, Bluetooth, Do Not Disturb, then Dark Mode.
    press(session, *["-k", "Tab"] * 3, "-k", "space")
    log = wait_in_log(log_path, start, "control centre: signal Hangup to labwc")
    assert "control centre: dark mode on" in log and "appearance: dark" in log, log
    assert f'appearance: labwc theme "mFruit-Dark" in "{labwc_rc}"' in log, log
    assert wait_for(lambda: gsetting(session, "color-scheme") == "'prefer-dark'", 5)
    assert gsetting(session, "gtk-theme") == "'mFruit-Dark'"
    assert "<name>mFruit-Dark</name>" in labwc_rc.read_text()
    time.sleep(0.5)
    grim(runtime, display, OUT / "control-centre-dark.png")
    close_control_centre(session, log_path, start)
    time.sleep(1)
    width, height, rows = grim(runtime, display, OUT / "dark.png")
    # The status bar is dark, and so is labwc's title bar over the app.
    assert luminance(rows[4][4]) < 60, rows[4][4]
    title_bar = title_bar_of_probe(session, "dark-title-bar")
    assert luminance(title_bar) < 60, title_bar
    labwc = (OUT / "labwc.log").read_text(errors="replace")
    assert not re.search(r"rc\.xml.*(error|invalid|unknown)", labwc, re.I), labwc[-3000:]
    # Back to light, the same way.
    start, _ = open_control_centre(session, log_path)
    press(session, *["-k", "Tab"] * 3, "-k", "space")
    log = wait_in_log(log_path, start, "control centre: signal Hangup to labwc")
    assert "appearance: light" in log and f'appearance: labwc theme "mFruit" in "{labwc_rc}"' in log, log
    assert wait_for(lambda: gsetting(session, "color-scheme") == "'default'", 5)
    assert gsetting(session, "gtk-theme") == "'mFruit'"
    assert "<name>mFruit</name>" in labwc_rc.read_text()
    close_control_centre(session, log_path, start)
    time.sleep(1)
    width, height, rows = grim(runtime, display, OUT / "light-again.png")
    assert close_to(rows[4][4], TITLE_BAR, 8), rows[4][4]
    title_bar = title_bar_of_probe(session, "light-title-bar")
    assert close_to(title_bar, TITLE_BAR, 8), title_bar


def test_do_not_disturb_holds_banners_back(session, shell, app):
    """Do Not Disturb in Control Centre: a notification makes no banner,
    unless it is critical; the crossed-out bell shows in the status bar."""
    entry, runtime, display = session
    _, log_path = shell
    start, _ = open_control_centre(session, log_path)
    press(session, "-k", "Tab", "-k", "Tab", "-k", "space")
    wait_in_log(log_path, start, "notifications: do not disturb on")
    close_control_centre(session, log_path, start)
    mark = len(log_path.read_text(errors="replace"))
    quiet = notify(session, "Not now", "Do Not Disturb is on")
    wait_in_log(log_path, mark, f'notifications: #{quiet} from "notify-send": "Not now" no banner (do not disturb)')
    time.sleep(1)
    assert "notifications: banners shown" not in since(log_path, mark)
    # A critical one shows all the same, until it is put away: here by the
    # app (CloseNotification).
    urgent = notify(session, "--urgency=critical", "Battery very low", "Plug in the power")
    log = wait_in_log(log_path, mark,
                      f'notifications: #{urgent} from "notify-send": "Battery very low" banner until dismissed')
    assert "notifications: banners shown" in log, log
    time.sleep(1)
    width, height, rows = grim(runtime, display, OUT / "do-not-disturb.png")
    bar = zones(log_path)["mfruit-shell-status-bar"]
    assert count(rows, RED, 30, width - 380, width - 300, bar, bar + 120) > 300
    done = as_person(entry, runtime, display, "busctl", "--user", "call", "org.freedesktop.Notifications",
                     "/org/freedesktop/Notifications", "org.freedesktop.Notifications", "CloseNotification", "u",
                     str(urgent))
    assert done.returncode == 0, done.stderr
    log = wait_in_log(log_path, mark, "notifications: banners gone")
    assert f"notifications: #{urgent} closed (reason 3)" in log, log
    # Off again.
    start, _ = open_control_centre(session, log_path)
    press(session, "-k", "Tab", "-k", "Tab", "-k", "space")
    wait_in_log(log_path, start, "notifications: do not disturb off")
    close_control_centre(session, log_path, start)


def pointer(session, *argv):
    """The pointer, as from a mouse (wlrctl, through labwc's virtual
    pointer): moves are relative."""
    entry, runtime, display = session
    done = as_person(entry, runtime, display, "wlrctl", "pointer", *argv)
    assert done.returncode == 0, done.stderr


def click_at(session, x, y, button="left"):
    """A click at (x, y): first to the top left corner, where labwc stops
    the pointer, then there."""
    pointer(session, "move", "-100000", "-100000")
    pointer(session, "move", str(x), str(y))
    pointer(session, "click", button)


def said_by(path):
    """What a stand-in was asked, a line for each. The file is there a moment
    before its first line is, and a line before its end is."""
    text = path.read_text() if path.exists() else ""
    return [json.loads(line) for line in text.splitlines(keepends=True) if line.endswith("\n")]


def press_after_pointer(session, *argv):
    """Keys after the pointer has been used. The headless seat has no
    keyboard of its own: wtype brings one, and labwc lets the last one go
    when wlrctl's pointer comes. A key pressed at once is then already down
    when the shell gets the new keyboard, and Qt ignores such a key: wait
    first, with the keyboard there."""
    press(session, "-s", "300", *argv)


def bar_items(log_path):
    """Where the status bar's buttons are, as it last logged them: each
    name's x and width, and the bar's height."""
    lines = re.findall(r"status bar: items (.*)", log_path.read_text(errors="replace"))
    assert lines, "the status bar logged no items"
    words = lines[-1].split()
    height = int(words[words.index("height") + 1])
    words = words[:words.index("height")]
    return {words[i]: (int(words[i + 1]), int(words[i + 2])) for i in range(0, len(words), 3)}, height


def middle(items, name):
    x, width = items[name]
    return x + width // 2


def test_full_screen_has_its_buttons_in_the_status_bar(session, shell, app):
    """As on a Mac: a window in full screen has its three buttons in the
    status bar. Green there makes it a window again, yellow puts it away, red
    closes it. An app closed in full screen opens in full screen the next
    time, and one left as a window opens as a window."""
    entry, runtime, display = session
    _, shell_log = shell
    environment = {"WAYLAND_DISPLAY": display, "QT_QPA_PLATFORM": "wayland", "QT_QUICK_BACKEND": "software"}
    # An app of its own: the name of its program is its app ID.
    program = Path("/tmp/mfruit-full-probe")
    shutil.copy("/usr/lib/qt6/bin/qml", program)
    program.chmod(0o755)
    app_id = "app_id:org.qt-project.mfruit-full-probe"
    names = ("windowCloseButton", "windowMinimizeButton", "windowRestoreButton")
    processes = []

    def start(name):
        log = open(OUT / f"full-probe-{name}.log", "w")
        processes.append(as_user(entry, runtime, [str(program), str(WINDOW_PROBE)], environment, log))
        assert wait_for(lambda: toplevels(session, "find", app_id).returncode == 0, 10), name
        time.sleep(1.5)

    def size(name):
        _, _, rows = grim(runtime, display, OUT / f"full-probe-{name}.png")
        left, top, right, bottom = probe_at(rows)
        return right - left + 1, bottom - top + 1

    def in_bar():
        return [name for name in names if name in bar_items(shell_log)[0]]

    def press_in_bar(name):
        assert wait_for(lambda: in_bar() == list(names), 5), bar_items(shell_log)
        items, height = bar_items(shell_log)
        click_at(session, middle(items, name), height // 2)
        time.sleep(1.5)

    assert toplevels(session, "minimize", "app_id:org.qt-project.qml").returncode == 0
    try:
        with on_a_monitor(entry):
            start("window")
            assert size("window") == (480, 320)
            assert in_bar() == [], bar_items(shell_log)
            _, _, rows = grim(runtime, display, OUT / "full-probe-before.png")
            click_at(session, *title_bar_over(rows)["full screen"])
            time.sleep(1.5)
            full = size("full")
            assert full[0] > 480 and full[1] > 320, full
            press_in_bar("windowRestoreButton")
            assert size("restored") == (480, 320)
            assert wait_for(lambda: in_bar() == [], 5), bar_items(shell_log)

            assert toplevels(session, "maximize", app_id).returncode == 0
            press_in_bar("windowMinimizeButton")
            assert toplevels(session, "find", app_id, "state:minimized").returncode == 0
            assert wait_for(lambda: in_bar() == [], 5), bar_items(shell_log)
            assert toplevels(session, "focus", app_id).returncode == 0
            press_in_bar("windowCloseButton")
            assert wait_for(lambda: toplevels(session, "find", app_id).returncode != 0, 10)

            start("again")
            assert size("again") == full
            press_in_bar("windowRestoreButton")
            assert size("again-restored") == (480, 320)
            assert toplevels(session, "close", app_id).returncode == 0
            assert wait_for(lambda: toplevels(session, "find", app_id).returncode != 0, 10)
            start("as-a-window")
            assert size("as-a-window") == (480, 320)
    finally:
        for process in processes:
            stop(process)
        program.unlink(missing_ok=True)
        toplevels(session, "focus", "app_id:org.qt-project.qml")


def test_dock_menu(session, shell, app):
    """A right click on an app in the dock opens its menu, as on a Mac, on a
    surface over everything; what is chosen with the keys happens: taken out
    of the dock, added again, which the settings keep, and shown."""
    entry, runtime, display = session
    _, log_path = shell
    settings = Path(pwd.getpwnam(PERSON).pw_dir) / ".config/mfruitos/shell.conf"
    mark = len(log_path.read_text(errors="replace"))
    assert toplevels(session, "minimize", "app_id:org.qt-project.qml").returncode == 0
    wait_in_log(log_path, mark, "windows: none shows")
    time.sleep(1)
    width, height, _ = grim(runtime, display, OUT / "dock-menu-before.png")
    # The one app in the dock is in its middle.
    at = (width // 2, height - dock_height(log_path) // 2)

    def choose(name, *downs):
        start = len(log_path.read_text(errors="replace"))
        click_at(session, *at, "right")
        said = wait_in_log(log_path, start, "dock menu: mfruit-session-probe.desktop: ")
        time.sleep(0.5)
        grim(runtime, display, OUT / f"dock-menu-{name}.png")
        keys = [word for _ in downs for word in ("-k", "Down")]
        press_after_pointer(session, *keys, "-k", "Return")
        wait_in_log(log_path, start, f"dock menu: {name} mfruit-session-probe.desktop")
        return re.findall(r"dock menu: mfruit-session-probe.desktop: (.*)", said)[-1].strip()

    shown = choose("unpin", 1, 2)
    assert shown.startswith("Show, Remove from Dock, Quit"), shown
    assert wait_for(lambda: "dock: mfruit-session-probe.desktop [running 1 window(s)" in since(log_path, mark), 10), \
        since(log_path, mark)[-3000:]
    assert "mfruit-session-probe" not in settings.read_text()
    middle_of = len(log_path.read_text(errors="replace"))
    shown = choose("pin", 1, 2)
    assert shown.startswith("Show, Add to Dock, Quit"), shown
    wait_in_log(log_path, middle_of, "dock: mfruit-session-probe.desktop [pinned running 1 window(s)")
    assert "mfruit-session-probe" in settings.read_text()
    choose("open", 1)
    assert wait_for(lambda: toplevels(session, "find", "app_id:org.qt-project.qml", "state:active").returncode == 0, 10)


def test_dragging_in_and_out_of_the_dock(session, shell, app):
    """An app dragged from the dock onto the home screen leaves the dock for
    the place where it is let go; dragged back it is in the dock where it is
    let go; and apps in the dock swap places. Only while the home screen is
    arranged. The icon that is dragged is on a surface over everything, which
    takes no input."""
    entry, runtime, display = session
    _, log_path = shell
    settings = Path(pwd.getpwnam(PERSON).pw_dir) / ".config/mfruitos/shell.conf"
    size = lambda: len(log_path.read_text(errors="replace"))  # noqa: E731
    mark = size()
    assert toplevels(session, "minimize", "app_id:org.qt-project.qml").returncode == 0
    wait_in_log(log_path, mark, "windows: none shows")
    time.sleep(1)
    width, height, before = grim(runtime, display, OUT / "dock-drag-before.png")
    dock = dock_height(log_path)
    grid = re.findall(r"home: grid (\d+)x(\d+) at (\d+),(\d+), cells ([\d.]+)x([\d.]+), icons (\d+)",
                      log_path.read_text(errors="replace"))[-1]
    columns, _, left, top, across, down, icon = map(float, grid)

    def slot(i):
        return round(left + (i % columns + 0.5) * across), round(top + i // columns * down + 4 + icon / 2)

    in_dock = (width // 2, height - dock // 2)
    first = home_page(home_layouts(log_path.read_text(errors="replace"))[-1])
    try:
        with VirtualMouse(runtime / display, width, height) as mouse:
            # Not arranged: a swipe up from the dock moves and starts nothing.
            start = size()
            mouse.press(*in_dock)
            mouse.drag(*slot(0))
            time.sleep(0.5)
            mouse.release()
            time.sleep(0.5)
            log = since(log_path, start)
            assert "dock: dragging" not in log and "from the dock" not in log and "home: saved" not in log, log
            assert "windows: " not in log, log

            # An empty place held: the home screen is arranged.
            mouse.press(8, height // 2, hold=0.9)
            mouse.release()
            wait_in_log(log_path, start, "home: arranging")

            # Out, to the first place on the page.
            start = size()
            mouse.press(*in_dock)
            mouse.drag(*slot(0))
            wait_in_log(log_path, start, "dock: dragging mfruit-session-probe.desktop")
            assert ("3", "mfruit-shell-dock-drag") in LAYER_SURFACE.findall(log_path.read_text(errors="replace"))
            time.sleep(0.7)
            _, _, rows = grim(runtime, display, OUT / "dock-drag-out.png")
            x, y = slot(0)
            half = int(icon) // 2
            assert count(rows, PROBE_ICON, 24, x - half, x + half, y - half, y + half) > 100, "no icon under the pointer"
            assert count(rows, PROBE_ICON, 24, width // 2 - dock, width // 2 + dock, height - dock, height) == 0, \
                "still in the dock"
            mouse.release()
            wait_in_log(log_path, start, "home: mfruit-session-probe.desktop from the dock")
            wait_in_log(log_path, start, "home: saved")
            page = home_page(home_layouts(log_path.read_text(errors="replace"))[-1])
            assert page[0] == "Session Probe" and page[1:len(first)] == first[:len(page) - 1][:len(first) - 1], (first, page)
            assert "mfruit-session-probe" not in settings.read_text()
            # Its window is still there, so it is in the dock as an app that runs.
            assert "dock: mfruit-session-probe.desktop [running 1 window(s)" in since(log_path, start)
            time.sleep(0.7)
            grim(runtime, display, OUT / "dock-drag-home.png")

            # Back into the dock: held, then dragged.
            start = size()
            mouse.press(*slot(0), hold=0.7)
            mouse.drag(*in_dock)
            time.sleep(0.5)
            _, _, rows = grim(runtime, display, OUT / "dock-drag-in.png")
            # In front of the dock, which is over the home screen it is from.
            x, y = in_dock
            assert count(rows, PROBE_ICON, 24, x - half, x + half, y - half, y + half) > 100, "the icon is behind the dock"
            mouse.release()
            wait_in_log(log_path, start, "home: dropped app:mfruit-session-probe.desktop on the dock")
            wait_in_log(log_path, start, "dock: mfruit-session-probe.desktop [pinned running 1 window(s)")

            # Another one beside it, at the left; then the two swap places.
            page = home_page(home_layouts(log_path.read_text(errors="replace"))[-1])
            start = size()
            mouse.press(*slot(page.index("Marker Pen")), hold=0.7)
            mouse.drag(in_dock[0] - int(icon) // 2, in_dock[1])
            time.sleep(0.5)
            mouse.release()
            wait_in_log(log_path, start, "dock: mfruit-marker.desktop [pinned], mfruit-session-probe.desktop [pinned")
            time.sleep(0.7)
            start = size()
            apart = (int(icon) + 4) // 2
            mouse.press(in_dock[0] - apart, in_dock[1])
            mouse.drag(in_dock[0] + apart, in_dock[1])
            time.sleep(0.5)
            grim(runtime, display, OUT / "dock-drag-swap.png")
            mouse.release()
            log = wait_in_log(log_path, start, "dock: mfruit-session-probe.desktop [pinned")
            assert re.search(r"dock: mfruit-session-probe.desktop \[pinned[^]]*\], mfruit-marker.desktop \[pinned\]", log), log[-3000:]
            time.sleep(0.5)
            # And out again, so that the dock is as it was.
            start = size()
            mouse.press(in_dock[0] + apart, in_dock[1])
            mouse.drag(*slot(0))
            time.sleep(0.5)
            mouse.release()
            wait_in_log(log_path, start, "home: mfruit-marker.desktop from the dock")
            # Dropping an app from the home screen left it arranging.
            mouse.click(8, height // 2)
            time.sleep(0.5)

            # From an open folder, which is over the dock, into the dock; then
            # out of it.
            start = size()
            x, y, name = folder_icon(log_path)
            mouse.click(x, y)
            wait_in_log(log_path, start, f"folder: open {name}")
            wait_in_log(log_path, start, "folder: shown in")
            wait_in_log(log_path, start, "folder: first app")
            time.sleep(1)
            one, x, y = re.findall(r"folder: first app (\S+) at (\d+),(\d+)", since(log_path, start))[-1]
            start = size()
            mouse.press(int(x), zones(log_path)["mfruit-shell-status-bar"] + int(y), hold=0.7)
            mouse.drag(in_dock[0] - int(icon) // 2, in_dock[1])
            time.sleep(0.7)
            grim(runtime, display, OUT / "dock-drag-folder.png")
            mouse.release()
            wait_in_log(log_path, start, f"dock: {one} [pinned")
            wait_in_log(log_path, start, "folder: gone")
            time.sleep(0.5)
            start = size()
            mouse.press(in_dock[0] - apart, in_dock[1])
            mouse.drag(*slot(0))
            time.sleep(0.5)
            mouse.release()
            wait_in_log(log_path, start, f"home: {one} from the dock")
            mouse.click(8, height // 2)
            time.sleep(0.5)
        assert "mfruit-session-probe" in settings.read_text() and "mfruit-marker" not in settings.read_text()
        assert "home: done arranging" in since(log_path, mark)
        assert QML_ERROR.findall(log_path.read_text(errors="replace")) == []
    finally:
        as_person(entry, runtime, display, "wlrctl", "toplevel", "focus", "app_id:org.qt-project.qml")
    assert wait_for(lambda: toplevels(session, "find", "app_id:org.qt-project.qml", "state:active").returncode == 0, 10)


def test_status_bar_menu_opens_and_switches(session, status, shell, app):
    """A click on the status bar's Wi-Fi icon opens its menu under it, on a
    surface of its own on the overlay layer that takes the keyboard; Space
    flips Wi-Fi in the stand-in NetworkManager; the pointer moving along the
    bar onto Sound's icon opens Sound's menu instead, as on a Mac; Escape
    closes it."""
    entry, runtime, display = session
    _, log_path = shell
    items, height = bar_items(log_path)
    for name in ("searchButton", "wifiButton", "bluetoothButton", "soundButton", "batteryButton",
                 "controlCentreButton", "clockButton"):
        assert name in items, (name, items)
    start = len(log_path.read_text(errors="replace"))
    click_at(session, middle(items, "wifiButton"), height // 2)
    log = wait_in_log(log_path, start, "status menu: wifi open")
    assert ("3", "mfruit-shell-menu") in LAYER_SURFACE.findall(log_path.read_text(errors="replace"))
    assert layer_requests(log_path.read_text(errors="replace"), "set_keyboard_interactivity")["mfruit-shell-menu"] == 1
    time.sleep(0.5)
    grim(runtime, display, OUT / "status-menu-wifi.png")
    assert nm_wifi_enabled(status)
    for line, changed, check in (("status menu: wifi off", "network: wifi off", lambda: not nm_wifi_enabled(status)),
                                 ("status menu: wifi on", "network: wifi on", lambda: nm_wifi_enabled(status))):
        mark = len(log_path.read_text(errors="replace"))
        press_after_pointer(session, "-k", "space")
        wait_in_log(log_path, mark, line)
        wait_in_log(log_path, mark, changed)
        assert wait_for(check, 5), line
    # Along the bar, as on a Mac: the pointer onto Sound opens Sound's menu.
    mark = len(log_path.read_text(errors="replace"))
    pointer(session, "move", str(middle(items, "soundButton") - middle(items, "wifiButton")), "0")
    wait_in_log(log_path, mark, "status menu: sound open")
    time.sleep(0.5)
    grim(runtime, display, OUT / "status-menu-sound.png")
    mark = len(log_path.read_text(errors="replace"))
    press_after_pointer(session, "-k", "Escape")
    wait_in_log(log_path, mark, "status menu: closed")


def test_control_centre_button_and_clock_switch_panels(session, shell, app):
    """The status bar stays within reach while a panel is open: the Control
    Centre button opens Control Centre; the clock, clicked while it is open,
    closes it and opens Notification Centre; the clock again closes that."""
    _, log_path = shell
    items, height = bar_items(log_path)
    start = len(log_path.read_text(errors="replace"))
    click_at(session, middle(items, "controlCentreButton"), height // 2)
    wait_in_log(log_path, start, "control centre: open")
    mark = len(log_path.read_text(errors="replace"))
    click_at(session, middle(items, "clockButton"), height // 2)
    log = wait_in_log(log_path, mark, "notifications: centre open")
    assert "control centre: closed" in log, log[-3000:]
    mark = len(log_path.read_text(errors="replace"))
    click_at(session, middle(items, "clockButton"), height // 2)
    wait_in_log(log_path, mark, "notifications: centre closed")


def test_front_app_name(session, shell, app):
    """The status bar names the app in front on its left, by its desktop
    entry's name, as a Mac's menu bar does."""
    entry, runtime, display = session
    _, log_path = shell
    assert wait_for(lambda: "status bar: front app Session Probe" in log_path.read_text(errors="replace"), 5), \
        re.findall(r"status bar: front app .*", log_path.read_text(errors="replace"))
    # The buttons the tests before used have faded back.
    time.sleep(0.5)
    grim(runtime, display, OUT / "status-bar.png")


def keyboard_visible(session):
    """What squeekboard says on the bus: "b true" or "b false"; nothing when
    it does not run."""
    return as_person(*session, "busctl", "--user", "get-property", "sm.puri.OSK0", "/sm/puri/OSK0", "sm.puri.OSK0",
                     "Visible").stdout.strip()


def test_keyboard_button_shows_squeekboard(session, shell, app):
    """The status bar's Keyboard button starts Raspberry Pi's on-screen
    keyboard, squeekboard, and shows it; a second click hides it. The button
    is there because squeekboard is installed (mfruitos-desktop) and its
    package wrote raspi-config's autostart file. It is stopped at the end:
    running, it comes up over half the screen for every text field in the
    tests after this one, and with Qt 6.8.2 it stays up when the field loses
    the focus."""
    entry, runtime, display = session
    _, log_path = shell
    items, height = bar_items(log_path)
    assert "keyboardButton" in items, items
    start = len(log_path.read_text(errors="replace"))
    click_at(session, middle(items, "keyboardButton"), height // 2)
    wait_in_log(log_path, start, "keyboard: starting")
    if not wait_for(lambda: "keyboard: shown" in since(log_path, start), 20):
        said = [line for line in since(log_path, start).splitlines()
                if re.search(r"squeekboard|keyboard:|Gtk|GLib|wayland", line, re.I)]
        pytest.skip("squeekboard did not show on the headless screen: " + " | ".join(said[-8:]))
    assert keyboard_visible(session) == "b true"
    time.sleep(1)
    width, tall, rows = grim(runtime, display, OUT / "keyboard.png")
    mark = len(log_path.read_text(errors="replace"))
    click_at(session, middle(items, "keyboardButton"), height // 2)
    wait_in_log(log_path, mark, "keyboard: hidden")
    # The tab that stands on it, at the right, hides it too. It is the first
    # thing down from the middle of the screen that was not there without it.
    time.sleep(1)
    _, _, before = grim(runtime, display, OUT / "keyboard-hidden.png")
    column = width - 44
    top = next((y for y in range(tall // 4, tall) if rows[y][column] != before[y][column]), None)
    assert top is not None and top < tall - 100, top
    mark = len(log_path.read_text(errors="replace"))
    click_at(session, middle(items, "keyboardButton"), height // 2)
    wait_in_log(log_path, mark, "keyboard: shown")
    time.sleep(1)
    click_at(session, column, top + 22)
    wait_in_log(log_path, mark, "keyboard: hidden")
    assert keyboard_visible(session) == "b false"


def test_keyboard_opens_by_itself_only_with_none_connected(session, status, shell, app):
    """With a keyboard connected (the stand-in's), a text field that is
    clicked does not bring up squeekboard, and one that the status bar's
    button brought up stays for the text field. Unplugged, the text field
    brings it up; plugged in again, it goes. squeekboard follows GNOME's
    screen-keyboard-enabled, which the shell sets. squeekboard is left
    running, with a keyboard connected: Settings' text fields, in the tests
    that follow, must not bring it up either."""
    entry, runtime, display = session
    _, log_path = shell
    size = lambda: len(log_path.read_text(errors="replace"))  # noqa: E731
    opens_by_itself = lambda: gsetting(session, "screen-keyboard-enabled",  # noqa: E731
                                       "org.gnome.desktop.a11y.applications")
    assert wait_for(lambda: opens_by_itself() == "false", 5), opens_by_itself()
    # Running, but not shown: the button starts it, if no test before did.
    if keyboard_visible(session) != "b false":
        items, height = bar_items(log_path)
        start = size()
        click_at(session, middle(items, "keyboardButton"), height // 2)
        wait_in_log(log_path, start, "keyboard: shown", 20)
        click_at(session, middle(items, "keyboardButton"), height // 2)
        wait_in_log(log_path, start, "keyboard: hidden")
    field_log = OUT / "text-field.log"
    log = open(field_log, "w")
    field = as_user(entry, runtime, ["python3", "-I", str(TEXT_FIELD)],
                    {"WAYLAND_DISPLAY": display, "GDK_BACKEND": "wayland", **session_bus_environment(runtime)}, log)
    try:
        assert wait_for(lambda: "FIELD shown" in field_log.read_text(errors="replace"), 20), field_log.read_text()
        time.sleep(1)
        click_at(session, 640, 400)
        time.sleep(2)
        assert keyboard_visible(session) == "b false"
        start = size()
        status.unplug_keyboard()
        wait_in_log(log_path, start, "keyboard: opens by itself")
        assert wait_for(lambda: opens_by_itself() == "true", 5), opens_by_itself()
        by_itself = wait_for(lambda: "keyboard: shown" in since(log_path, start), 10)
        if by_itself:
            time.sleep(1)
            grim(runtime, display, OUT / "keyboard-text-field.png")
        start = size()
        status.plug_in_keyboard()
        wait_in_log(log_path, start, "keyboard: opens with the button only")
        assert wait_for(lambda: opens_by_itself() == "false", 5), opens_by_itself()
        assert wait_for(lambda: keyboard_visible(session) == "b false", 5)
        if not by_itself:
            pytest.skip("the text field did not reach squeekboard on the headless screen: "
                        + field_log.read_text(errors="replace")[-600:])
        # From the button: it stays when the text field is entered.
        items, height = bar_items(log_path)
        start = size()
        click_at(session, middle(items, "keyboardButton"), height // 2)
        wait_in_log(log_path, start, "keyboard: shown")
        assert opens_by_itself() == "true"
        click_at(session, 640, 200)
        time.sleep(2)
        assert keyboard_visible(session) == "b true"
        click_at(session, middle(items, "keyboardButton"), height // 2)
        wait_in_log(log_path, start, "keyboard: hidden")
        assert wait_for(lambda: opens_by_itself() == "false", 5), opens_by_itself()
    finally:
        status.plug_in_keyboard()
        stop(field)
        log.close()


def test_panels_do_not_open_the_keyboard(session, status, shell, app):
    """With no keyboard connected, Control Centre, Notification Centre and a
    menu of the status bar take the keyboard, for Escape, and squeekboard
    stays away: none has a text field. Search has one, and brings it up."""
    _, log_path = shell
    size = lambda: len(log_path.read_text(errors="replace"))  # noqa: E731
    if keyboard_visible(session) != "b false":
        pytest.skip("squeekboard does not run, or shows: " + keyboard_visible(session))
    items, height = bar_items(log_path)
    start = size()
    status.unplug_keyboard()
    try:
        wait_in_log(log_path, start, "keyboard: opens by itself")
        for button in ("controlCentreButton", "clockButton", "wifiButton"):
            assert button in items, items
            click_at(session, middle(items, button), height // 2)
            time.sleep(2)
            assert keyboard_visible(session) == "b false", button
            press(session, "-k", "Escape")
            time.sleep(1)
        assert "keyboard: shown" not in since(log_path, start)
        click_at(session, middle(items, "searchButton"), height // 2)
        wait_in_log(log_path, start, "keyboard: shown", 10)
    finally:
        press(session, "-k", "Escape")
        status.plug_in_keyboard()


def wlr_randr(session, *args):
    entry, runtime, display = session
    done = as_person(entry, runtime, display, "wlr-randr", *args)
    assert done.returncode == 0, done.stdout + done.stderr
    return done.stdout


def icon_probe(session):
    """tests/qml/icon-probe.qml as the person, offscreen, with the installed
    MFruit.Shell module: one ICON line per icon."""
    entry, runtime, _ = session
    env = {"PATH": "/usr/bin:/bin", "HOME": entry.pw_dir, "XDG_RUNTIME_DIR": str(runtime),
           "QT_QPA_PLATFORM": "offscreen", "QT_QUICK_BACKEND": "software"}
    result = run("runuser", "-u", entry.pw_name, "--", "env", "-i", *(f"{k}={v}" for k, v in env.items()),
                 "timeout", "30", "/usr/lib/qt6/bin/qml", str(ICON_PROBE), check=False)
    output = result.stdout + result.stderr
    assert result.returncode == 0, output
    return output


def test_everyday_apps_are_there_and_start(session, shell, app):
    """mfruitos-desktop brings Chromium and PCManFM. Both are on the home
    screen, and PCManFM's Desktop Preferences, for a desktop mFruit OS does
    not use, is not. The shell's module finds both apps' icons. Search starts
    the file manager, and its window shows in the dock."""
    entry, runtime, display = session
    _, log_path = shell
    layout = home_layouts(log_path.read_text(errors="replace"))[-1]
    assert "Chromium Web Browser" in layout and "PCMan File Manager" not in layout, layout
    assert len(re.findall(r"[\[{ ]File[,\]}]", layout)) == 1, layout
    assert layout.count("mDeveloper") == 1 and "Development Studio" not in layout, layout
    assert "Desktop Preferences" not in layout, layout
    # Processing is an app of mFruit OS's own, and htop, which Raspberry Pi OS
    # Lite has, stays off the home screen (mfruitos-desktop's Hidden copy of
    # its entry wins over htop's own).
    assert Path("/usr/share/applications/htop.desktop").is_file()
    assert layout.count("Processing") == 1 and "htop" not in layout.lower(), layout
    assert Path("/usr/lib/NetworkManager/conf.d/mfruitos-wifi-powersave.conf").is_file()
    # Their icons, as the dock and the home screen ask for them: Chromium's
    # PNG from hicolor, the file manager's SVG from the mFruit icon theme
    # (which needs Qt's SVG icon engine). Asked for here, as the software
    # renderer the shell uses in this test draws no picture in a squircle.
    icons = {name: (url, int(status), size) for name, url, status, size in
             re.findall(r"ICON (\S+) (\S+) (-?\d+) (\d+x\d+)", icon_probe(session))}
    for name in ("system-file-manager", "chromium", "folder"):
        assert icons.get(name, (None, None, None))[1:] == (1, "64x64"), icons
    mark = len(log_path.read_text(errors="replace"))
    try:
        call = as_person(entry, runtime, display, "busctl", "--user", "call", "org.mfruitos.Shell",
                         "/org/mfruitos/Shell", "org.mfruitos.Shell", "ToggleSearch")
        assert call.returncode == 0, call.stderr
        wait_in_log(log_path, mark, "search: shown in")
        typed = as_person(entry, runtime, display, "wtype", "file manager")
        assert typed.returncode == 0, typed.stderr
        wait_in_log(log_path, mark, 'search: "file manager" -> ')
        entered = as_person(entry, runtime, display, "wtype", "-k", "Return")
        assert entered.returncode == 0, entered.stderr
        wait_in_log(log_path, mark, "search: started pcmanfm.desktop")
        assert wait_for(lambda: re.search(r"dock: .*pcmanfm\.desktop \[running 1 window\(s\)",
                                          since(log_path, mark)), 30), since(log_path, mark)[-4000:]
        time.sleep(2)
        grim(runtime, display, OUT / "file-manager.png")
    finally:
        run("pkill", "-u", PERSON, "-x", "pcmanfm", check=False)
    # Closed, it leaves the dock.
    assert wait_for(lambda: not re.search(r"pcmanfm\.desktop \[running",
                                          since(log_path, mark).rsplit("dock: ", 1)[-1]), 10), \
        since(log_path, mark)[-4000:]


def test_a_terminal_app_has_a_place_of_its_own(session, shell):
    """htop runs in a terminal, whose window would show in the dock as the
    terminal. The shell opens it with the app's name as its title and knows
    it by that, so it has that name there, as on the home screen, and is never
    the terminal, not even at first."""
    entry, runtime, display = session
    _, log_path = shell
    mark = len(log_path.read_text(errors="replace"))
    try:
        call_shell(session, "ToggleSearch")
        wait_in_log(log_path, mark, "search: shown in")
        typed = as_person(entry, runtime, display, "wtype", "busy list")
        assert typed.returncode == 0, typed.stderr
        wait_in_log(log_path, mark, 'search: "busy list" -> ')
        entered = as_person(entry, runtime, display, "wtype", "-k", "Return")
        assert entered.returncode == 0, entered.stderr
        wait_in_log(log_path, mark, f"search: started {TERMINAL_APP}")
        assert wait_for(lambda: re.search(r"dock: .*mfruit-busy-list\.desktop \[running 1 window\(s\)",
                                          since(log_path, mark)), 30), since(log_path, mark)[-4000:]
        time.sleep(2)
        width, height, rows = grim(runtime, display, OUT / "terminal-app.png")
        # In its own layout and colours: the chosen line, the accent all the
        # way across, right under the grey header.
        chosen = [y for y in range(height) if count(rows, ACCENT, 12, width // 3, width - 40, y, y + 1) > width // 3]
        assert chosen, "no orange line"
        # Maximised, though a terminal names no window type: the line goes
        # from side to side of the screen.
        assert count(rows, ACCENT, 12, 0, width, chosen[0], chosen[0] + 1) > width * 9 // 10
        assert count(rows, HTOP_HEADER, 12, width // 3, width - 40, chosen[0] - 8, chosen[0]) > width, chosen[0]
        docks = re.findall(r"dock: .*", since(log_path, mark))
        assert not [line for line in docks if re.search(r"(xterm|zutty)\S*\.desktop \[[^]]*running", line)], docks
        assert "status bar: front app Busy List" in since(log_path, mark)
        # Light or dark, as the shell is: xterm has the file in its environment.
        pid = run("pgrep", "-u", PERSON, "-x", "htop").stdout.split()[0]
        # Read as the person: root in the container may not.
        environment = run("runuser", "-u", PERSON, "--", "cat", f"/proc/{pid}/environ").stdout.split("\0")
        colours = [e for e in environment if e.startswith("XENVIRONMENT=")]
        assert colours == ["XENVIRONMENT=/usr/share/mfruitos-shell/terminal-light.xresources"], colours
        assert Path(colours[0].split("=", 1)[1]).is_file()
        assert "RESOURCE_NAME=htop" in environment
    finally:
        run("pkill", "-u", PERSON, "-x", "htop", check=False)
    assert wait_for(lambda: not re.search(r"mfruit-busy-list\.desktop \[running",
                                          since(log_path, mark).rsplit("dock: ", 1)[-1]), 10), \
        since(log_path, mark)[-4000:]


# mfruitos-core ------------------------------------------------------------------

def core(session, *argv):
    """busctl --user on org.mfruitos.Core1, as the person; the reply."""
    entry, runtime, display = session
    done = as_person(entry, runtime, display, "busctl", "--user", "--json=short", *argv[:1], "org.mfruitos.Core1",
                     "/org/mfruitos/Core1", *argv[1:])
    assert done.returncode == 0, (argv, done.stderr, (OUT / "session-bus.log").read_text(errors="replace")[-3000:])
    return json.loads(done.stdout)["data"] if done.stdout.strip() else None


def test_an_x11_app_that_names_no_type_opens_maximised_and_its_dialog_does_not(session, shell):
    """Thonny's main window names no window type and its dialogs say they are
    dialogs; both have its class. The stand-in is made as Thonny makes them,
    with Tk."""
    entry, runtime, display = session
    x11 = x_display(entry, labwc_pid(entry))
    sizes = run("runuser", "-u", entry.pw_name, "--", "env", "-i", "PATH=/usr/bin:/bin", f"HOME={entry.pw_dir}",
                f"XDG_RUNTIME_DIR={runtime}", f"DISPLAY={x11}", "python3", str(THONNY_PROBE), check=False, timeout=60)
    assert sizes.returncode == 0, sizes.stderr
    screen, main, dialog = (tuple(map(int, line.split()[1:])) for line in sizes.stdout.splitlines())
    # labwc's title bar and the status bar take the rest of the height.
    assert screen[0] - 4 <= main[0] <= screen[0] and main[1] > screen[1] * 8 // 10, sizes.stdout
    assert dialog == (300, 200), sizes.stdout


def test_thonnys_open_menu_goes_with_its_window(session, shell):
    """A menu of Thonny's is a window that labwc does not look after, and
    stayed in front of everything when Thonny was minimised. mfruitos-desktop's
    plug-in for Thonny closes it."""
    entry, runtime, display = session
    x11 = x_display(entry, labwc_pid(entry))
    plugin = "/usr/lib/python3/dist-packages/thonnycontrib/mfruit_menus.py"
    assert Path(plugin).is_file()
    log_path = OUT / "thonny-menu.log"
    log = open(log_path, "w")
    process = as_user(entry, runtime, ["python3", str(THONNY_MENU_PROBE), plugin], {"DISPLAY": x11}, log)
    said = lambda: log_path.read_text(errors="replace").splitlines()  # noqa: E731
    try:
        assert wait_for(lambda: any(line.startswith("click") for line in said()), 20), said()
        x, y = next(tuple(map(int, line.split()[1:])) for line in said() if line.startswith("click"))
        click_at(session, x, y)
        assert wait_for(lambda: said()[-1] == "open", 5), said()
        time.sleep(1)
        assert said()[-1] == "open", said()
        grim(runtime, display, OUT / "thonny-menu-open.png")
        # Up over the bar and out to the title bar, as to its button.
        pointer(session, "move", "0", "-30")
        time.sleep(0.5)
        done = as_person(entry, runtime, display, "wlrctl", "toplevel", "minimize", "app_id:Thonny")
        assert done.returncode == 0, done.stderr
        assert wait_for(lambda: said()[-1].startswith("closed"), 5), said()
        # With its window, not a moment later: a person sees 100 ms.
        assert int(said()[-1].split()[1]) < 50, said()
        time.sleep(0.5)
        grim(runtime, display, OUT / "thonny-menu-minimised.png")
    finally:
        stop(process)
        log.close()


def core_running(session):
    return core(session, "get-property", "org.mfruitos.Core1.Apps", "Running")


def test_core_lists_and_starts_apps_with_busctl(session, shell):
    """mfruitos-core, as installed: D-Bus starts it on the first call (its
    activation file), and busctl --user lists the apps and starts them. With
    no systemd here it starts them itself; the device test runs it with
    systemd. The file manager's window opens in labwc and the dock shows it;
    Running lists it until it closes."""
    entry, runtime, display = session
    _, log_path = shell
    # What labwc does on a real screen (with systemd): hand the session's
    # variables to D-Bus, for the services it starts.
    update = as_person(entry, runtime, display, "dbus-update-activation-environment", f"WAYLAND_DISPLAY={display}",
                       "XDG_CURRENT_DESKTOP=mFruit:wlroots", f"DISPLAY={x_display(entry, labwc_pid(entry))}")
    assert update.returncode == 0, update.stderr
    began = time.monotonic()
    apps = {app["id"]["data"]: app for app in core(session, "call", "org.mfruitos.Core1.Apps", "List")[0]}
    print(f"first List, with D-Bus starting mfruitos-core: {(time.monotonic() - began) * 1000:.0f} ms")

    # Its log goes to the bus's: with no systemd here, it starts apps itself.
    def bus_log():
        return (OUT / "session-bus.log").read_text(errors="replace")

    assert wait_for(lambda: "on the session bus as org.mfruitos.Core1" in bus_log(), 5), bus_log()[-3000:]
    assert "starting apps directly" in bus_log(), bus_log()[-3000:]
    names = {app_id: app["name"]["data"] for app_id, app in apps.items()}
    # The same apps the home screen shows: the test's, the everyday ones,
    # and not what mFruit OS hides.
    for app_id, name in (("mfruit-marker.desktop", "Marker Pen"), ("pcmanfm.desktop", "File"),
                         ("chromium.desktop", "Chromium Web Browser"),
                         ("mfruit-session-probe.desktop", "Session Probe")):
        assert names.get(app_id) == name, (app_id, names)
    assert "pcmanfm-desktop-pref.desktop" not in names
    assert apps["mfruit-marker.desktop"]["genericName"]["data"] == "Drawing"

    MARKER.unlink(missing_ok=True)
    [pid] = core(session, "call", "org.mfruitos.Core1.Apps", "Launch", "s", "mfruit-marker")
    assert pid > 0 and wait_for(MARKER.exists, 10)

    mark = len(log_path.read_text(errors="replace"))
    began = time.monotonic()
    [pid] = core(session, "call", "org.mfruitos.Core1.Apps", "Launch", "s", "pcmanfm.desktop")
    print(f"Launch pcmanfm: {(time.monotonic() - began) * 1000:.0f} ms")
    try:
        assert wait_for(lambda: re.search(r"dock: .*pcmanfm\.desktop \[running 1 window\(s\)",
                                          since(log_path, mark)), 30), since(log_path, mark)[-4000:]
        assert core_running(session) == ["pcmanfm.desktop"]
        app_info = core(session, "call", "org.mfruitos.Core1.Apps", "Get", "s", "pcmanfm")[0]
        assert app_info["running"]["data"] is True
        time.sleep(1)
        grim(runtime, display, OUT / "core-file-manager.png")
    finally:
        os.kill(pid, signal.SIGTERM)
    assert wait_for(lambda: core_running(session) == [], 10)

    # An app in a terminal: the window has the app's name, so the dock shows
    # the app and not the terminal.
    mark = len(log_path.read_text(errors="replace"))
    core(session, "call", "org.mfruitos.Core1.Apps", "Launch", "s", TERMINAL_APP)
    try:
        assert wait_for(lambda: re.search(r"dock: .*mfruit-busy-list\.desktop \[running 1 window\(s\)",
                                          since(log_path, mark)), 30), since(log_path, mark)[-4000:]
    finally:
        run("pkill", "-u", PERSON, "-x", "htop", check=False)
    assert wait_for(lambda: core_running(session) == [], 10)


def test_core_keeps_settings(session):
    entry, runtime, display = session
    path = Path(entry.pw_dir) / ".config" / "mfruitos" / "settings.conf"
    assert core(session, "call", "org.mfruitos.Core1.Settings", "Set", "sv", "appearance.accent", "s", "blue") is None
    assert core(session, "call", "org.mfruitos.Core1.Settings", "Get", "s", "appearance.accent") == [
        {"type": "s", "data": "blue"}]
    assert path.read_text() == "[appearance]\naccent='blue'\n"
    assert path.stat().st_uid == entry.pw_uid
    assert core(session, "call", "org.mfruitos.Core1.Settings", "Reset", "s", "appearance.accent") is None
    assert core(session, "call", "org.mfruitos.Core1.Settings", "List") == [{}]


# Settings -------------------------------------------------------------------------

def test_settings_files():
    files = files_of("mfruitos-settings")
    for path in ("/usr/bin/mfruit-settings", "/usr/share/applications/org.mfruitos.Settings.desktop",
                 "/usr/share/icons/hicolor/scalable/apps/org.mfruitos.Settings.svg",
                 "/usr/share/man/man1/mfruit-settings.1.gz"):
        assert path in files, path
    # A C++ program with its QML inside: nothing in /usr/share to load.
    assert Path("/usr/bin/mfruit-settings").read_bytes()[:4] == b"\x7fELF"
    assert not [path for path in files if path.endswith(".qml")]
    # --version and --list need no screen.
    version = run("dpkg-query", "-W", "-f", "${Version}", "mfruitos-settings").stdout.strip()
    assert run("mfruit-settings", "--version").stdout.strip() == f"mfruit-settings {version}"
    listed = run("mfruit-settings", "--list").stdout
    assert "raspberry-pi/i2c\tI2C\n" in listed and "about/kernel\tKernel\n" in listed
    wrong = run("mfruit-settings", "raspberry-pi/nothing", check=False,
                env=dict(os.environ, QT_QPA_PLATFORM="offscreen"))
    assert wrong.returncode == 2 and "see mfruit-settings --list" in wrong.stderr, wrong


def test_settings_searches_and_opens_pages_beside_the_list(session, shell):
    """Prompt 06's done-when for the Settings shell, in labwc: the window
    opens with the search field ready and a page beside the list; typing
    finds a setting, and Return shows its page with the setting picked out.
    Escape goes back to the list, where the keyboard chooses another page.
    The dock shows the window as Settings', and the home screen has the
    app."""
    entry, runtime, display = session
    _, shell_log = shell
    assert "Settings" in home_layouts(shell_log.read_text(errors="replace"))[-1]
    log_path = OUT / "settings.log"
    log = open(log_path, "w")
    mark = len(shell_log.read_text(errors="replace"))
    process = as_user(entry, runtime, ["mfruit-settings"],
                      {"WAYLAND_DISPLAY": display, "QT_QPA_PLATFORM": "wayland", "QT_QUICK_BACKEND": "software",
                       "QT_LOGGING_RULES": "mfruit.settings.debug=true", **session_bus_environment(runtime)}, log)

    def text():
        return log_path.read_text(errors="replace")

    def wait_for_line(line):
        assert wait_for(lambda: line in text(), 10), (line, text()[-4000:])

    try:
        # Its window, with the keyboard: the dock knows it by its app ID.
        assert wait_for(lambda: re.search(r"dock: .*org\.mfruitos\.Settings\.desktop \[running 1 window\(s\) active",
                                          since(shell_log, mark)), 30), since(shell_log, mark)[-4000:] + text()
        wait_for_line("mfruit.settings: showing general")
        time.sleep(1)
        width, height, rows = grim(runtime, display, OUT / "settings-list.png")
        reserved = zones(shell_log)
        bar, dock = reserved["mfruit-shell-status-bar"], reserved["mfruit-shell-dock"]
        press(session, "i2c")
        wait_for_line('mfruit.settings: search "i2c": 1 found: raspberry-pi/i2c')
        time.sleep(0.5)
        _, _, rows = grim(runtime, display, OUT / "settings-search.png")
        # One result, with the Raspberry Pi page's small red icon, on the
        # left; the page beside it is still General, whose heading is not
        # red. The window is 960 wide, its sidebar 280.
        left, page = width // 2 - 480, width // 2 - 480 + 281
        heading = (page, width, bar, height // 3)
        assert count(rows, RED, 24, left, page, bar, height - dock) > 200
        assert count(rows, RED, 24, *heading) < 20
        press(session, "-k", "Return")
        wait_for_line("mfruit.settings: showing raspberry-pi at i2c")
        time.sleep(1.5)
        _, _, rows = grim(runtime, display, OUT / "settings-page.png")
        # The page, in its place: its red icon at the top.
        assert count(rows, RED, 24, *heading) > 700, count(rows, RED, 24, *heading)
        assert re.search(r"mfruit\.settings: showed raspberry-pi after \d+ ms", text()), text()[-4000:]
        # Back in the list, at what was found; from the field, the pages.
        press(session, "-k", "Escape")
        time.sleep(0.3)
        press(session, "-M", "ctrl", "-k", "f", "-m", "ctrl")
        press(session, "-k", "Escape")
        sections = json.loads((REPO / "desktop/settings/pages.json").read_text())["sections"]
        pages = [page["id"] for section in sections for page in section["pages"]]
        for _ in range(pages.index("sound") + 1):
            press(session, "-k", "Down")
            time.sleep(0.3)
        press(session, "-k", "Return")
        wait_for_line("mfruit.settings: showing sound")
        time.sleep(1)
        _, _, rows = grim(runtime, display, OUT / "settings-another.png")
        assert count(rows, RED, 24, *heading) < 20
        assert "showing the list" not in text(), text()[-4000:]
        assert process.poll() is None, text()[-4000:]
        # Nothing went wrong in QML on the way.
        assert not re.search(r"qml: |\.qml:\d+", text()), text()[-4000:]
    finally:
        stop(process)
        log.close()


def test_settings_has_one_window_at_its_own_size(session, shell, app):
    """Settings opens as a window in the middle of the screen, over an app
    that is maximised. Opened again, it comes forward, at the page asked for:
    from behind another app, and when every window was put away. There is
    still one window. On a screen that becomes too small it fills it, and it
    is a window again when there is room."""
    entry, runtime, display = session
    _, shell_log = shell
    log_path = OUT / "settings-window.log"
    log = open(log_path, "w")
    environment = {"WAYLAND_DISPLAY": display, "QT_QPA_PLATFORM": "wayland", "QT_QUICK_BACKEND": "software",
                   "QT_LOGGING_RULES": "mfruit.settings.debug=true", **session_bus_environment(runtime)}

    def text():
        return log_path.read_text(errors="replace")

    def wait_for_line(line, times=1):
        assert wait_for(lambda: text().count(line) >= times, 15), (line, times, text()[-4000:])

    def app_in_front():
        """An app's window, or two: test_alt_tab's is of the same app."""
        done = as_person(entry, runtime, display, "wlrctl", "toplevel", "focus", "app_id:org.qt-project.qml")
        assert done.returncode == 0, done.stderr

    def is_the_app(colour):
        return close_to(colour, WINDOW_PROBE_COLOUR, 8) or close_to(colour, SECOND_PROBE_COLOUR, 8)

    def wait_for_windows(settings, start):
        """The shell's list of windows, once Settings is in it like this, and
        no other window is Settings'."""
        def last():
            lists = re.findall(r"windows: (.*org\.qt-project\.qml.*)", since(shell_log, start))
            found = [w for w in lists[-1].split(", ") if w.startswith("org.mfruitos.Settings")] if lists else []
            # Put away with the keyboard on it, a window may still be active.
            return [w.replace("(active) (minimised)", "(minimised)") for w in found]
        assert wait_for(lambda: last() == [settings], 15), (settings, since(shell_log, start)[-4000:], text()[-2000:])

    def sides(name):
        """What shows beside the window, and just inside its left edge."""
        time.sleep(1.5)
        width, height, rows = grim(runtime, display, OUT / f"settings-window-{name}.png")
        return rows[height // 2][width // 10], rows[height // 2][width // 2 - 960 // 2 + 10]

    def is_a_window(name):
        beside, inside = sides(name)
        assert is_the_app(beside) and not is_the_app(inside), (name, beside, inside)

    def open_again(*page):
        """Settings, from the home screen or a terminal, while it is open."""
        with open(OUT / "settings-window-again.log", "a") as again_log:
            again = as_user(entry, runtime, ["mfruit-settings", *page], environment, again_log)
            try:
                assert again.wait(15) == 0, (OUT / "settings-window-again.log").read_text(errors="replace")[-2000:]
            finally:
                stop(again)

    app_in_front()
    mark = len(shell_log.read_text(errors="replace"))
    process = as_user(entry, runtime, ["mfruit-settings"], environment, log)
    try:
        wait_for_line("mfruit.settings: window: 960 × 540 on a screen of 1280 × 720")
        wait_for_windows("org.mfruitos.Settings (active)", mark)
        is_a_window("first")

        # Another app in front of it.
        mark = len(shell_log.read_text(errors="replace"))
        app_in_front()
        wait_for_windows("org.mfruitos.Settings", mark)
        assert is_the_app(sides("behind")[1])
        mark = len(shell_log.read_text(errors="replace"))
        open_again("about")
        wait_for_line('mfruit.settings: window: opened again, at "about"')
        wait_for_line("mfruit.settings: showing about")
        wait_for_windows("org.mfruitos.Settings (active)", mark)
        is_a_window("again")

        # Every window out of the way, and opened from the home screen: it
        # stays on its page.
        mark = len(shell_log.read_text(errors="replace"))
        press(session, "-M", "logo", "-k", "d", "-m", "logo")
        wait_for_windows("org.mfruitos.Settings (minimised)", mark)
        mark = len(shell_log.read_text(errors="replace"))
        open_again()
        wait_for_windows("org.mfruitos.Settings (active)", mark)
        time.sleep(1.5)
        grim(runtime, display, OUT / "settings-window-from-home.png")
        assert text().count("showing about") == 1, text()[-4000:]
        # It has the keyboard: Escape goes to the row of the page it is
        # inside, General, and Down from there to the page after it.
        press(session, "-k", "Escape")
        time.sleep(0.3)
        press(session, "-k", "Down")
        time.sleep(0.3)
        press(session, "-k", "Return")
        wait_for_line("mfruit.settings: showing accessibility")

        # A screen too small for it, and back.
        mark = len(shell_log.read_text(errors="replace"))
        wlr_randr(session, "--output", "HEADLESS-1", "--scale", "1.25")
        wait_for_line("mfruit.settings: window: fills a screen of 1024 × 576")
        wait_for_windows("org.mfruitos.Settings (active) (maximised)", mark)
        time.sleep(1.5)
        grim(runtime, display, OUT / "settings-window-small-screen.png")
        mark = len(shell_log.read_text(errors="replace"))
        wlr_randr(session, "--output", "HEADLESS-1", "--scale", "1")
        wait_for_line("mfruit.settings: window: 960 × 540 on a screen of 1280 × 720", 2)
        wait_for_windows("org.mfruitos.Settings (active)", mark)
        app_in_front()
        open_again()
        is_a_window("back")

        assert process.poll() is None, text()[-4000:]
        assert not re.search(r"qml: |\.qml:\d+", text()), text()[-4000:]
    finally:
        stop(process)
        log.close()
        wlr_randr(session, "--output", "HEADLESS-1", "--scale", "1")
        # The app is every test's: in front, as it was.
        app_in_front()
        time.sleep(1)


def test_settings_wifi_page(session, shell, status):
    """The Wi-Fi page against the stand-in NetworkManager: it shows the
    network joined (mFruitNet, the status bar's) and another in range; the
    (i) beside the one joined opens its details, where Space turns Auto-Join
    off; and Space turns Wi-Fi off and on again, in NetworkManager. Without
    mfruitos-system on that bus, the country cannot be read."""
    import dbus
    entry, runtime, display = session
    nm = status._mock("org.freedesktop.NetworkManager", "/org/freedesktop")
    device = "/org/freedesktop/NetworkManager/Devices/mock_wlan0"
    neighbour = nm.AddAccessPoint(device, "Mock_AP2", "Neighbour", "00:23:F8:7E:12:BC", 2, 2412, 5400,
                                  dbus.Byte(40), 0)
    manager = dbus.Interface(status.bus.get_object("org.freedesktop.NetworkManager",
                                                   "/org/freedesktop/NetworkManager"),
                             "org.freedesktop.DBus.Properties")

    def wireless():
        return bool(manager.Get("org.freedesktop.NetworkManager", "WirelessEnabled"))

    saved = dbus.Interface(status.bus.get_object("org.freedesktop.NetworkManager",
                                                 "/org/freedesktop/NetworkManager/Settings/Mock_Con1"),
                           "org.freedesktop.NetworkManager.Settings.Connection")

    def joined_by_itself():
        return bool(saved.GetSettings()["connection"].get("autoconnect", True))

    assert wireless()
    log_path = OUT / "settings-wifi.log"
    log = open(log_path, "w")
    process = as_user(entry, runtime, ["mfruit-settings", "wifi"],
                      {"WAYLAND_DISPLAY": display, "QT_QPA_PLATFORM": "wayland", "QT_QUICK_BACKEND": "software",
                       "QT_LOGGING_RULES": "mfruit.settings.debug=true", **session_bus_environment(runtime),
                       **status.environment()}, log)

    def text():
        return log_path.read_text(errors="replace")

    def wait_for_line(line):
        assert wait_for(lambda: line in text(), 15), (line, text()[-4000:])

    try:
        wait_for_line("mfruit.settings: showing wifi")
        wait_for_line("mfruit.settings: wifi: joined to mFruitNet")
        wait_for_line("mfruit.settings: wifi: 1 networks: Neighbour")
        wait_for_line("mfruit.settings: system: not available:")
        time.sleep(1.5)
        grim(runtime, display, OUT / "settings-wifi.png")
        # From Wi-Fi's switch to the network joined, then its (i).
        for _ in range(2):
            press(session, "-k", "Tab")
            time.sleep(0.3)
        press(session, "-k", "Return")
        time.sleep(1.5)
        grim(runtime, display, OUT / "settings-wifi-details.png")
        assert joined_by_itself()
        press(session, "-k", "space")
        wait_for_line("mfruit.settings: wifi: auto-join off: mFruitNet")
        assert wait_for(lambda: not joined_by_itself(), 10), text()[-4000:]
        press(session, "-k", "Escape")
        time.sleep(1)
        # Back at the (i): Shift+Tab twice to Wi-Fi's switch.
        for _ in range(2):
            press(session, "-M", "shift", "-k", "Tab", "-m", "shift")
            time.sleep(0.3)
        press(session, "-k", "space")
        wait_for_line("mfruit.settings: wifi: turning off")
        assert wait_for(lambda: not wireless(), 10), text()[-4000:]
        wait_for_line("mfruit.settings: wifi: 0 networks:")
        time.sleep(1)
        grim(runtime, display, OUT / "settings-wifi-off.png")
        press(session, "-k", "space")
        wait_for_line("mfruit.settings: wifi: turning on")
        assert wait_for(wireless, 10), text()[-4000:]
        assert process.poll() is None, text()[-4000:]
        # Nothing went wrong in QML on the way.
        assert not re.search(r"qml: |\.qml:\d+", text()), text()[-4000:]
    finally:
        stop(process)
        log.close()
        if not wireless():
            manager.Set("org.freedesktop.NetworkManager", "WirelessEnabled", True)
        nm.RemoveAccessPoint(device, neighbour)


def test_settings_bluetooth_page(session, shell, status):
    """The Bluetooth page against the stand-in BlueZ: the keyboard paired and
    connected, a speaker nearby, the search under way while the page shows;
    and Space turns the adapter off and on again. Pairing needs a stand-in
    that calls the agent: the package build's tests have one."""
    import dbus
    entry, runtime, display = session
    adapter = status.bus.get_object("org.bluez", "/org/bluez/hci0")
    # python-dbusmock's StartDiscovery fails until a filter has been set;
    # BlueZ's does not.
    adapter.SetDiscoveryFilter(dbus.Dictionary({}, signature="sv"), dbus_interface="org.bluez.Adapter1")
    status._mock("org.bluez", status.keyboard).UpdateProperties("org.bluez.Device1", {
        "Paired": dbus.Boolean(True, variant_level=1), "Connected": dbus.Boolean(True, variant_level=1)})
    bluez = dbus.Interface(status.bus.get_object("org.bluez", "/"), "org.bluez.Mock")
    speaker = bluez.AddDevice("hci0", "11:22:33:44:55:77", "Speaker")
    assert adapter_powered(status)
    log_path = OUT / "settings-bluetooth.log"
    log = open(log_path, "w")
    process = as_user(entry, runtime, ["mfruit-settings", "bluetooth"],
                      {"WAYLAND_DISPLAY": display, "QT_QPA_PLATFORM": "wayland", "QT_QUICK_BACKEND": "software",
                       "QT_LOGGING_RULES": "mfruit.settings.debug=true", **session_bus_environment(runtime),
                       **status.environment()}, log)

    def text():
        return log_path.read_text(errors="replace")

    def wait_for_line(line):
        assert wait_for(lambda: line in text(), 15), (line, text()[-4000:])

    try:
        wait_for_line("mfruit.settings: showing bluetooth")
        wait_for_line("mfruit.settings: bluetooth: on, 1 paired, 1 connected, 1 nearby, searching")
        time.sleep(1.5)
        grim(runtime, display, OUT / "settings-bluetooth.png")
        # The keyboard is on Bluetooth's switch.
        press(session, "-k", "space")
        wait_for_line("mfruit.settings: bluetooth: turning off")
        assert wait_for(lambda: not adapter_powered(status), 10), text()[-4000:]
        wait_for_line("mfruit.settings: bluetooth: off, 1 paired")
        time.sleep(1)
        grim(runtime, display, OUT / "settings-bluetooth-off.png")
        press(session, "-k", "space")
        wait_for_line("mfruit.settings: bluetooth: turning on")
        assert wait_for(lambda: adapter_powered(status), 10), text()[-4000:]
        assert process.poll() is None, text()[-4000:]
        # Nothing went wrong in QML on the way.
        assert not re.search(r"qml: |\.qml:\d+", text()), text()[-4000:]
    finally:
        stop(process)
        log.close()
        status.bluetooth_power("on", True)
        adapter.RemoveDevice(dbus.ObjectPath(speaker), dbus_interface="org.bluez.Adapter1")


def test_settings_sound_page(session, shell, status):
    """The Sound page against the session's PulseAudio, whose outputs play
    nothing: the arrow keys change the volume, and an output that comes is
    offered, chosen with the keyboard and used."""
    entry, runtime, display = session
    # The output is every test's: it is put back as it was found.
    volume = re.search(r"\d+%", pactl(entry, runtime, "get-sink-volume", "null").stdout).group()
    muted = "yes" in pactl(entry, runtime, "get-sink-mute", "null").stdout
    pactl(entry, runtime, "set-default-sink", "null")
    pactl(entry, runtime, "set-sink-volume", "null", "40%")
    pactl(entry, runtime, "set-sink-mute", "null", "0")
    log_path = OUT / "settings-sound.log"
    log = open(log_path, "w")
    process = as_user(entry, runtime, ["mfruit-settings", "sound"],
                      {"WAYLAND_DISPLAY": display, "QT_QPA_PLATFORM": "wayland", "QT_QUICK_BACKEND": "software",
                       "QT_LOGGING_RULES": "mfruit.settings.debug=true", **session_bus_environment(runtime),
                       **status.environment()}, log)
    module = None

    def text():
        return log_path.read_text(errors="replace")

    def wait_for_line(line):
        assert wait_for(lambda: line in text(), 15), (line, text()[-4000:])

    try:
        wait_for_line("mfruit.settings: showing sound")
        wait_for_line("mfruit.settings: sound: output Null Output 40% (1), input none (0)")
        time.sleep(1.5)
        # The keyboard is on the volume.
        press(session, "-k", "Right")
        wait_for_line("mfruit.settings: sound: output Null Output 45% (1)")
        assert " 45% " in pactl(entry, runtime, "get-sink-volume", "null").stdout
        # A speaker connects.
        module = pactl(entry, runtime, "load-module", "module-null-sink", "sink_name=jbl",
                       "sink_properties=\"device.description='JBL Flip 5' device.api=bluez\"").stdout.strip()
        wait_for_line("mfruit.settings: sound: output Null Output 45% (2)")
        grim(runtime, display, OUT / "settings-sound.png")
        # Up from the volume: the last output, then the one before it.
        for _ in range(2):
            press(session, "-M", "shift", "-k", "Tab", "-m", "shift")
        press(session, "-k", "space")
        wait_for_line("mfruit.settings: sound: choosing output jbl")
        wait_for_line("mfruit.settings: sound: output JBL Flip 5 100% (2)")
        assert pactl(entry, runtime, "get-default-sink").stdout.strip() == "jbl"
        time.sleep(0.5)
        grim(runtime, display, OUT / "settings-sound-chosen.png")
        assert process.poll() is None, text()[-4000:]
        # Nothing went wrong in QML on the way.
        assert not re.search(r"qml: |\.qml:\d+", text()), text()[-4000:]
    finally:
        stop(process)
        log.close()
        if module:
            pactl(entry, runtime, "unload-module", module)
        pactl(entry, runtime, "set-default-sink", "null")
        pactl(entry, runtime, "set-sink-volume", "null", volume)
        pactl(entry, runtime, "set-sink-mute", "null", "1" if muted else "0")


def test_settings_display_page(session, shell, status):
    """The Display page against labwc, on the session's screen, with the
    keyboard: a scale is set and kept at once; a rotation goes back by itself
    when nobody answers, and is kept when somebody does; and what was kept is
    put back by kanshi, as mfruitos-displays.service runs it at login."""
    entry, runtime, display = session
    kept = Path(entry.pw_dir) / ".config" / "mfruitos" / "displays.conf"
    assert not kept.exists()
    log_path = OUT / "settings-display.log"
    log = open(log_path, "w")
    process = as_user(entry, runtime, ["mfruit-settings", "display"],
                      {"WAYLAND_DISPLAY": display, "QT_QPA_PLATFORM": "wayland", "QT_QUICK_BACKEND": "software",
                       "QT_LOGGING_RULES": "mfruit.settings.debug=true", **session_bus_environment(runtime),
                       **status.environment()}, log)
    kanshi = kanshi_log = None

    def text():
        return log_path.read_text(errors="replace")

    def wait_for_line(line, times=1, seconds=15):
        assert wait_for(lambda: text().count(line) >= times, seconds), (line, times, text()[-4000:])

    def screen():
        """The screen's scale and rotation, as labwc says."""
        said = wlr_randr(session)
        return (float(re.search(r"Scale: ([\d.]+)", said).group(1)),
                re.search(r"Transform: (\S+)", said).group(1))

    def choose_the_next():
        """Opens the row the keyboard is on and takes the choice after the
        one in use."""
        for key in ("Return", "Down", "Return"):
            press(session, "-k", key)
            time.sleep(0.6)

    try:
        assert screen() == (1.0, "normal")
        wait_for_line("mfruit.settings: showing display")
        wait_for_line("mfruit.settings: display: HEADLESS-1 1280 × 720 ")
        time.sleep(1.5)
        # The one resolution and rate of this screen leave nothing to choose:
        # the keyboard is on the scale.
        choose_the_next()
        wait_for_line("mfruit.settings: display: scale of HEADLESS-1 to 1.25")
        wait_for_line(f"mfruit.settings: display: saved in {kept}")
        assert screen() == (1.25, "normal")
        assert "asking" not in text()
        first = kept.read_text()
        assert "scale 1.25" in first and "HEADLESS-1" in first, first
        time.sleep(1)
        grim(runtime, display, OUT / "settings-display.png")

        # The rotation, with nobody to answer.
        press(session, "-k", "Tab")
        choose_the_next()
        wait_for_line("mfruit.settings: display: asking about rotation")
        assert screen() == (1.25, "90")
        time.sleep(1)
        grim(runtime, display, OUT / "settings-display-asking.png")
        assert kept.read_text() == first
        wait_for_line("mfruit.settings: display: back to how it was", seconds=30)
        assert screen() == (1.25, "normal") and kept.read_text() == first

        # Once more, and kept.
        time.sleep(1)
        choose_the_next()
        wait_for_line("mfruit.settings: display: asking about rotation", 2)
        time.sleep(1.5)
        press(session, "-k", "Return")
        wait_for_line("mfruit.settings: display: kept")
        wait_for_line("mfruit.settings: display: saved in", 2)
        second = kept.read_text()
        assert "scale 1.25" in second and "transform 90" in second, second
        assert process.poll() is None, text()[-4000:]
        # Closed, it leaves what was kept.
        stop(process)
        assert screen() == (1.25, "90")
        # Nothing went wrong in QML on the way.
        assert not re.search(r"qml: |\.qml:\d+", text()), text()[-4000:]

        # The next login: the screen as labwc has it by itself, then kanshi.
        wlr_randr(session, "--output", "HEADLESS-1", "--scale", "1", "--transform", "normal")
        assert screen() == (1.0, "normal")
        kanshi_log = open(OUT / "kanshi.log", "w")
        kanshi = as_user(entry, runtime, ["kanshi", "--config", str(kept)], {"WAYLAND_DISPLAY": display}, kanshi_log)
        assert wait_for(lambda: screen() == (1.25, "90"), 10), \
            (screen(), second, (OUT / "kanshi.log").read_text(errors="replace")[-2000:])
        time.sleep(1)
        grim(runtime, display, OUT / "settings-display-restored.png")
        assert shell[0].poll() is None
    finally:
        # The screen is every test's: it is put back as it was found.
        for started in (process, kanshi):
            if started:
                stop(started)
        log.close()
        if kanshi_log:
            kanshi_log.close()
        kept.unlink(missing_ok=True)
        wlr_randr(session, "--output", "HEADLESS-1", "--scale", "1", "--transform", "normal")
        time.sleep(2)


def plain_png(path, width, height, colour):
    """A picture of one colour."""
    def chunk(kind, data):
        return struct.pack(">I", len(data)) + kind + data + struct.pack(">I", zlib.crc32(kind + data))
    row = b"\0" + bytes(colour) * width
    path.write_bytes(b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", width, height, 8, 2, 0, 0, 0))
                     + chunk(b"IDAT", zlib.compress(row * height)) + chunk(b"IEND", b""))


def test_settings_appearance_page(session, shell):
    """The Appearance page with the keyboard, and what it changes: GNOME's
    settings, and through the shell the GTK theme, labwc's theme and the
    wallpaper on the screen. Dark, a blue accent, light again, a drawing, and
    a picture of the person's own, of which Settings keeps a copy."""
    entry, runtime, display = session
    _, shell_log = shell
    labwc_rc = Path(entry.pw_dir) / ".config" / "labwc" / "rc.xml"
    copies = Path(entry.pw_dir) / ".local" / "share" / "mfruitos" / "wallpapers"
    picture = Path(entry.pw_dir) / "Green.PNG"
    green = (30, 120, 60)
    background = "org.gnome.desktop.background"
    log_path = OUT / "settings-appearance.log"
    log = open(log_path, "w")
    mark = len(shell_log.read_text(errors="replace"))

    def text():
        return log_path.read_text(errors="replace")

    def wait_for_line(line, seconds=15):
        assert wait_for(lambda: line in text(), seconds), (line, text()[-4000:], since(shell_log, mark)[-3000:])

    def key(*names):
        for name in names:
            press(session, *(("-M", "shift", "-k", "Tab", "-m", "shift") if name == "Backtab" else ("-k", name)))
            time.sleep(0.15)

    def look():
        """Light or dark, the accent, GTK's theme and labwc's."""
        rc = re.search(r"<name>(mFruit[^<]*)</name>", labwc_rc.read_text()) if labwc_rc.exists() else None
        return (gsetting(session, "color-scheme").strip("'"), gsetting(session, "accent-color").strip("'"),
                gsetting(session, "gtk-theme").strip("'"), rc.group(1) if rc else "mFruit")

    def wallpaper(name):
        """The screen with every window out of the way (Super+D), and back."""
        press(session, "-M", "logo", "-k", "d", "-m", "logo")
        time.sleep(1.5)
        width, height, rows = grim(runtime, display, OUT / f"wallpaper-{name}.png")
        back = len(shell_log.read_text(errors="replace"))
        press(session, "-M", "logo", "-k", "d", "-m", "logo")
        if process.poll() is None:
            # Settings has the keyboard again.
            assert wait_for(lambda: re.search(r"dock: .*org\.mfruitos\.Settings\.desktop \[running 1 window\(s\) active",
                                              since(shell_log, back)), 10), since(shell_log, back)[-3000:]
        time.sleep(1)
        # At the left edge, clear of the home screen's icons.
        return rows[height // 2][4]

    as_found = ("default", "orange", "mFruit", "mFruit")
    assert look() == as_found and gsetting(session, "picture-uri", background) == "''"
    assert not copies.exists()
    plain_png(picture, 1600, 1200, green)
    os.chown(picture, entry.pw_uid, entry.pw_gid)
    process = as_user(entry, runtime, ["mfruit-settings", "appearance"],
                      {"WAYLAND_DISPLAY": display, "QT_QPA_PLATFORM": "wayland", "QT_QUICK_BACKEND": "software",
                       "QT_QPA_PLATFORMTHEME": "gtk3", "QT_LOGGING_RULES": "mfruit.settings.debug=true",
                       **session_bus_environment(runtime)}, log)
    try:
        wait_for_line("mfruit.settings: showing appearance")
        time.sleep(1.5)
        grim(runtime, display, OUT / "settings-appearance.png")
        found = wallpaper("as-found")

        # Dark, on the first group, where the keyboard starts.
        key("Right", "space")
        wait_for_line("mfruit.settings: appearance: choosing dark")
        assert wait_for(lambda: look() == ("prefer-dark", "orange", "mFruit-Dark", "mFruit-Dark"), 5), look()
        # The accent: from orange four to the left.
        key("Tab", "Left", "Left", "Left", "Left", "Return")
        wait_for_line("mfruit.settings: appearance: choosing accent blue")
        assert wait_for(lambda: look() == ("prefer-dark", "blue", "mFruit-Blue-Dark", "mFruit-Blue-Dark"), 5), look()
        assert "appearance: accent blue" in since(shell_log, mark)
        time.sleep(1.5)
        grim(runtime, display, OUT / "settings-appearance-dark-blue.png")
        key("Backtab", "Left", "space")
        assert wait_for(lambda: look() == ("default", "blue", "mFruit-Blue", "mFruit-Blue"), 5), look()

        # A drawing: Citrus is the first after the gradient.
        before = wallpaper("accent-blue")
        key("Tab", "Tab", "Right", "Return")
        wait_for_line("mfruit.settings: appearance: choosing wallpaper citrus")
        folder = "file:///usr/share/backgrounds/mfruitos"
        assert wait_for(lambda: gsetting(session, "picture-uri", background) == f"'{folder}/citrus-light.svg'", 5)
        assert gsetting(session, "picture-uri-dark", background) == f"'{folder}/citrus-dark.svg'"
        wait_in_log(shell_log, mark, "appearance: wallpaper /usr/share/backgrounds/mfruitos/citrus-light.svg")
        time.sleep(1)
        citrus = wallpaper("citrus")
        # Its warm sky (#ffe9cf to #ffd3a1), where the gradient was bluish.
        assert citrus[0] > 235 and citrus[0] - citrus[2] > 35, (before, citrus)
        assert before[2] >= before[0], (before, citrus)

        # One's own picture: the sheet opens where there are some, here the
        # home folder, with the keyboard on the newest. Return shows that one
        # large, and once more chooses it.
        key("Tab", "Return")
        time.sleep(3)
        width, height, rows = grim(runtime, display, OUT / "settings-appearance-chooser.png")
        small = count(rows, green, 8, 0, width, 0, height)
        assert small > 2000, "the picture itself shows"
        key("Return")
        time.sleep(1)
        width, height, rows = grim(runtime, display, OUT / "settings-appearance-chosen.png")
        assert count(rows, green, 8, 0, width, 0, height) > 2 * small, "the picture shows large"
        assert "appearance: choosing picture" not in text()
        key("Return")
        wait_for_line(f"mfruit.settings: appearance: choosing picture {copies}/picture-", 20)
        [copy] = list(copies.iterdir())
        assert copy.suffix == ".jpg" and copy.stat().st_uid == entry.pw_uid, copy
        assert wait_for(lambda: gsetting(session, "picture-uri", background) == f"'file://{copy}'", 5)
        assert gsetting(session, "picture-uri-dark", background) == f"'file://{copy}'"
        # It stays when the original is gone.
        picture.unlink()
        wait_in_log(shell_log, mark, f"appearance: wallpaper {copy}")
        time.sleep(1)
        grim(runtime, display, OUT / "settings-appearance-picture.png")
        own = wallpaper("picture")
        assert close_to(own, green, 12), own
        assert process.poll() is None, text()[-4000:]
        # Nothing went wrong in QML on the way, here or in the shell.
        assert not re.search(r"qml: |\.qml:\d+", text()), text()[-4000:]
        assert not re.search(r"\.qml:\d+", since(shell_log, mark)), since(shell_log, mark)[-4000:]
        labwc = (OUT / "labwc.log").read_text(errors="replace")
        assert not re.search(r"rc\.xml.*(error|invalid|unknown)", labwc, re.I), labwc[-3000:]
    finally:
        # The look is every test's: it is put back as it was found.
        stop(process)
        log.close()
        picture.unlink(missing_ok=True)
        for schema, name in (("org.gnome.desktop.interface", "color-scheme"),
                             ("org.gnome.desktop.interface", "accent-color"),
                             (background, "picture-uri"), (background, "picture-uri-dark")):
            as_person(entry, runtime, display, "gsettings", "reset", schema, name)
        wait_for(lambda: look() == as_found, 10)
        shutil.rmtree(copies, ignore_errors=True)
    assert look() == as_found and gsetting(session, "picture-uri", background) == "''"
    time.sleep(1)
    assert close_to(wallpaper("put-back"), found, 2) and shell[0].poll() is None


@pytest.fixture
def system_service(status):
    """The real mfruitos-system, as root on the bus that plays the system
    bus, with the image's raspi-config, polkit's stand-in saying yes, and
    stand-ins for systemd, logind and systemd-timedated, whose calls are in the folder's timedate.jsonl,
    and vcgencmd, which prints the folder's file throttled. The time zone and
    the computer's name are put back as they were."""
    folder = SYSTEM_DIR
    shutil.rmtree(folder, ignore_errors=True)
    folder.mkdir()
    # Nothing waits for a restart from an earlier test.
    waiting = Path("/run/mfruitos-system/restart-needed")
    waiting.unlink(missing_ok=True)
    actions = ("set-hostname", "set-timezone", "set-time", "set-keyboard", "raspberry-pi", "power", "clear-packages")
    (folder / "polkit.json").write_text(json.dumps(
        {**ALLOWED, **{f"org.mfruitos.system1.{action}": "yes" for action in actions}}))
    # The container's root file system has no boot partition; raspi-config
    # writes the interfaces to config.txt there.
    firmware = Path("/boot/firmware")
    firmware.mkdir(parents=True, exist_ok=True)
    for name in ("config.txt", "cmdline.txt"):
        if not (firmware / name).exists():
            shutil.copy(REPO / "tests" / "fixtures" / "pi-gen-trixie" / name, firmware / name)
    localtime, timezone = Path("/etc/localtime"), Path("/etc/timezone")
    was_link = os.readlink(localtime) if localtime.is_symlink() else None
    was_zone = timezone.read_text() if timezone.exists() else None
    hostname = Path("/etc/hostname")
    was_name = hostname.read_text()
    (folder / "throttled").write_text("throttled=0x0\n")
    vcgencmd = folder / "vcgencmd"
    vcgencmd.write_text(f'#!/bin/sh\n[ "$*" = get_throttled ] && cat {folder / "throttled"}\n')
    vcgencmd.chmod(0o755)
    env = dict(os.environ, DBUS_SYSTEM_BUS_ADDRESS=status.address, MFRUITOS_SYSTEM_VCGENCMD=str(vcgencmd))
    processes = []
    with open(OUT / "system-service.log", "w") as log:
        try:
            for name, argv in (("org.freedesktop.timedate1",
                                ["python3", str(REPO / "tests" / "fakepolkit.py"), str(folder),
                                 "org.freedesktop.login1", "org.freedesktop.systemd1", "org.freedesktop.timedate1"]),
                               ("org.mfruitos.System1", ["/usr/libexec/mfruitos-system", "--idle=0", "--debug"])):
                processes.append(subprocess.Popen(argv, env=env, stdout=log, stderr=log))
                assert wait_for(lambda name=name: status.bus.name_has_owner(name)), name
            yield folder
        finally:
            for process in reversed(processes):
                process.terminate()
                process.wait(10)
            waiting.unlink(missing_ok=True)
            if was_link is not None and os.readlink(localtime) != was_link:
                # As timedated puts one in place: never without a zone.
                new = Path("/etc/.localtime.new")
                new.symlink_to(was_link)
                new.rename(localtime)
            if was_zone is not None:
                timezone.write_text(was_zone)
            if hostname.read_text() != was_name:
                hostname.write_text(was_name)


def test_settings_accessibility_page(session, shell):
    """The Accessibility page, and what follows it: Settings' own text by the
    keyboard, and through the shell GTK's and labwc's theme with more contrast
    and labwc's own files for the pointer and for zoom. Then zoom itself, with
    the keys that the page names, as the screen shows it."""
    entry, runtime, display = session
    _, shell_log = shell
    labwc = Path(entry.pw_dir) / ".config" / "labwc"
    choices = (("org.gnome.desktop.interface", "text-scaling-factor"), ("org.gnome.desktop.interface", "cursor-size"),
               ("org.gnome.desktop.interface", "enable-animations"),
               ("org.gnome.desktop.a11y.interface", "high-contrast"),
               ("org.gnome.desktop.a11y.magnifier", "lens-mode"),
               ("org.mfruitos.desktop.a11y", "screen-keyboard-always"))
    before = {name: (labwc / name).read_bytes() if (labwc / name).exists() else None
              for name in ("rc.xml", "environment")}
    log_path = OUT / "settings-accessibility.log"
    log = open(log_path, "w")
    mark = len(shell_log.read_text(errors="replace"))

    def text():
        return log_path.read_text(errors="replace")

    def choose(schema, name, value):
        done = as_person(entry, runtime, display, "gsettings", "set", schema, name, value)
        assert done.returncode == 0, done.stderr

    def file(name):
        return (labwc / name).read_text() if (labwc / name).exists() else ""

    def screen(name):
        time.sleep(1.5)
        return grim(runtime, display, OUT / f"settings-accessibility-{name}.png")

    def differing(one, other):
        """The share of the rows that are not the same."""
        return sum(a != b for a, b in zip(one[2], other[2])) / one[1]

    process = as_user(entry, runtime, ["mfruit-settings", "accessibility"],
                      {"WAYLAND_DISPLAY": display, "QT_QPA_PLATFORM": "wayland", "QT_QUICK_BACKEND": "software",
                       "QT_LOGGING_RULES": "mfruit.settings.debug=true", **session_bus_environment(runtime)}, log)
    try:
        assert wait_for(lambda: "mfruit.settings: showing accessibility" in text(), 15), text()[-4000:]
        screen("page")
        # The keyboard starts on the slider.
        press(session, "-k", "Right", "-k", "Right")
        assert wait_for(lambda: gsetting(session, "text-scaling-factor") == "1.25", 5), \
            gsetting(session, "text-scaling-factor")
        screen("large-text")

        choose("org.gnome.desktop.a11y.interface", "high-contrast", "true")
        assert wait_for(lambda: gsetting(session, "gtk-theme") == "'mFruit-Contrast'", 5), gsetting(session, "gtk-theme")
        assert wait_for(lambda: "<name>mFruit-Contrast</name>" in file("rc.xml"), 5), file("rc.xml")
        choose("org.gnome.desktop.interface", "cursor-size", "48")
        assert wait_for(lambda: "XCURSOR_SIZE=48\n" in file("environment"), 5), file("environment")
        plain = screen("contrast")

        # Zoom: larger, off, on again, and off.
        zoom = lambda key: press(session, "-M", "logo", "-k", key, "-m", "logo")  # noqa: E731
        zoom("equal")
        larger = screen("zoomed")
        assert differing(plain, larger) > 0.5, differing(plain, larger)
        zoom("0")
        assert differing(plain, screen("zoom-off")) < 0.1
        choose("org.gnome.desktop.a11y.magnifier", "lens-mode", "true")
        assert wait_for(lambda: "<width>480</width>" in file("rc.xml"), 5), file("rc.xml")
        zoom("0")
        lens = screen("zoom-lens")
        assert 0 < differing(plain, lens) < differing(plain, larger), (differing(plain, lens), differing(plain, larger))
        zoom("0")
        screen("zoom-lens-off")

        assert process.poll() is None, text()[-4000:]
        assert not re.search(r"qml: |\.qml:\d+", text()), text()[-4000:]
        assert not re.search(r"\.qml:\d+", since(shell_log, mark)), since(shell_log, mark)[-4000:]
        said = (OUT / "labwc.log").read_text(errors="replace")
        assert not re.search(r"rc\.xml.*(error|invalid|unknown)", said, re.I), said[-3000:]
    finally:
        # Every other test's desktop is as it was.
        stop(process)
        log.close()
        for schema, name in choices:
            as_person(entry, runtime, display, "gsettings", "reset", schema, name)
        wait_for(lambda: gsetting(session, "gtk-theme") == "'mFruit'" and "480" not in file("rc.xml")
                 and "XCURSOR_SIZE=48" not in file("environment"), 10)
        for name, content in before.items():
            if content is None:
                (labwc / name).unlink(missing_ok=True)
            else:
                (labwc / name).write_bytes(content)
        run("pkill", "-HUP", "-u", PERSON, "-x", "labwc", check=False)
        time.sleep(1)
    assert gsetting(session, "gtk-theme") == "'mFruit'"


def test_settings_keyboard_page(session, shell):
    """The Keyboard & Mouse page, and what follows it: GNOME's settings, and
    through the shell labwc's own files. Then a labwc that starts with those
    files, which says the layout it has. This one has no keyboard whose layout
    could change while it runs: that takes a real one."""
    entry, runtime, display = session
    _, shell_log = shell
    labwc = Path(entry.pw_dir) / ".config" / "labwc"
    mouse, sources = "org.gnome.desktop.peripherals.mouse", "org.gnome.desktop.input-sources"
    keyboard = "org.gnome.desktop.peripherals.keyboard"
    choices = ((mouse, "speed"), (mouse, "natural-scroll"), (mouse, "double-click"), (keyboard, "delay"),
               (sources, "sources"), (sources, "xkb-options"), ("org.mfruitos.desktop.input", "scroll-speed"))
    before = {name: (labwc / name).read_bytes() if (labwc / name).exists() else None
              for name in ("rc.xml", "environment")}
    log_path = OUT / "settings-keyboard.log"
    log = open(log_path, "w")
    mark = len(shell_log.read_text(errors="replace"))

    def text():
        return log_path.read_text(errors="replace")

    def choose(schema, name, value):
        done = as_person(entry, runtime, display, "gsettings", "set", schema, name, value)
        assert done.returncode == 0, done.stderr

    def file(name):
        return (labwc / name).read_text() if (labwc / name).exists() else ""

    process = as_user(entry, runtime, ["mfruit-settings", "keyboard"],
                      {"WAYLAND_DISPLAY": display, "QT_QPA_PLATFORM": "wayland", "QT_QUICK_BACKEND": "software",
                       "QT_LOGGING_RULES": "mfruit.settings.debug=true", **session_bus_environment(runtime)}, log)
    try:
        assert wait_for(lambda: "mfruit.settings: showing keyboard" in text(), 15), text()[-4000:]
        time.sleep(1.5)
        grim(runtime, display, OUT / "settings-keyboard-page.png")
        # The keyboard starts on the slider of the pointer's speed.
        press(session, "-k", "Right", "-k", "Right")
        assert wait_for(lambda: round(float(gsetting(session, "speed", mouse)), 3) == 0.4, 5), \
            gsetting(session, "speed", mouse)
        assert wait_for(lambda: "<pointerSpeed>0.4</pointerSpeed>" in file("rc.xml"), 5), file("rc.xml")

        choose(mouse, "natural-scroll", "true")
        choose("org.mfruitos.desktop.input", "scroll-speed", "2.0")
        choose(mouse, "double-click", "600")
        choose(keyboard, "delay", "350")
        for line in ("<naturalScroll>yes</naturalScroll>", "<scrollFactor>2</scrollFactor>",
                     "<doubleClickTime>600</doubleClickTime>", "<repeatDelay>350</repeatDelay>"):
            assert wait_for(lambda: line in file("rc.xml"), 5), (line, file("rc.xml"))
        assert file("rc.xml").count('category="non-touch"') == 1, file("rc.xml")
        choose(sources, "xkb-options", "['caps:escape']")
        choose(sources, "sources", "[('xkb', 'de')]")
        assert wait_for(lambda: "XKB_DEFAULT_LAYOUT=de\n" in file("environment")
                        and re.search(r"XKB_DEFAULT_OPTIONS=\S*caps:escape", file("environment")), 5), \
            file("environment")
        time.sleep(1)
        grim(runtime, display, OUT / "settings-keyboard-chosen.png")

        assert process.poll() is None, text()[-4000:]
        assert not re.search(r"qml: |\.qml:\d+", text()), text()[-4000:]
        assert not re.search(r"\.qml:\d+", since(shell_log, mark)), since(shell_log, mark)[-4000:]

        # labwc, with the person's files alone: nothing starts in it.
        alone_path = OUT / "settings-keyboard-labwc.log"
        with open(alone_path, "w") as alone_log:
            alone = as_user(entry, runtime, ["labwc", "-d", "-C", str(labwc)], HEADLESS, alone_log)
            try:
                found = wait_for(lambda: "Found layout" in alone_path.read_text(errors="replace"), 15)
                said = alone_path.read_text(errors="replace")
                assert found and "Found layout German" in said, said[-4000:]
                assert not re.search(r"rc\.xml.*(error|invalid|unknown)|failed to create xkb", said, re.I), said[-4000:]
            finally:
                stop(alone)
        assert as_person(entry, runtime, display, "wlr-randr").returncode == 0
    finally:
        # Every other test's desktop is as it was.
        stop(process)
        log.close()
        for schema, name in choices:
            as_person(entry, runtime, display, "gsettings", "reset", schema, name)
        time.sleep(1)
        for name, content in before.items():
            if content is None:
                (labwc / name).unlink(missing_ok=True)
            else:
                (labwc / name).write_bytes(content)
        run("pkill", "-HUP", "-u", PERSON, "-x", "labwc", check=False)
        time.sleep(1)


def test_settings_desktop_dock_page(session, shell, app):
    """The Desktop & Dock page, and what follows it. The dock: larger while
    the page's slider moves, in front with windows stopping above it, and
    away. The home screen's icons. And through the shell labwc's file: a
    double-click on the title bar puts a window away, and one that is dragged
    to the edge stays as tall as it is."""
    entry, runtime, display = session
    _, shell_log = shell
    own, windows = "org.mfruitos.desktop.dock", "org.gnome.desktop.wm.preferences"
    probe = "app_id:org.qt-project.qml"
    rc = Path(entry.pw_dir) / ".config" / "labwc" / "rc.xml"
    log_path = OUT / "settings-desktop-dock.log"
    log = open(log_path, "w")
    first = len(shell_log.read_text(errors="replace"))
    environment = {"WAYLAND_DISPLAY": display, "QT_QPA_PLATFORM": "wayland", "QT_QUICK_BACKEND": "software"}
    size = lambda: len(shell_log.read_text(errors="replace"))  # noqa: E731

    def text():
        return log_path.read_text(errors="replace")

    def choose(schema, name, value):
        done = as_person(entry, runtime, display, "gsettings", "set", schema, name, value)
        assert done.returncode == 0, done.stderr

    def shot(name):
        time.sleep(1.2)
        return grim(runtime, display, OUT / f"settings-desktop-dock-{name}.png")

    # The app of the other tests is out of the way, and back at the end.
    assert toplevels(session, "minimize", probe).returncode == 0
    settings = window = None
    with on_a_monitor(entry), open(OUT / "settings-desktop-dock-app.log", "w") as window_log:
        before = rc.read_bytes() if rc.exists() else None
        try:
            settings = as_user(entry, runtime, ["mfruit-settings", "desktop-dock"],
                               {**environment, "QT_LOGGING_RULES": "mfruit.settings.debug=true",
                                **session_bus_environment(runtime)}, log)
            assert wait_for(lambda: "mfruit.settings: showing desktop-dock" in text(), 15), text()[-4000:]
            shot("page")
            # The keyboard starts on Size: a step up, and the dock comes in
            # front of the window, larger.
            small = dock_height(shell_log)
            mark = size()
            press(session, "-k", "Right")
            wait_in_log(shell_log, mark, "pixels tall")
            wait_in_log(shell_log, mark, "dock brought forward")
            assert wait_for(lambda: dock_height(shell_log) > small, 5), (small, dock_height(shell_log))
            shot("larger")
            stop(settings)
            settings = None

            window = as_user(entry, runtime, ["/usr/lib/qt6/bin/qml", str(WINDOW_PROBE)], environment, window_log)
            time.sleep(1.5)
            width, height, rows = shot("window")
            left, top, right, bottom = probe_at(rows)
            assert (right - left, bottom - top) == (479, 319), (left, top, right, bottom)
            title = (left + right) // 2 + 120, top - 12

            # Always Visible: windows stop above it.
            bar, dock = zones(shell_log)["mfruit-shell-status-bar"], dock_height(shell_log)
            mark = size()
            choose(own, "with-windows", "visible")
            wait_in_log(shell_log, mark, "dock brought forward")
            press(session, "-M", "logo", "-k", "Up", "-m", "logo")
            _, _, rows = shot("visible")
            assert zones(shell_log)["mfruit-shell-dock"] == dock, zones(shell_log)
            left, top, right, bottom = probe_at(rows)
            assert (left, top, right) == (0, bar, width - 1) and abs(bottom - (height - 1 - dock)) <= 1, \
                (left, top, right, bottom, dock)
            # Hidden: they do not, and it is away with no window there too.
            mark = size()
            choose(own, "with-windows", "hidden")
            wait_in_log(shell_log, mark, "dock hidden on")
            _, _, rows = shot("hidden")
            assert probe_at(rows) == (0, bar, width - 1, height - 1), probe_at(rows)
            press(session, "-M", "logo", "-k", "Down", "-m", "logo")
            choose(own, "with-windows", "behind")

            # The apps that only run.
            mark = size()
            choose(own, "running-apps", "false")
            shown = wait_in_log(shell_log, mark, "dock: ")
            assert "org.qt-project.qml" not in re.findall(r"^.*\bdock: .*$", shown, re.M)[-1], shown[-2000:]
            choose(own, "running-apps", "true")

            # The home screen's icons.
            mark = size()
            choose(own, "home-icon-size", "large")
            grid = re.search(r"home: grid .*, icons (\d+)", wait_in_log(shell_log, mark, "home: grid "))
            assert int(grid.group(1)) == 50, grid.group(0)

            with VirtualMouse(runtime / display, width, height) as mouse:
                # Dragged to the edge it is not split.
                choose(own, "edge-split", "false")
                assert wait_for(lambda: '<range inner="0" outer="0"/>' in rc.read_text(), 5), rc.read_text()
                time.sleep(0.5)
                mouse.press(*title)
                mouse.drag(1, height // 2)
                time.sleep(0.8)
                mouse.release()
                _, _, rows = shot("not-split")
                left, top, right, bottom = probe_at(rows)
                assert bottom - top == 319, (left, top, right, bottom)
                # Back into the middle, by what shows of its title bar.
                mouse.press(1, top - 12)
                mouse.drag(width // 2, height // 2)
                mouse.release()
                # A double-click puts it away.
                choose(windows, "action-double-click-titlebar", "minimize")
                assert wait_for(lambda: '<action name="Iconify"/>' in rc.read_text(), 5), rc.read_text()
                time.sleep(0.5)
                _, _, rows = shot("before-double-click")
                left, top, right, _ = probe_at(rows)
                mark = size()
                mouse.click((left + right) // 2 + 120, top - 12)
                mouse.click((left + right) // 2 + 120, top - 12)
                wait_in_log(shell_log, mark, "windows: none shows")

            # What the page asks to put back is there to be asked for. Not
            # asked here: the tests after this one need the dock they have.
            offered = as_person(entry, runtime, display, "busctl", "--user", "introspect", "org.mfruitos.Shell",
                                "/org/mfruitos/Shell", "org.mfruitos.Shell").stdout
            assert ".ResetDock" in offered and ".ResetHome" in offered, offered
            assert not re.search(r"qml: |\.qml:\d+", text()), text()[-4000:]
            assert not re.search(r"\.qml:\d+", since(shell_log, first)), since(shell_log, first)[-4000:]
        finally:
            # Every other test's desktop is as it was.
            for process in (settings, window):
                if process:
                    stop(process)
            log.close()
            for name in ("size", "with-windows", "running-apps", "home-icon-size", "edge-split"):
                as_person(entry, runtime, display, "gsettings", "reset", own, name)
            as_person(entry, runtime, display, "gsettings", "reset", windows, "action-double-click-titlebar")
            time.sleep(0.5)
            if before is None:
                rc.unlink(missing_ok=True)
            else:
                rc.write_bytes(before)
    toplevels(session, "focus", probe)
    assert wait_for(lambda: toplevels(session, "find", probe, "state:active").returncode == 0, 10)


def test_settings_notifications_page(session, shell):
    """The Notifications page, and the shell that follows it: Do Not Disturb,
    the hours that turn it on, how long a banner shows, and what an app may
    do, which is asked of a notification from notify-send."""
    entry, runtime, display = session
    _, shell_log = shell
    gnome, own = "org.gnome.desktop.notifications", "org.mfruitos.desktop.notifications"
    backup = f"{gnome}.application:/org/gnome/desktop/notifications/application/backup/"
    log_path = OUT / "settings-notifications.log"
    log = open(log_path, "w")

    def text():
        return log_path.read_text(errors="replace")

    def choose(schema, name, value):
        done = as_person(entry, runtime, display, "gsettings", "set", schema, name, value)
        assert done.returncode == 0, done.stderr

    def send(summary):
        """One from the app Backup; what the shell says of it."""
        start = len(shell_log.read_text(errors="replace"))
        number = notify(session, "--app-name=Backup", summary)
        line = f'notifications: #{number} from "Backup"'
        wait_in_log(shell_log, start, line)
        return next(one for one in since(shell_log, start).splitlines() if line in one)

    process = as_user(entry, runtime, ["mfruit-settings", "notifications"],
                      {"WAYLAND_DISPLAY": display, "QT_QPA_PLATFORM": "wayland", "QT_QUICK_BACKEND": "software",
                       "QT_LOGGING_RULES": "mfruit.settings.debug=true", **session_bus_environment(runtime)}, log)
    first = len(shell_log.read_text(errors="replace"))
    try:
        assert wait_for(lambda: "mfruit.settings: showing notifications" in text(), 15), text()[-4000:]
        # An app is listed once it has sent one, with the page open too.
        assert "banner for 5000 ms" in send("Saved")
        assert "'backup'" in gsetting(session, "application-children", gnome)
        assert gsetting(session, "application-id", backup) == "'Backup'"
        time.sleep(1.5)
        grim(runtime, display, OUT / "settings-notifications-page.png")

        # The keyboard starts on Do Not Disturb.
        mark = len(shell_log.read_text(errors="replace"))
        press(session, "-k", "space")
        wait_in_log(shell_log, mark, "notifications: do not disturb on")
        assert "no banner (do not disturb)" in send("Not now")
        press(session, "-k", "space")
        wait_in_log(shell_log, mark, "notifications: do not disturb off")

        # The one to try, and it is no app's.
        mark = len(shell_log.read_text(errors="replace"))
        # Four on: tst_notifications.qml holds the order.
        press(session, *["-k", "Tab"] * 4, "-k", "Return")
        wait_in_log(shell_log, mark, 'from "Settings": "This Is a Banner" banner for 5000 ms')
        time.sleep(0.8)
        grim(runtime, display, OUT / "settings-notifications-try.png")
        assert "Settings" not in gsetting(session, "application-children", gnome)

        choose(own, "banner-seconds", "10")
        assert "banner for 10000 ms" in send("For longer")
        choose(backup, "show-banners", "false")
        assert "no banner (the person's choice for it)" in send("Quietly")
        choose(backup, "enable", "false")
        assert "not shown (off)" in send("Nothing")

        # Hours that have begun, whatever the time is: they turn it on, and
        # without them it is off again.
        now = time.localtime()
        minutes = now.tm_hour * 60 + now.tm_min
        mark = len(shell_log.read_text(errors="replace"))
        choose(own, "quiet-from", str((minutes - 60) % 1440))
        choose(own, "quiet-to", str((minutes + 60) % 1440))
        choose(own, "quiet-hours", "true")
        wait_in_log(shell_log, mark, "notifications: do not disturb on")
        assert gsetting(session, "show-banners", gnome) == "false"
        time.sleep(1)
        grim(runtime, display, OUT / "settings-notifications-quiet.png")
        choose(own, "quiet-hours", "false")
        wait_in_log(shell_log, mark, "notifications: do not disturb off")

        assert process.poll() is None, text()[-4000:]
        assert not re.search(r"qml: |\.qml:\d+", text()), text()[-4000:]
        assert not re.search(r"\.qml:\d+", since(shell_log, first)), since(shell_log, first)[-4000:]
    finally:
        # Every other test's desktop is as it was.
        stop(process)
        log.close()
        for schema, names in ((own, ("quiet-hours", "quiet-from", "quiet-to", "banner-seconds")),
                              (backup, ("enable", "show-banners", "application-id")),
                              (gnome, ("show-banners", "application-children"))):
            for name in names:
                as_person(entry, runtime, display, "gsettings", "reset", schema, name)


def test_settings_startup_apps_page(session, shell):
    """The Startup Apps page with the keyboard: an app is added, turned off
    and taken out again, and the files say so."""
    entry, runtime, display = session
    log_path = OUT / "settings-startup-apps.log"
    log = open(log_path, "w")
    folder = Path(entry.pw_dir) / ".config" / "autostart"
    file = folder / "mfruit-marker.desktop"

    def text():
        return log_path.read_text(errors="replace")

    process = as_user(entry, runtime, ["mfruit-settings", "startup-apps"],
                      {"WAYLAND_DISPLAY": display, "QT_QPA_PLATFORM": "wayland", "QT_QUICK_BACKEND": "software",
                       "QT_LOGGING_RULES": "mfruit.settings.debug=true", **session_bus_environment(runtime)}, log)
    try:
        assert wait_for(lambda: "mfruit.settings: showing startup-apps" in text(), 15), text()[-4000:]
        time.sleep(1.5)
        grim(runtime, display, OUT / "settings-startup-apps-empty.png")
        # The keyboard starts on Add App.
        press(session, "-k", "Return")
        time.sleep(1.5)
        grim(runtime, display, OUT / "settings-startup-apps-add.png")
        press(session, "marker")
        time.sleep(0.5)
        press(session, "-k", "Return")
        assert wait_for(file.exists, 5), text()[-4000:]
        said = file.read_text()
        assert "X-mFruit-Added=true" in said and "Name=Marker Pen" in said
        assert file.stat().st_uid == entry.pw_uid
        write_as(entry, ".config/autostart/chat.desktop",
                 "[Desktop Entry]\nType=Application\nName=Chat\nExec=/bin/true\n")
        time.sleep(1.5)
        grim(runtime, display, OUT / "settings-startup-apps.png")
        # Its row kept the keyboard, and its switch is the next.
        press(session, "-k", "Tab", "-k", "space")
        assert wait_for(lambda: "Hidden=true" in file.read_text(), 5), file.read_text()
        time.sleep(0.8)
        grim(runtime, display, OUT / "settings-startup-apps-off.png")
        press(session, "-M", "shift", "-k", "Tab", "-m", "shift")
        press(session, "-k", "Return")
        time.sleep(0.8)
        grim(runtime, display, OUT / "settings-startup-apps-remove.png")
        press(session, "-k", "Tab", "-k", "Tab", "-k", "Return")
        assert wait_for(lambda: not file.exists(), 5), text()[-4000:]
        assert (folder / "chat.desktop").exists()
        assert process.poll() is None, text()[-4000:]
        assert not re.search(r"qml: |\.qml:\d+", text()), text()[-4000:]
    finally:
        stop(process)
        log.close()
        shutil.rmtree(folder, ignore_errors=True)


CHROMIUM_PAGE = """<!doctype html><meta name=viewport content="width=device-width"><title>mFruit OS</title>
<body style="font: 18px sans-serif; margin: 2em"><h1>A page</h1><p>Some words on it, to see how much room there is.</p>"""


@pytest.mark.parametrize("name,mode,touch", [("monitor", "1280x720", False), ("landscape", "640x480", True),
                                             ("portrait", "480x640", True)])
def test_chromium_looks_like_mfruit(session, shell, tmp_path, name, mode, touch):
    """Chromium as a new person's first start on a monitor: its tabs are in the
    title bar (it asks labwc for none). On a small touch screen, upright and on
    its side, for somebody who used it before: bigger controls, and no buttons
    of its own, as the status bar has them. This container gives it no sandbox,
    so it starts without; on a Raspberry Pi it has it."""
    entry, runtime, display = session
    _, shell_log = shell
    profile = Path(entry.pw_dir) / ".config" / "chromium"
    shutil.rmtree(profile, ignore_errors=True)
    look = Path(entry.pw_dir) / ".config" / "mfruitos" / "chromium-look"
    look.unlink(missing_ok=True)
    tmp_path.chmod(0o755)
    for parent in list(tmp_path.parents)[:2]:
        parent.chmod(0o755)
    if touch:
        write_as(entry, ".config/chromium/Default/Preferences", json.dumps({
            "browser": {"custom_chrome_frame": False}, "bookmark_bar": {"show_on_all_tabs": True},
            "extensions": {"theme": {"id": "", "system_theme": 1, "use_system": True}}}))
        write_as(entry, ".config/chromium/First Run", "")
    page = tmp_path / "page.html"
    page.write_text(CHROMIUM_PAGE)
    # The screen and the touch screen, as the kernel would tell of them.
    root = tmp_path / "root"
    connector = root / "sys/class/drm" / ("card1-DSI-1" if touch else "card1-HDMI-A-1")
    connector.mkdir(parents=True)
    for file, text in (("status", "connected"), ("enabled", "enabled"), ("modes", mode if touch else "1920x1080")):
        (connector / file).write_text(text + "\n")
    (root / "proc/bus/input").mkdir(parents=True)
    (root / "proc/bus/input/devices").write_text("B: PROP=2\n" if touch else "B: PROP=0\n")
    log_path = OUT / f"chromium-{name}.log"
    process = None

    def randr(size):
        done = as_person(entry, runtime, display, "wlr-randr", "--output", "HEADLESS-1", "--custom-mode", size + "@60Hz")
        assert done.returncode == 0, done.stderr

    with contextlib.ExitStack() as stack, open(log_path, "w") as log:
        if touch:
            stack.callback(randr, "1280x720")
            randr(mode)
            time.sleep(1)
        else:
            stack.enter_context(on_a_monitor(entry))
        mark = len(shell_log.read_text(errors="replace"))
        process = as_user(entry, runtime,
                          ["chromium", "--no-sandbox", "--disable-gpu", "--password-store=basic", "--test-type",
                           f"file://{page}"],
                          {"WAYLAND_DISPLAY": display, "WAYLAND_DEBUG": "1", "XDG_CURRENT_DESKTOP": "mFruit:wlroots",
                           "XDG_SESSION_TYPE": "wayland", "MFRUITOS_CHROMIUM_ROOT": str(root),
                           **session_bus_environment(runtime)}, log)
        stack.callback(stop, process)
        assert wait_for(lambda: re.search(r"dock: .*chromium\.desktop \[[^]]*running 1 window",
                                          since(shell_log, mark)), 60), log_path.read_text(errors="replace")[-4000:]
        time.sleep(6)
        grim(runtime, display, OUT / f"chromium-{name}.png")
        arguments = subprocess.run(["pgrep", "-a", "-u", entry.pw_name, "-o", "-f", "/usr/lib/chromium/chromium "],
                                   capture_output=True, text=True).stdout
        assert ("--top-chrome-touch-ui=enabled" in arguments) == touch, arguments
        if touch:
            # Turned while it runs: the window fits the screen again.
            randr("x".join(reversed(mode.split("x"))))
            time.sleep(3)
            grim(runtime, display, OUT / f"chromium-{name}-turned.png")
            # The window was as wide as the screen each way up, and not its
            # usual 500 at least (a pixel more is its rounding).
            widths = {int(w) for w in re.findall(r"set_window_geometry\(0, 0, (\d+), ",
                                                 log_path.read_text(errors="replace"))}
            assert widths & {480, 481} and widths & {640, 641}, widths
        press(session, "-M", "ctrl", "-k", "t", "-m", "ctrl")
        time.sleep(3)
        grim(runtime, display, OUT / f"chromium-{name}-new-tab.png")
        assert process.poll() is None, log_path.read_text(errors="replace")[-4000:]
    settings = json.loads((profile / "Default" / "Preferences").read_text())
    assert settings.get("browser", {}).get("custom_chrome_frame") is not touch, settings.get("browser")
    assert settings["extensions"]["theme"]["system_theme"] == 1
    assert settings["bookmark_bar"]["show_on_all_tabs"] is False
    # Whose title bar was asked for: 1 is its own, 2 is labwc's.
    assert f"set_mode({2 if touch else 1})" in log_path.read_text(errors="replace")


def test_settings_default_apps_page(session, shell):
    """The Default Apps page with the keyboard: Chromium opens links, pictures
    and PDFs at first, as mfruitos-desktop's list says; another app is chosen
    for pictures, every app is told of it, and Chromium can be chosen again."""
    entry, runtime, display = session
    log_path = OUT / "settings-default-apps.log"
    log = open(log_path, "w")
    own = Path(entry.pw_dir) / ".config" / "mimeapps.list"
    assert not own.exists()
    # As the systemd user manager has it, from mfruitos-desktop.
    lists = {"XDG_CONFIG_DIRS": "/etc/xdg:/usr/share/mfruitos/xdg", "XDG_CURRENT_DESKTOP": "mFruit:wlroots"}
    write_as(entry, ".local/share/applications/photos.desktop",
             "[Desktop Entry]\nType=Application\nName=Photos\nExec=/bin/true %F\nMimeType=image/png;image/jpeg;\n")
    write_as(entry, ".local/share/applications/mimeinfo.cache",
             "[MIME Cache]\nimage/png=photos.desktop;\nimage/jpeg=photos.desktop;\n")

    def text():
        return log_path.read_text(errors="replace")

    def opens(kind):
        done = subprocess.run(
            ["runuser", "-u", entry.pw_name, "--", "env", f"HOME={entry.pw_dir}", "LC_ALL=C.UTF-8",
             *(f"{k}={v}" for k, v in lists.items()), "gio", "mime", kind], capture_output=True, text=True)
        found = re.search(r"Default application for .*: (\S+)", done.stdout)
        return found.group(1) if found else done.stdout + done.stderr

    process = None
    try:
        for kind in ("x-scheme-handler/https", "image/png", "application/pdf"):
            assert opens(kind) == "chromium.desktop", opens(kind)
        assert opens("inode/directory") == "pcmanfm.desktop", opens("inode/directory")
        process = as_user(entry, runtime, ["mfruit-settings", "default-apps"],
                          {"WAYLAND_DISPLAY": display, "QT_QPA_PLATFORM": "wayland", "QT_QUICK_BACKEND": "software",
                           "QT_LOGGING_RULES": "mfruit.settings.debug=true", **lists,
                           **session_bus_environment(runtime)}, log)
        assert wait_for(lambda: "mfruit.settings: showing default-apps" in text(), 15), text()[-4000:]
        time.sleep(1.5)
        grim(runtime, display, OUT / "settings-default-apps.png")
        # The keyboard starts on Web Browser; Email and Pictures follow. The
        # list begins at the one in use: Chromium, then Photos.
        press(session, "-k", "Tab", "-k", "Tab", "-k", "Return")
        time.sleep(1.5)
        grim(runtime, display, OUT / "settings-default-apps-choose.png")
        press(session, "-k", "Down", "-k", "Return")
        assert wait_for(lambda: opens("image/png") == "photos.desktop", 5), text()[-4000:]
        assert opens("image/jpeg") == "photos.desktop" and opens("image/gif") == "chromium.desktop"
        assert own.stat().st_uid == entry.pw_uid
        time.sleep(0.8)
        grim(runtime, display, OUT / "settings-default-apps-chosen.png")
        press(session, "-k", "Return")
        time.sleep(1)
        press(session, "-k", "Up", "-k", "Return")
        assert wait_for(lambda: opens("image/png") == "chromium.desktop", 5), text()[-4000:]
        assert process.poll() is None, text()[-4000:]
        assert not re.search(r"qml: |\.qml:\d+", text()), text()[-4000:]
    finally:
        if process:
            stop(process)
        log.close()
        own.unlink(missing_ok=True)
        for name in ("photos.desktop", "mimeinfo.cache"):
            (Path(entry.pw_dir) / ".local" / "share" / "applications" / name).unlink(missing_ok=True)


def test_rest(session, shell):
    """The screen turns off once nobody has touched anything for the time that
    Settings' Lock Screen page says, and at once with Rest in Control Centre;
    a key brings it back, and does nothing else. The compositor says whether
    it is off."""
    entry, runtime, display = session
    process, log_path = shell
    schema = "org.gnome.desktop.session"
    settings_path = OUT / "settings-lock-screen.log"
    log = open(settings_path, "w")
    before = grim(runtime, display, OUT / "rest-before.png")
    settings = None

    def text():
        return settings_path.read_text(errors="replace")

    def back(start):
        # labwc has the key only once its keyboard is there.
        press_after_pointer(session, "-k", "a")
        wait_in_log(log_path, start, "rest: over, somebody is there")
        assert wait_for(lambda: since(log_path, start).rfind("rest: HEADLESS-1 is on")
                        > since(log_path, start).rfind("rest: over"), 5), since(log_path, start)[-3000:]
        time.sleep(1.5)

    try:
        # The time that the package brings, chosen on the page: up to 1 minute.
        assert gsetting(session, "idle-delay", schema) == "uint32 600"
        settings = as_user(entry, runtime, ["mfruit-settings", "lock-screen"],
                           {"WAYLAND_DISPLAY": display, "QT_QPA_PLATFORM": "wayland", "QT_QUICK_BACKEND": "software",
                            "QT_LOGGING_RULES": "mfruit.settings.debug=true", **session_bus_environment(runtime)}, log)
        assert wait_for(lambda: "mfruit.settings: showing lock-screen" in text(), 15), text()[-4000:]
        time.sleep(1.5)
        grim(runtime, display, OUT / "settings-lock-screen.png")
        press(session, "-k", "Return")
        time.sleep(1)
        grim(runtime, display, OUT / "settings-lock-screen-times.png")
        start = len(log_path.read_text(errors="replace"))
        press(session, "-k", "Up", "-k", "Up", "-k", "Up", "-k", "Return")
        assert wait_for(lambda: gsetting(session, "idle-delay", schema) == "uint32 60", 5), \
            gsetting(session, "idle-delay", schema)
        wait_in_log(log_path, start, "rest: after 60 seconds")
        assert not re.search(r"qml: |\.qml:\d+", text()), text()[-4000:]
        stop(settings)
        settings = None
        time.sleep(1)

        # Nobody is there.
        before = grim(runtime, display, OUT / "rest-before.png")
        start = len(log_path.read_text(errors="replace"))
        done = as_person(entry, runtime, display, "gsettings", "set", schema, "idle-delay", "2")
        assert done.returncode == 0, done.stderr
        wait_in_log(log_path, start, "rest: the screens fade, nobody is there", 10)
        wait_in_log(log_path, start, "rest: HEADLESS-1 is off", 10)
        # It stays off, and there is no picture of it to be had.
        time.sleep(3)
        assert "rest: over" not in since(log_path, start), since(log_path, start)[-3000:]
        env = dict(os.environ, XDG_RUNTIME_DIR=str(runtime), WAYLAND_DISPLAY=display)
        assert run("timeout", "3", "grim", str(OUT / "rest-off.png"), env=env, check=False).returncode != 0
        done = as_person(entry, runtime, display, "gsettings", "set", schema, "idle-delay", "0")
        assert done.returncode == 0, done.stderr
        back(start)
        after = grim(runtime, display, OUT / "rest-after.png")
        differing = sum(a != b for a, b in zip(before[2], after[2])) / before[1]
        # The clock may have moved on.
        assert differing < 0.1, differing

        # Asked for: Rest is before Log Out, which is before the first tile, for
        # nobody may restart or shut down here and those two are passed over.
        # ISO_Left_Tab is what a keyboard sends for Shift+Tab; wtype's Tab with
        # Shift stays a Tab, which KeyNavigation takes for the way forward.
        start = len(log_path.read_text(errors="replace"))
        call_shell(session, "ToggleControlCentre")
        wait_in_log(log_path, start, "control centre: open")
        time.sleep(1)
        press_after_pointer(session, *["-M", "shift", "-k", "ISO_Left_Tab", "-m", "shift"] * 2)
        time.sleep(0.5)
        grim(runtime, display, OUT / "control-centre-rest.png")
        press_after_pointer(session, "-k", "Return")
        wait_in_log(log_path, start, "rest: the screens fade, asked for")
        found = wait_in_log(log_path, start, "rest: HEADLESS-1 is off", 10)
        assert "control centre: closed" in found, found[-3000:]
        back(start)
        # The key went no further: search would have opened for one.
        assert QML_ERROR.findall(since(log_path, start)) == []
        assert process.poll() is None
    finally:
        if settings is not None:
            stop(settings)
        log.close()
        as_person(entry, runtime, display, "gsettings", "reset", schema, "idle-delay")
        # Nothing is left dark, or open, for the tests after this one.
        press_after_pointer(session, "-k", "Shift_L")
        said = log_path.read_text(errors="replace")
        if said.count("control centre: open") > said.count("control centre: closed"):
            press(session, "-k", "Escape")
    grim(runtime, display, OUT / "rest-done.png")


LOCK_PASSWORD = "open sesame 7"


@pytest.fixture
def lock_screen(session, shell):
    """The person has a password, and a stand-in for their systemd starts the
    lock screen and starts it again (tests/lockstarter.py). Gives its log."""
    entry, runtime, display = session
    subprocess.run(["chpasswd"], input=f"{PERSON}:{LOCK_PASSWORD}\n", text=True, check=True)
    path = OUT / "lock.log"
    log = open(path, "w")
    process = as_user(entry, runtime, ["python3", "-I", "-u", str(REPO / "tests" / "lockstarter.py"),
                                       "/usr/lib/systemd/user/mfruitos-lock.service", "2"],
                      {"WAYLAND_DISPLAY": display, "QT_QPA_PLATFORM": "wayland", "QT_QUICK_BACKEND": "software",
                       "QT_LOGGING_RULES": "mfruit.lock.debug=true", **session_bus_environment(runtime)}, log)
    try:
        wait_in_log(path, 0, "ready", 15)
        yield path
    finally:
        # A test that failed may have left it locked: unlock, for the next.
        text = path.read_text(errors="replace")
        if text.count("lock: locked") > text.count("lock: unlocked"):
            press_after_pointer(session, "-k", "Escape")
            press(session, "-s", "300", LOCK_PASSWORD, "-k", "Return")
            wait_for(lambda: "lock: unlocked" in since(path, len(text)), 10)
        stop(process)
        run("pkill", "-u", PERSON, "-x", "mfruit-lock", check=False)
        log.close()
        run("usermod", "--password", "!", PERSON)


def changed(one, other):
    """How much of two pictures is not the same, from 0 to 1."""
    return sum(a != b for row, there in zip(one[2], other[2]) for a, b in zip(row, there)) / (one[0] * one[1])


def lock_button(picture):
    """How many pixels have the colour of the password field's button."""
    return sum(close_to(px, DARK_ACCENT, 12) for row in picture[2] for px in row)


def test_lock_screen(session, shell, app, lock_screen):
    """Super+L locks: nothing of the desktop shows, a wrong password does not
    unlock, nor does killing the lock screen, and the right one does."""
    entry, runtime, display = session
    log_path = lock_screen
    mark = len(shell[1].read_text(errors="replace"))
    before = grim(runtime, display, OUT / "lock-before.png")
    super_l = ("-M", "logo", "-k", "l", "-m", "logo")
    press_after_pointer(session, *super_l)
    wait_in_log(log_path, 0, "lock: locked", 15)
    wait_in_log(log_path, 0, "lock: covers HEADLESS-1")
    time.sleep(2)
    # First the time, on the wallpaper.
    resting = grim(runtime, display, OUT / "lock-time.png")
    assert changed(before, resting) > 0.9, changed(before, resting)
    # A key brings the password field, with its button in the dark accent.
    press(session, "-k", "Shift_L")
    time.sleep(1)
    locked = grim(runtime, display, OUT / "lock-screen.png")
    assert changed(before, locked) > 0.9, changed(before, locked)
    assert lock_button(locked) > lock_button(resting) + 300, (lock_button(resting), lock_button(locked))

    # The desktop's keys do nothing, and no second lock comes of them.
    press(session, *super_l)
    press(session, "-k", "Super_L")
    press(session, "-M", "logo", "-k", "s", "-m", "logo")
    time.sleep(1)
    assert "control centre: open" not in since(shell[1], mark) and "search: open" not in since(shell[1], mark)

    start = len(log_path.read_text(errors="replace"))
    press(session, "-k", "Escape", "-s", "200", "wrong", "-k", "Return")
    wait_in_log(log_path, start, "lock: the password is wrong", 10)
    time.sleep(1)
    wrong = grim(runtime, display, OUT / "lock-wrong.png")
    assert changed(before, wrong) > 0.9
    assert "unlocked" not in log_path.read_text(errors="replace")

    # Killed: black for the two seconds until it is started again, and not the
    # desktop. Then it has the lock again.
    start = len(log_path.read_text(errors="replace"))
    run("pkill", "-KILL", "-u", PERSON, "-x", "mfruit-lock")
    wait_in_log(log_path, start, "ended -9")
    time.sleep(0.5)
    killed = grim(runtime, display, OUT / "lock-killed.png")
    assert changed(before, killed) > 0.9, changed(before, killed)
    assert max(max(px) for row in killed[2] for px in row) < 8, "something shows while the lock screen is gone"
    wait_in_log(log_path, start, "lock: locked", 15)
    time.sleep(2)
    press(session, "-k", "Shift_L")
    time.sleep(1)
    again = grim(runtime, display, OUT / "lock-again.png")
    assert lock_button(again) > lock_button(resting) + 300, lock_button(again)

    press_after_pointer(session, "-k", "Escape", "-s", "200", LOCK_PASSWORD, "-k", "Return")
    wait_in_log(log_path, start, "lock: the password is right", 10)
    wait_in_log(log_path, start, "ended 0", 10)
    time.sleep(1.5)
    after = grim(runtime, display, OUT / "lock-after.png")
    assert changed(before, after) < 0.1, changed(before, after)
    text = log_path.read_text(errors="replace")
    assert LOCK_PASSWORD not in text and QML_ERROR.findall(text) == [], text[-4000:]
    assert shell[0].poll() is None and app[0].poll() is None
    # The keys are the desktop's again.
    start = len(shell[1].read_text(errors="replace"))
    press(session, "-M", "logo", "-k", "s", "-m", "logo")
    wait_in_log(shell[1], start, "control centre: open")
    time.sleep(1)
    grim(runtime, display, OUT / "control-centre-lock.png")
    press(session, "-k", "Escape")
    wait_in_log(shell[1], start, "control centre: closed")


def test_the_password_after_the_screen_turned_off(session, shell, lock_screen):
    """The desktop is locked once the screen has been off for the time that
    Settings' Lock Screen page says, and the monitor comes back to the lock
    screen. Somebody without a password is not locked out."""
    entry, runtime, display = session
    log_path = lock_screen
    schemas = (("org.gnome.desktop.session", "idle-delay"), ("org.gnome.desktop.screensaver", "lock-delay"))

    def choose(schema, key, value):
        done = as_person(entry, runtime, display, "gsettings", "set", schema, key, value)
        assert done.returncode == 0, done.stderr

    try:
        assert gsetting(session, "lock-delay", schemas[1][0]) == "uint32 300"
        before = grim(runtime, display, OUT / "lock-rest-before.png")
        start = len(shell[1].read_text(errors="replace"))
        choose(*schemas[1], "1")
        choose(*schemas[0], "2")
        wait_in_log(shell[1], start, "rest: HEADLESS-1 is off", 15)
        assert "lock: locked" not in log_path.read_text(errors="replace")
        wait_in_log(log_path, 0, "lock: locked", 15)
        choose(*schemas[0], "0")
        time.sleep(2)
        press_after_pointer(session, "-k", "Escape")
        wait_in_log(shell[1], start, "rest: HEADLESS-1 is on")
        time.sleep(1.5)
        assert changed(before, grim(runtime, display, OUT / "lock-rest.png")) > 0.9
        press(session, "-s", "300", LOCK_PASSWORD, "-k", "Return")
        wait_in_log(log_path, 0, "ended 0", 10)

        # No password: it says so, and the desktop stays open.
        run("passwd", "--delete", PERSON)
        mark = len(log_path.read_text(errors="replace"))
        press(session, "-M", "logo", "-k", "l", "-m", "logo")
        wait_in_log(log_path, mark, "ended 0", 15)
        said = since(log_path, mark)
        assert "there is no password to unlock with" in said and "lock: locked" not in said, said
        time.sleep(1)
        grim(runtime, display, OUT / "lock-no-password.png")
    finally:
        for schema, key in schemas:
            as_person(entry, runtime, display, "gsettings", "reset", schema, key)
        press_after_pointer(session, "-k", "Shift_L")


def test_the_hats_button(session, shell, app, lock_screen):
    """Held, it dims the screen and shows Log Out, Restart and Shut Down, and a
    press takes them away; pressed, it locks and turns the screen off; pressed
    again, it turns it on. Nobody gets the three while it is locked."""
    entry, runtime, display = session
    log_path = shell[1]
    mark = lambda: len(log_path.read_text(errors="replace"))  # noqa: E731
    shows, went = (f"mfruit-shell: log out, restart and shut down {word}" for word in ("show", "went"))

    def light(picture):
        return sum(sum(px) for row in picture[2] for px in row) / (picture[0] * picture[1] * 3)

    press_after_pointer(session, "-k", "Shift_L")
    before = grim(runtime, display, OUT / "button-before.png")
    start = mark()
    hat_button(log_path, True)
    time.sleep(1)
    assert "button: held" not in since(log_path, start)
    wait_in_log(log_path, start, shows, 6)
    hat_button(log_path, False)
    time.sleep(1.5)
    held = grim(runtime, display, OUT / "button-held.png")
    assert light(held) < 0.5 * light(before), (light(held), light(before))
    start = mark()
    hat_button(log_path, True)
    wait_in_log(log_path, start, went)
    hat_button(log_path, False)
    time.sleep(1.5)
    assert changed(before, grim(runtime, display, OUT / "button-after.png")) < 0.1
    # Escape too.
    start = mark()
    hat_button(log_path, True)
    wait_in_log(log_path, start, shows, 6)
    hat_button(log_path, False)
    time.sleep(1)
    press(session, "-k", "Escape")
    wait_in_log(log_path, start, went)
    found = since(log_path, start)
    assert "button: clicked" not in found and "lock: asked for" not in found, found[-3000:]

    # A press.
    time.sleep(1)
    start = mark()
    hat_button(log_path, True)
    hat_button(log_path, False)
    wait_in_log(log_path, start, "lock: asked for")
    wait_in_log(log_path, start, "rest: HEADLESS-1 is off", 10)
    wait_in_log(lock_screen, 0, "lock: locked", 15)
    time.sleep(2)
    start = mark()
    hat_button(log_path, True)
    wait_in_log(log_path, start, "rest: over, the computer's button")
    wait_in_log(log_path, start, "rest: HEADLESS-1 is on")
    # Held on, it does nothing more.
    time.sleep(3.5)
    hat_button(log_path, False)
    assert changed(before, grim(runtime, display, OUT / "button-locked.png")) > 0.9
    hat_button(log_path, True)
    wait_in_log(log_path, start, "lock: it is locked", 6)
    hat_button(log_path, False)
    time.sleep(0.5)
    assert shows not in since(log_path, start)
    press_after_pointer(session, "-k", "Escape", "-s", "300", LOCK_PASSWORD, "-k", "Return")
    wait_in_log(lock_screen, 0, "ended 0", 10)
    time.sleep(1.5)
    assert changed(before, grim(runtime, display, OUT / "button-unlocked.png")) < 0.1
    assert QML_ERROR.findall(since(log_path, 0)) == []
    assert shell[0].poll() is None and app[0].poll() is None


def test_settings_raspberry_pi_page(session, status, system_service):
    """The Raspberry Pi page with the keyboard, against the real
    mfruitos-system: I2C, which the image's raspi-config writes to
    config.txt; automatic login, which it writes for the text login and the
    login screen reads; the console, as far as systemd, a stand-in; and
    Restart Now, as far as systemd-logind, another."""
    entry, runtime, display = session
    log_path = OUT / "settings-raspberry-pi.log"
    log = open(log_path, "w")
    config = Path("/boot/firmware/config.txt")
    was_config = config.read_text()
    dropin = Path("/etc/systemd/system/getty@tty1.service.d/autologin.conf")

    def text():
        return log_path.read_text(errors="replace")

    def wait_for_line(line, seconds=15):
        assert wait_for(lambda: line in text(), seconds), (line, text()[-4000:])

    process = as_user(entry, runtime, ["mfruit-settings", "raspberry-pi"],
                      {"WAYLAND_DISPLAY": display, "QT_QPA_PLATFORM": "wayland", "QT_QUICK_BACKEND": "software",
                       "QT_LOGGING_RULES": "mfruit.settings.debug=true", **session_bus_environment(runtime),
                       **status.environment()}, log)
    try:
        wait_for_line("mfruit.settings: showing raspberry-pi")
        wait_for_line("mfruit.settings: system: bootTo desktop", 30)
        time.sleep(1.5)
        grim(runtime, display, OUT / "settings-raspberry-pi.png")
        # The rows that the keyboard stops at: what can be read here, without
        # systemd or the firmware.
        rows = [name for name in ("i2c", "spi", "serial", "camera", "ssh", "vnc", "bootTo", "autologin")
                if f"mfruit.settings: system: {name} " in text()]
        print(f"readable here: {rows}")
        assert rows[0] == "i2c" and rows[-2:] == ["bootTo", "autologin"]

        # The keyboard starts on I2C.
        press(session, "-k", "space")
        wait_for_line("mfruit.settings: system: set i2c to true (restart needed)", 60)
        wait_for_line("mfruit.settings: system: waiting for a restart: i2c")
        assert "\ndtparam=i2c_arm=on" in config.read_text(), config.read_text()

        for _ in rows[2:]:
            press(session, "-k", "Tab")
        press(session, "-k", "Return")
        time.sleep(1)
        press(session, "-k", "Down")
        time.sleep(0.3)
        grim(runtime, display, OUT / "settings-raspberry-pi-start.png")
        press(session, "-k", "Return")
        wait_for_line("mfruit.settings: system: set bootTo to console", 60)
        assert (system_service / "default-target").read_text().strip() == "multi-user.target"

        time.sleep(0.5)
        press(session, "-k", "Tab")
        press(session, "-k", "space")
        wait_for_line(f"mfruit.settings: system: set autologin to {entry.pw_name}", 60)
        assert f"--autologin {entry.pw_name} " in dropin.read_text()
        time.sleep(0.7)
        grim(runtime, display, OUT / "settings-raspberry-pi-restart.png")

        # Restart Now is next, and asks first.
        press(session, "-k", "Tab")
        press(session, "-k", "Return")
        time.sleep(1)
        grim(runtime, display, OUT / "settings-raspberry-pi-alert.png")
        asked = system_service / "logind.jsonl"
        assert not asked.exists()
        press(session, "-k", "Return")
        assert wait_for(lambda: said_by(asked)), text()[-4000:]
        assert said_by(asked)[-1]["method"] == "Reboot"

        assert process.poll() is None, text()[-4000:]
        assert not re.search(r"qml: |\.qml:\d+", text()), text()[-4000:]
    finally:
        stop(process)
        log.close()
        config.write_text(was_config)
        dropin.unlink(missing_ok=True)


def test_settings_about_page(session, status, system_service):
    """The About page with the keyboard, against the real mfruitos-system:
    what the kernel says of this computer, what the firmware's stand-in says
    of its power supply, and a new name, which the image's raspi-config
    writes to /etc/hostname and which waits for a restart."""
    entry, runtime, display = session
    log_path = OUT / "settings-about.log"
    log = open(log_path, "w")
    was_name = Path("/etc/hostname").read_text().strip()

    def text():
        return log_path.read_text(errors="replace")

    def wait_for_line(line, seconds=15):
        assert wait_for(lambda: line in text(), seconds), (line, text()[-4000:])

    process = as_user(entry, runtime, ["mfruit-settings", "about"],
                      {"WAYLAND_DISPLAY": display, "QT_QPA_PLATFORM": "wayland", "QT_QUICK_BACKEND": "software",
                       "QT_LOGGING_RULES": "mfruit.settings.debug=true", **session_bus_environment(runtime),
                       **status.environment()}, log)
    try:
        wait_for_line("mfruit.settings: showing about")
        wait_for_line(f"mfruit.settings: system: hostname {was_name}", 30)
        wait_for_line("mfruit.settings: system: the firmware's flags: 0x0")
        computer = re.search(r"mfruit\.settings: computer: .*", text()).group()
        print(computer)
        assert re.search(r" \d+ [GM]B ", computer), computer
        time.sleep(1.5)
        grim(runtime, display, OUT / "settings-about.png")

        # A weak power supply, while the page is open.
        (system_service / "throttled").write_text("throttled=0x50005\n")
        wait_for_line("mfruit.settings: system: the firmware's flags: 0x50005")

        # The keyboard starts on Name; what is typed takes the old one's place.
        press(session, "-k", "Return")
        time.sleep(1)
        press(session, "kitchen")
        time.sleep(0.5)
        grim(runtime, display, OUT / "settings-about-name.png")
        press(session, "-k", "Return")
        wait_for_line("mfruit.settings: system: set hostname to kitchen (restart needed)", 60)
        wait_for_line("mfruit.settings: system: waiting for a restart: hostname")
        assert Path("/etc/hostname").read_text().strip() == "kitchen"
        time.sleep(1)
        grim(runtime, display, OUT / "settings-about-restart.png")

        assert process.poll() is None, text()[-4000:]
        assert not re.search(r"qml: |\.qml:\d+", text()), text()[-4000:]
    finally:
        stop(process)
        log.close()


def test_settings_users_page(session, status, system_service):
    """The Users page, which the list has no row for, with the keyboard: who
    the real mfruitos-system says there is, and the person's own password,
    which the real passwd changes after the old one, and not after another.
    Neither password is in the log."""
    entry, runtime, display = session
    log_path = OUT / "settings-users.log"
    log = open(log_path, "w")
    old, fresh = "first of all 7", "second to none 8"

    def text():
        return log_path.read_text(errors="replace")

    def wait_for_line(line, seconds=20):
        assert wait_for(lambda: line in text(), seconds), (line, text()[-4000:])

    def password_is(password):
        """What PAM says, asked by somebody else."""
        return subprocess.run(["runuser", "-u", "nobody", "--", "su", "-s", "/bin/sh", "-c", "true", PERSON],
                              input=password + "\n", capture_output=True, text=True, timeout=30).returncode == 0

    def change(first):
        """Return on Change Password…, three fields, and Save."""
        for keys in (["-k", "Return"], [first, "-k", "Return"], [fresh, "-k", "Return"], [fresh]):
            press(session, *keys)
            time.sleep(0.8)

    subprocess.run(["chpasswd"], input=f"{PERSON}:{old}\n", text=True, check=True)
    assert password_is(old)
    process = as_user(entry, runtime, ["mfruit-settings", "users"],
                      {"WAYLAND_DISPLAY": display, "QT_QPA_PLATFORM": "wayland", "QT_QUICK_BACKEND": "software",
                       "QT_LOGGING_RULES": "mfruit.settings.debug=true", **session_bus_environment(runtime),
                       **status.environment()}, log)
    try:
        wait_for_line("mfruit.settings: showing users")
        time.sleep(2)
        grim(runtime, display, OUT / "settings-users.png")

        # From Choose a Picture… past Name to Change Password….
        press(session, "-k", "Tab", "-k", "Tab")
        time.sleep(0.5)
        change("not that one")
        grim(runtime, display, OUT / "settings-users-password.png")
        press(session, "-k", "Return")
        wait_for_line("password: not changed after 1 answers - That was not your password.")
        assert password_is(old)
        time.sleep(1)
        press(session, "-k", "Return")  # OK
        time.sleep(1)

        change(old)
        press(session, "-k", "Return")
        wait_for_line("password: changed")
        assert password_is(fresh) and not password_is(old)
        time.sleep(1)
        grim(runtime, display, OUT / "settings-users-changed.png")

        assert process.poll() is None, text()[-4000:]
        assert not re.search(r"qml: |\.qml:\d+", text()), text()[-4000:]
        assert old not in text() and fresh not in text()
    finally:
        stop(process)
        log.close()
        run("usermod", "--password", "!", PERSON)


def test_settings_storage_page(session, status, system_service):
    """The Storage page with the keyboard: what uses the space in the image,
    counted by the person; the packages apt has downloaded, which the real
    mfruitos-system clears with the real apt-get; and the person's Bin, which
    asks first. Nothing else goes."""
    entry, runtime, display = session
    log_path = OUT / "settings-storage.log"
    log = open(log_path, "w")
    archives = Path("/var/cache/apt/archives")
    archives.mkdir(parents=True, exist_ok=True)
    package = archives / "mfruit-session-test_1.0_all.deb"
    package.write_bytes(b"x" * 3_000_000)
    bin_folder, letter = Path(entry.pw_dir) / ".local/share/Trash", Path(entry.pw_dir) / "letter"
    was_there = bin_folder.exists()

    def as_theirs(path, data=None):
        """A folder of the person's, or a file with the data."""
        for folder in reversed([path, *path.parents] if data is None else [*path.parents]):
            if not folder.exists():
                folder.mkdir()
                os.chown(folder, entry.pw_uid, entry.pw_gid)
        if data is not None:
            path.write_bytes(data)
            os.chown(path, entry.pw_uid, entry.pw_gid)

    as_theirs(bin_folder / "files" / "film", b"x" * 5_000_000)
    as_theirs(bin_folder / "info" / "film.trashinfo", b"[Trash Info]\nPath=film\nDeletionDate=2026-12-30T10:00:00\n")
    as_theirs(letter, b"keep")

    def text():
        return log_path.read_text(errors="replace")

    def counted(part, times=1):
        """The size of a part, once it was counted so often."""
        pattern = rf"mfruit\.settings: storage: {part} (.*?) after \d+ ms"
        assert wait_for(lambda: len(re.findall(pattern, text())) >= times, 60), (part, text()[-4000:])
        return re.findall(pattern, text())[times - 1]

    process = as_user(entry, runtime, ["mfruit-settings", "storage"],
                      {"WAYLAND_DISPLAY": display, "QT_QPA_PLATFORM": "wayland", "QT_QUICK_BACKEND": "software",
                       "QT_LOGGING_RULES": "mfruit.settings.debug=true", **session_bus_environment(runtime),
                       **status.environment()}, log)
    try:
        assert wait_for(lambda: "mfruit.settings: showing storage" in text(), 15), text()[-4000:]
        assert re.fullmatch(r"\d+ MB", counted("packages")) and counted("bin") == "5 MB"
        # The apps of the desktop are here: hundreds of MB at the least.
        apps = counted("apps")
        assert re.fullmatch(r"\d{3} MB|\d+\.\d GB", apps), apps
        print("; ".join(re.findall(r"storage: (\w+ .* after \d+ ms)", text())))
        counted("files")
        time.sleep(1.5)
        grim(runtime, display, OUT / "settings-storage.png")

        # The keyboard starts on Apps; two rows on are the packages, and
        # their button.
        for _ in range(3):
            press(session, "-k", "Tab")
        press(session, "-k", "Return")
        assert wait_for(lambda: "mfruit.settings: system: cleared the downloaded packages" in text(), 30), \
            text()[-4000:]
        assert not package.exists() and archives.is_dir()
        assert counted("packages", 2) == "0 KB"

        # The Bin, and its button: it asks. Its buttons are Cancel and Empty.
        counted("files", 2)
        time.sleep(1)
        press(session, "-k", "Tab")
        press(session, "-k", "Tab")
        time.sleep(0.5)
        press(session, "-k", "Return")
        time.sleep(1)
        press(session, "-k", "Tab")
        press(session, "-k", "Tab")
        time.sleep(0.5)
        grim(runtime, display, OUT / "settings-storage-bin.png")
        assert (bin_folder / "files" / "film").exists()
        press(session, "-k", "Return")
        assert wait_for(lambda: "mfruit.settings: storage: emptied the Bin" in text(), 15), text()[-4000:]
        assert not list((bin_folder / "files").iterdir()) and not list((bin_folder / "info").iterdir())
        assert letter.read_bytes() == b"keep"
        assert counted("bin", 3) == "0 KB"
        time.sleep(1)
        grim(runtime, display, OUT / "settings-storage-emptied.png")

        assert process.poll() is None, text()[-4000:]
        assert not re.search(r"qml: |\.qml:\d+", text()), text()[-4000:]
    finally:
        stop(process)
        log.close()
        package.unlink(missing_ok=True)
        letter.unlink(missing_ok=True)
        if not was_there:
            shutil.rmtree(bin_folder, ignore_errors=True)


def test_settings_datetime_page(session, shell, status, system_service):
    """The Date & Time page with the keyboard, against the real
    mfruitos-system: another time zone, which the image's raspi-config sets
    and the status bar shows at once; 12 or 24 hours; and the clock by hand,
    as far as systemd-timedated, whose stand-in sets no clock."""
    from zoneinfo import ZoneInfo

    entry, runtime, display = session
    _, shell_log = shell
    log_path = OUT / "settings-datetime.log"
    log = open(log_path, "w")
    mark = len(shell_log.read_text(errors="replace"))
    calls = system_service / "timedate.jsonl"

    def text():
        return log_path.read_text(errors="replace")

    def wait_for_line(line, seconds=15):
        assert wait_for(lambda: line in text(), seconds), (line, text()[-4000:])

    def bar_clock():
        """The status bar's clock, as it was last logged."""
        return re.findall(r"status bar: clock (.*)", shell_log.read_text(errors="replace"))[-1].strip()

    def shows(zone, twelve):
        """Whether it is the time in zone, now or a minute ago."""
        now = datetime.now(ZoneInfo(zone))
        times = [now, now - timedelta(minutes=1)]
        form = "%I:%M" if twelve else "%H:%M"
        wanted = [time.strftime(form).lstrip("0" if twelve else "") for time in times]
        found = re.search(r"  (\d+:\d+)(.?[AP]M)?$", bar_clock(), re.I)
        return bool(found) and found.group(1) in wanted and bool(found.group(2)) == twelve

    def timedated():
        return [json.loads(line) for line in calls.read_text().splitlines()] if calls.exists() else []

    was_format = gsetting(session, "clock-format")
    was_twelve = bool(re.search(r"[AP]M$", bar_clock(), re.I))
    process = as_user(entry, runtime, ["mfruit-settings", "datetime"],
                      {"WAYLAND_DISPLAY": display, "QT_QPA_PLATFORM": "wayland", "QT_QUICK_BACKEND": "software",
                       "QT_LOGGING_RULES": "mfruit.settings.debug=true", **session_bus_environment(runtime),
                       **status.environment()}, log)
    try:
        wait_for_line("mfruit.settings: showing datetime")
        wait_for_line("mfruit.settings: system: networkTime true")
        time.sleep(1.5)
        grim(runtime, display, OUT / "settings-datetime.png")

        # The keyboard starts on the time zone.
        press(session, "-k", "Return")
        time.sleep(1)
        press(session, "india")
        time.sleep(0.7)
        grim(runtime, display, OUT / "settings-datetime-zones.png")
        press(session, "-k", "Return")
        wait_for_line("mfruit.settings: system: set timezone to Asia/Kolkata", 60)
        assert os.readlink("/etc/localtime").endswith("/zoneinfo/Asia/Kolkata"), os.readlink("/etc/localtime")
        # The status bar: at once, not at the next minute.
        assert wait_for(lambda: shows("Asia/Kolkata", was_twelve), 5), bar_clock()

        # The other of 12 and 24 hours.
        press(session, "-k", "Tab")
        press(session, "-k", "space")
        assert wait_for(lambda: shows("Asia/Kolkata", not was_twelve), 5), bar_clock()
        assert gsetting(session, "clock-format") == ("'24h'" if was_twelve else "'12h'")

        # By hand: the time an hour on.
        press(session, "-k", "Tab")
        press(session, "-k", "space")
        wait_for_line("mfruit.settings: system: set networkTime to false")
        assert timedated()[-1]["method"] == "SetNTP" and timedated()[-1]["arguments"] == [False, False]
        time.sleep(0.7)
        press(session, "-k", "Tab")
        press(session, "-k", "Tab")
        # The time it is when the picker opens, which is between these two:
        # the hour may turn meanwhile.
        asked = [datetime.now(ZoneInfo("Asia/Kolkata"))]
        press(session, "-k", "Return")
        time.sleep(1)
        asked.append(datetime.now(ZoneInfo("Asia/Kolkata")))
        press(session, "-k", "Up")
        time.sleep(0.5)
        grim(runtime, display, OUT / "settings-datetime-time.png")
        press(session, "-k", "Return")
        wait_for_line("mfruit.settings: system: set the clock")
        assert timedated()[-1]["method"] == "SetTime", timedated()
        by_hand = datetime.fromtimestamp(timedated()[-1]["arguments"][0] / 1e6, ZoneInfo("Asia/Kolkata"))
        assert any(by_hand.hour == (now.hour + 1) % 24 and by_hand.date() == now.date() for now in asked), (asked, by_hand)
        time.sleep(0.5)
        grim(runtime, display, OUT / "settings-datetime-by-hand.png")

        assert process.poll() is None, text()[-4000:]
        # Nothing went wrong in QML on the way, here or in the shell.
        assert not re.search(r"qml: |\.qml:\d+", text()), text()[-4000:]
        assert not re.search(r"\.qml:\d+", since(shell_log, mark)), since(shell_log, mark)[-4000:]
    finally:
        stop(process)
        log.close()
        as_person(entry, runtime, display, "gsettings", "reset", "org.gnome.desktop.interface", "clock-format")
    assert gsetting(session, "clock-format") == was_format
    assert wait_for(lambda: bool(re.search(r"[AP]M$", bar_clock(), re.I)) == was_twelve, 5), bar_clock()


# The password prompt ------------------------------------------------------------

KEEPER, KEEPER_PASSWORD = "mfruit-keeper", "keeper of the keys 7"


@pytest.fixture
def administrator(status, system_service):
    """An administrator with a password, whom polkit's stand-in wants for the
    time zone, asking through the shell. polkit's own helper checks the
    password with PAM, as root, and tells polkit on the system bus at its
    usual place, whatever the environment says: so that is the stand-ins' bus."""
    run("useradd", "--create-home", "--shell", "/bin/bash", "--comment", "Alex Keeper", KEEPER)
    subprocess.run(["chpasswd"], input=f"{KEEPER}:{KEEPER_PASSWORD}\n", text=True, check=True)
    entry = pwd.getpwnam(KEEPER)
    bus = Path("/run/dbus/system_bus_socket")
    bus.parent.mkdir(parents=True, exist_ok=True)
    assert not bus.exists()
    bus.symlink_to(status.socket)
    rules = system_service / "polkit.json"
    rules.write_text(json.dumps({**json.loads(rules.read_text()), "org.mfruitos.system1.set-timezone": "password"}))
    (system_service / "administrators.json").write_text(json.dumps([entry.pw_uid]))
    try:
        yield entry
    finally:
        bus.unlink()
        run("userdel", "--remove", KEEPER, check=False)


def prompt_box(log_path, start):
    """Where the password prompt's box is on its surface, and the surface's
    size, as last logged: x, y, width, height, surface width and height."""
    found = re.findall(r"password: box at (-?\d+),(-?\d+) (\d+)x(\d+) in (\d+)x(\d+)", since(log_path, start))
    assert found, since(log_path, start)[-4000:]
    return tuple(map(int, found[-1]))


# WAYLAND_DEBUG's lines about the text in a field: from the shell, and to squeekboard.
FIELD_TEXT = re.compile(r"zwp_text_input_v3#\d+\.set_surrounding_text\(|zwp_input_method_v2#\d+\.surrounding_text\(")


def test_settings_asks_for_an_administrators_password(session, shell, status, system_service, administrator):
    """Someone who is not an administrator changes the time zone in Settings,
    with the keyboard alone: the shell asks for an administrator's password.
    Escape puts the prompt away, and Settings says nothing; a wrong password
    can be typed again; the right one, which polkit's helper checks with PAM,
    changes the time zone. The passwords are in no log, but for one Wayland
    message, which only a log with WAYLAND_DEBUG has, as here: the shell tells
    the input method what is in the field, and squeekboard hears it."""
    entry, runtime, display = session
    _, shell_log = shell
    log_path = OUT / "settings-password.log"
    log = open(log_path, "w")
    mark = len(shell_log.read_text(errors="replace"))
    zone = os.readlink("/etc/localtime")
    size = lambda: len(shell_log.read_text(errors="replace"))  # noqa: E731

    def text():
        return log_path.read_text(errors="replace")

    def wait_for_line(line, seconds=15):
        assert wait_for(lambda: line in text(), seconds), (line, text()[-4000:])

    def choose_india():
        """Asks for India's time zone, and waits for the prompt."""
        start = size()
        press(session, "-k", "Return")
        time.sleep(1)
        press(session, "india")
        time.sleep(0.7)
        press(session, "-k", "Return")
        wait_in_log(shell_log, start, "password: prompt open", 15)
        time.sleep(1)
        return start

    assert "password: polkit asks here for session c1" in shell_log.read_text(errors="replace")
    process = as_user(entry, runtime, ["mfruit-settings", "datetime"],
                      {"WAYLAND_DISPLAY": display, "QT_QPA_PLATFORM": "wayland", "QT_QUICK_BACKEND": "software",
                       "QT_LOGGING_RULES": "mfruit.settings.debug=true", **session_bus_environment(runtime),
                       **status.environment()}, log)
    try:
        wait_for_line("mfruit.settings: showing datetime")
        wait_for_line("mfruit.settings: system: timezone ")
        time.sleep(1.5)

        start = choose_india()
        grim(runtime, display, OUT / "password-prompt.png")
        # In the middle of the screen under the status bar.
        x, y, width, height, across, down = prompt_box(shell_log, start)
        assert abs(2 * x + width - across) <= 1 and abs(2 * y + height - down) <= 1
        press(session, "-k", "Escape")
        wait_in_log(shell_log, start, "password: prompt closed")
        wait_for_line("mfruit.settings: system: cancelled: timezone")
        time.sleep(1)
        # No word about it, and the keyboard is back where it was.
        grim(runtime, display, OUT / "password-cancelled.png")
        assert "refused" not in text(), text()[-4000:]
        assert os.readlink("/etc/localtime") == zone

        start = choose_india()
        press(session, "not the password")
        press(session, "-k", "Return")
        wait_in_log(shell_log, start, "password: wrong, asking again", 20)
        time.sleep(1)
        grim(runtime, display, OUT / "password-wrong.png")
        assert os.readlink("/etc/localtime") == zone
        press(session, KEEPER_PASSWORD)
        time.sleep(0.5)
        grim(runtime, display, OUT / "password-typed.png")
        press(session, "-k", "Return")
        wait_in_log(shell_log, start, "password: given for org.mfruitos.system1.set-timezone", 20)
        wait_in_log(shell_log, start, "password: prompt closed")
        wait_for_line("mfruit.settings: system: set timezone to Asia/Kolkata", 60)
        assert os.readlink("/etc/localtime").endswith("/zoneinfo/Asia/Kolkata"), os.readlink("/etc/localtime")
        time.sleep(1)
        grim(runtime, display, OUT / "password-given.png")

        assert process.poll() is None, text()[-4000:]
        # Nothing went wrong in QML on the way, here or in the shell.
        assert not re.search(r"qml: |\.qml:\d+", text()), text()[-4000:]
        assert not re.search(r"\.qml:\d+", since(shell_log, mark)), since(shell_log, mark)[-4000:]
    finally:
        stop(process)
        log.close()
    for path in OUT.glob("*.log"):
        written = "\n".join(line for line in path.read_text(errors="replace").splitlines()
                            if not FIELD_TEXT.search(line))
        assert KEEPER_PASSWORD not in written and "not the password" not in written, path


def test_saved_passwords_are_opened_by_the_shell(session, shell):
    """gnome-keyring's login keyring is locked, as after a login with the
    passcode, and an app wants it: the shell asks, not GNOME's own window.
    Escape leaves it locked; a wrong password can be typed again; the right
    one opens it, and the screen fades. The password is in no log of the
    shell, but for Wayland's own messages to the input method (see above)."""
    entry, runtime, display = session
    _, shell_log = shell
    log_path = OUT / "keyring.log"
    log = open(log_path, "w")
    mark = len(shell_log.read_text(errors="replace"))
    size = lambda: len(shell_log.read_text(errors="replace"))  # noqa: E731

    def wait_for_lines(lines, seconds=20):
        assert wait_for(lambda: log_path.read_text().splitlines() == lines, seconds), (
            log_path.read_text(), since(shell_log, mark)[-4000:])

    assert wait_for(lambda: "keyring: programs ask here" in shell_log.read_text(errors="replace"), 10)
    start = size()
    process = as_user(entry, runtime, ["python3", "-u", str(REPO / "tests" / "askkeyring.py"), "2"],
                      {"KEYRING_PASSWORD": "open sesame 5", **session_bus_environment(runtime)}, log)
    try:
        wait_in_log(shell_log, start, "keyring: screen open", 20)
        time.sleep(1)
        grim(runtime, display, OUT / "keyring-asked.png")
        press(session, "-k", "Escape")
        wait_in_log(shell_log, start, "keyring: screen closed")

        # The second time.
        assert wait_for(lambda: since(shell_log, start).count("keyring: screen open") == 2, 20), log_path.read_text()
        wait_for_lines(["asking", "dismissed locked", "asking"])
        time.sleep(1)
        press(session, "not that one")
        press(session, "-k", "Return")
        wait_in_log(shell_log, start, "keyring: wrong, asking again", 10)
        time.sleep(1)
        grim(runtime, display, OUT / "keyring-wrong.png")
        press(session, "open sesame 5")
        press(session, "-k", "Return")
        wait_for_lines(["asking", "dismissed locked", "asking", "unlocked open"])
        assert wait_for(lambda: since(shell_log, start).count("keyring: screen closed") == 2, 5)
        time.sleep(1)
        grim(runtime, display, OUT / "keyring-open.png")
        assert process.wait(15) == 0, log_path.read_text()
        said = [line for line in since(shell_log, mark).splitlines() if not FIELD_TEXT.search(line)]
        assert not any("sesame" in line or "not that one" in line for line in said)
        assert not re.search(r"\.qml:\d+", since(shell_log, mark)), since(shell_log, mark)[-4000:]
    finally:
        stop(process)
        log.close()


PI_APPS_PASSWORD = "/opt/store-pi-apps/usr/libexec/mfruitos-store-pi-apps/mfruit-store-password"


@pytest.mark.parametrize("again", [False, True], ids=["first", "again"])
def test_pi_apps_password_window_is_over_the_desktop(session, shell, again):
    """What sudo runs for a script of Pi-Apps' asks as the desktop itself does:
    all of its box is in the middle of the dimmed screen, over every window. It
    gives sudo what was typed, and nothing after Escape. (It once was a window
    40 pixels high.)"""
    entry, runtime, display = session
    name = "again" if again else "first"
    log_path = OUT / f"pi-apps-password-{name}.log"
    answer = runtime / f"pi-apps-password-{name}"
    env = {"WAYLAND_DISPLAY": display, "QT_QPA_PLATFORM": "wayland", "QT_QUICK_BACKEND": "software",
           "QT_LOGGING_RULES": "mfruit.store.password.debug=true", "MFRUIT_PI_APPS_APP": "Obsidian",
           "MFRUIT_PI_APPS_ACTION": "install", **session_bus_environment(runtime)}
    if again:
        env["MFRUIT_PI_APPS_AGAIN"] = "1"
    for keys, code, given in ((["-k", "Escape"], 3, ""), (["pa s"], 0, "pa s\n")):
        with open(log_path, "w") as log:
            process = as_user(entry, runtime, ["sh", "-c", 'exec "$0" >"$1"', PI_APPS_PASSWORD, str(answer)], env, log)
            try:
                assert wait_for(lambda: "password: box at" in log_path.read_text(errors="replace"), 15), \
                    log_path.read_text(errors="replace")[-4000:]
                time.sleep(1.5)
                wide, tall, _ = grim(runtime, display, OUT / f"pi-apps-password-{name}.png")
                x, y, width, height, across, down = prompt_box(log_path, 0)
                assert "failed to load" not in log_path.read_text(errors="replace"), log_path.read_text()[-4000:]
                # As wide as the screen, and as high but for the status bar.
                assert across == wide and tall - 100 < down <= tall, (across, down, wide, tall)
                assert width >= 300 and height >= 200, (width, height)
                assert abs(2 * x + width - across) <= 1 and abs(2 * y + height - down) <= 1
                press(session, *keys)
                if code == 0:
                    press(session, "-k", "Return")
                assert process.wait(10) == code
            finally:
                stop(process)
        assert answer.read_text() == given
        written = log_path.read_text(errors="replace")
        assert not re.search(r"\.qml:\d+", written) and "pa s" not in written, written[-4000:]


def test_password_prompt_makes_room_for_the_on_screen_keyboard(session, shell, status, system_service, administrator):
    """With no keyboard connected, the prompt's field brings up squeekboard,
    or the status bar's button, which the prompt leaves in reach, does. The
    prompt is then above it, in the middle of what is left. Its Cancel, with
    the pointer. Any app that asks gets the prompt: here busctl."""
    entry, runtime, display = session
    _, log_path = shell
    size = lambda: len(log_path.read_text(errors="replace"))  # noqa: E731
    zone = os.readlink("/etc/localtime")
    items, bar = bar_items(log_path)
    start = size()
    status.unplug_keyboard()
    wait_in_log(log_path, start, "keyboard: opens by itself")
    asking = as_user(entry, runtime,
                     ["busctl", "--system", "--timeout=120", "--allow-interactive-authorization=yes", "call",
                      "org.mfruitos.System1", "/org/mfruitos/System1", "org.mfruitos.System1.Settings", "Set", "sv",
                      "timezone", "s", "Asia/Kolkata"], status.environment(), subprocess.PIPE)
    try:
        wait_in_log(log_path, start, "password: prompt open", 15)
        if not wait_for(lambda: "keyboard: shown" in since(log_path, start), 5):
            print("squeekboard did not come up by itself: with the status bar's button")
            click_at(session, middle(items, "keyboardButton"), bar // 2)
        if not wait_for(lambda: "keyboard: shown" in since(log_path, start), 10):
            pytest.skip("squeekboard did not show on the headless screen")
        time.sleep(1.5)
        _, tall, _ = grim(runtime, display, OUT / "password-keyboard.png")
        x, y, width, height, across, down = prompt_box(log_path, start)
        print(f"the box: {width}x{height} at {x},{y} of {across}x{down}; the screen is {tall} high")
        # Squeekboard has taken its part of the screen from the prompt's.
        assert down < tall - bar - 100, (down, tall, bar)
        assert y >= 0 and y + height <= down and abs(2 * y + height - down) <= 1
        # Cancel, on the left at the box's foot.
        click_at(session, x + width // 4, bar + y + height - 20)
        wait_in_log(log_path, start, "password: not given for org.mfruitos.system1.set-timezone")
        said = asking.communicate(timeout=10)[0].decode(errors="replace")
        assert asking.returncode != 0 and "was put away" in said, said
        assert os.readlink("/etc/localtime") == zone
        assert not re.search(r"\.qml:\d+", since(log_path, start)), since(log_path, start)[-4000:]
    finally:
        status.plug_in_keyboard()
        if asking.poll() is None:
            press(session, "-k", "Escape")
        stop(asking)
        if keyboard_visible(session) == "b true":
            wait_for(lambda: keyboard_visible(session) == "b false", 5)


def small_package(folder, name, version):
    """A package with nothing in it but a version."""
    tree = folder / f"{name}-{version}"
    (tree / "DEBIAN").mkdir(parents=True)
    (tree / "DEBIAN" / "control").write_text(
        f"Package: {name}\nVersion: {version}\nArchitecture: all\nMaintainer: Test <test@example.invalid>\n"
        "Description: a package of the session test\n It has no files.\n")
    tree.chmod(0o755)
    deb = folder / f"{name}_{version}_all.deb"
    run("dpkg-deb", "--root-owner-group", "--build", str(tree), str(deb), check=True)
    return deb


@contextlib.contextmanager
def packagekitd(status, system_service, actions, **extra):
    """The real PackageKit, as root on the bus that plays the system bus;
    polkit's stand-in lets the person do these of its actions."""
    rules = system_service / "polkit.json"
    allowed = json.loads(rules.read_text())
    allowed.update({f"org.freedesktop.packagekit.{action}": "yes" for action in actions})
    rules.write_text(json.dumps(allowed))
    # Its network monitor asks the kernel, not the stand-in NetworkManager.
    env = dict(os.environ, DBUS_SYSTEM_BUS_ADDRESS=status.address, GIO_USE_NETWORK_MONITOR="netlink", **extra)
    with open(OUT / "packagekit.log", "a") as log:
        process = subprocess.Popen(["/usr/libexec/packagekitd", "--verbose", "--keep-environment"], env=env,
                                   stdout=log, stderr=log)
        try:
            assert wait_for(lambda: status.bus.name_has_owner("org.freedesktop.PackageKit")), \
                (OUT / "packagekit.log").read_text()[-4000:]
            yield
        finally:
            process.terminate()
            process.wait(10)


@pytest.fixture
def package_kit(status, system_service):
    """The real PackageKit, as root on the bus that plays the system bus, with
    apt looking only at an archive of the test's own: it has version 2.0 of a
    package of which 1.0 is installed. The computer's own sources and lists
    are left alone."""
    name = "firmware-mfruit-session-test"
    folder = STATUS_DIR / "apt"
    shutil.rmtree(folder, ignore_errors=True)
    archive, lists, parts = folder / "archive", folder / "lists", folder / "sources.list.d"
    for path in (archive, lists / "partial", parts):
        path.mkdir(parents=True)
    run("dpkg", "--install", str(small_package(folder, name, "1.0")), check=True)
    deb = small_package(archive, name, "2.0")
    control = run("dpkg-deb", "--field", str(deb), check=True).stdout.rstrip()
    data = deb.read_bytes()
    packages = (f"{control}\nFilename: ./{deb.name}\nSize: {len(data)}\n"
                f"SHA256: {hashlib.sha256(data).hexdigest()}\n\n").encode()
    (archive / "Packages").write_bytes(packages)
    # Without one, apt looks for files that are not there, and PackageKit
    # calls the whole refresh a failure.
    date = time.strftime("%a, %d %b %Y %H:%M:%S UTC", time.gmtime())
    (archive / "Release").write_text(f"Origin: the session test\nDate: {date}\nSHA256:\n"
                                     f" {hashlib.sha256(packages).hexdigest()} {len(packages)} Packages\n")
    (folder / "sources.list").write_text(f"deb [trusted=yes] file:{archive} ./\n")
    config = folder / "apt.conf"
    config.write_text(f'Dir::Etc::SourceList "{folder}/sources.list";\nDir::Etc::SourceParts "{parts}";\n'
                      f'Dir::State::Lists "{lists}";\nAPT::Sandbox::User "root";\n')
    try:
        with packagekitd(status, system_service, ("system-update", "system-sources-refresh"), APT_CONFIG=str(config)):
            yield name
    finally:
        run("dpkg", "--purge", name)


def test_settings_software_update_page(session, status, package_kit):
    """The Software Update page with the keyboard, against the real
    PackageKit and apt: it finds the new version of a package, installs it,
    and says that the computer has to restart for it, as for any firmware."""
    entry, runtime, display = session
    log_path = OUT / "settings-software-update.log"
    log = open(log_path, "w")
    note = Path(runtime) / "mfruit-settings-restart-for-updates"

    def text():
        return log_path.read_text(errors="replace")

    def wait_for_line(line, seconds=60):
        assert wait_for(lambda: line in text(), seconds), \
            (line, text()[-4000:], (OUT / "packagekit.log").read_text(errors="replace")[-4000:])

    def installed():
        return run("dpkg-query", "-W", "-f", "${Version}", package_kit).stdout

    assert installed() == "1.0"
    process = as_user(entry, runtime, ["mfruit-settings", "software-update"],
                      {"WAYLAND_DISPLAY": display, "QT_QPA_PLATFORM": "wayland", "QT_QUICK_BACKEND": "software",
                       "QT_LOGGING_RULES": "mfruit.settings.debug=true", **session_bus_environment(runtime),
                       **status.environment()}, log)
    try:
        wait_for_line("mfruit.settings: showing software-update")
        wait_for_line("mfruit.settings: updates: 1 to install, 0 to remove, 0 held back")
        time.sleep(1.5)
        grim(runtime, display, OUT / "settings-software-update.png")
        assert installed() == "1.0"

        # The keyboard starts on Update Now.
        press(session, "-k", "Return")
        wait_for_line("mfruit.settings: updates: installed 1 exit 1")
        assert installed() == "2.0"
        wait_for_line("mfruit.settings: updates: SoftwareUpdates::UpToDate")
        assert note.exists()
        time.sleep(1.5)
        grim(runtime, display, OUT / "settings-software-update-done.png")

        # Restart Now is next, and asks first.
        press(session, "-k", "Tab")
        press(session, "-k", "Return")
        time.sleep(1)
        press(session, "-k", "Return")
        asked = STATUS_DIR / "system" / "logind.jsonl"
        assert wait_for(lambda: said_by(asked)), text()[-4000:]
        assert said_by(asked)[-1]["method"] == "Reboot"

        assert process.poll() is None, text()[-4000:]
        assert not re.search(r"qml: |\.qml:\d+", text()), text()[-4000:]
    finally:
        stop(process)
        log.close()
        note.unlink(missing_ok=True)


# GPIO & Sensors ---------------------------------------------------------------------

def test_gpio_files():
    files = files_of("mfruitos-gpio")
    for path in ("/usr/bin/mfruit-gpio", "/usr/share/mfruit-gpio/helper.py",
                 "/usr/share/mfruit-gpio/sensors/bme280.py", "/usr/share/applications/org.mfruitos.Gpio.desktop",
                 "/usr/share/icons/hicolor/scalable/apps/org.mfruitos.Gpio.svg",
                 "/usr/share/man/man1/mfruit-gpio.1.gz"):
        assert path in files, path
    version = run("dpkg-query", "-W", "-f", "${Version}", "mfruitos-gpio").stdout.strip()
    assert run("mfruit-gpio", "--version").stdout.strip() == f"mfruit-gpio {version}"
    # What the helper runs, and Raspberry Pi's GPIO Zero.
    assert Path("/usr/bin/pinctrl").exists() and Path("/usr/sbin/i2cdetect").exists()
    assert run("dpkg-query", "-W", "-f", "${Version}", "python3-gpiozero").stdout.startswith("2.")


def test_gpio_blinks_a_pin_and_writes_the_program(session, shell):
    """GPIO & Sensors with the keyboard: the header of a Raspberry Pi 4 from the
    real mfruitos-hardware, GPIO17 switched on and blinking with the real
    helper, on GPIO Zero's mock pins as a container has none, and its program
    saved for Thonny. The pin is let go of first, and the helper ends with the
    window."""
    entry, runtime, display = session
    _, shell_log = shell
    folder = runtime / "gpio-test"
    for name, text in (("proc/device-tree/model", "Raspberry Pi 4 Model B Rev 1.5\0"),
                       ("proc/device-tree/compatible", "raspberrypi,4-model-b\0brcm,bcm2711\0")):
        (folder / name).parent.mkdir(parents=True, exist_ok=True)
        (folder / name).write_text(text)
    # How a Raspberry Pi 4 looks with I2C and the serial port on, and nothing
    # on the header.
    names = {2: "a0    pu | hi // GPIO2 = SDA1", 3: "a0    pu | hi // GPIO3 = SCL1",
             14: "a5    pn | hi // GPIO14 = TXD1", 15: "a5    pu | hi // GPIO15 = RXD1"}
    table = "".join(f"{gpio:2}: {names.get(gpio, f'ip    pd | lo // GPIO{gpio} = input')}\n" for gpio in range(28))
    (folder / "table").write_text(table)
    (folder / "pinctrl").write_text(
        '#!/bin/sh\nfor pin in $(echo "$2" | tr , " "); do grep "^ *$pin:" "$(dirname "$0")/table"; done\n')
    (folder / "pinctrl").chmod(0o755)
    log_path = OUT / "gpio.log"
    log = open(log_path, "w")
    service = as_user(entry, runtime, ["/usr/libexec/mfruitos-hardware"],
                      {"MFRUITOS_HARDWARE_ROOT": str(folder), **session_bus_environment(runtime)}, log)
    process = None

    def text():
        return log_path.read_text(errors="replace")

    def wait_for_line(pattern):
        assert wait_for(lambda: re.search(pattern, text())), (pattern, text()[-6000:])

    def picture(name):
        time.sleep(1.5)
        return grim(runtime, display, OUT / f"gpio-{name}.png")

    def board_is_there():
        return as_person(entry, runtime, display, "busctl", "--user", "call", "org.freedesktop.DBus",
                         "/org/freedesktop/DBus", "org.freedesktop.DBus", "NameHasOwner", "s",
                         "org.mfruitos.Hardware1").stdout.strip() == "b true"

    helper = ("pgrep", "-u", PERSON, "-f", "mfruit-gpio/helper.py")
    mark = len(shell_log.read_text(errors="replace"))
    try:
        # Before the app asks for it: D-Bus would start one that sees the
        # container, which is no Raspberry Pi.
        assert wait_for(board_is_there, 10) and service.poll() is None, text()
        process = as_user(entry, runtime, ["mfruit-gpio"],
                          {"WAYLAND_DISPLAY": display, "QT_QPA_PLATFORM": "wayland", "QT_QUICK_BACKEND": "software",
                           "QT_LOGGING_RULES": "mfruit.gpio.debug=true", "GPIOZERO_PIN_FACTORY": "mock",
                           "MFRUIT_GPIO_TOOLS": str(folder), **session_bus_environment(runtime)}, log)
        wait_for_line(r'hears \{"event": "ready"\}')
        wait_for_line(r'hears \{"event": "pins"')
        assert run(*helper, check=False).returncode == 0
        assert wait_for(lambda: re.search(r"dock: .*org\.mfruitos\.Gpio\.desktop \[running 1 window\(s\) active",
                                          since(shell_log, 0)), 30), since(shell_log, mark)[-4000:]
        picture("pins")

        # Pin 11 is GPIO17; Output is after Not Used.
        press(session, *["-k", "Down"] * 6, "-k", "Tab", "-k", "Right")
        wait_for_line(r'hears \{"event": "pin", "gpio": 17, "as": "output", "on": false')
        time.sleep(1)
        press(session, "-k", "Tab", "-k", "space")
        wait_for_line(r'hears \{"event": "pin", "gpio": 17, "as": "output", "on": true')
        width, height, rows = picture("output")
        accent = sum(close_to(rows[y][x], ACCENT, 24) for y in range(height) for x in range(width))
        assert accent > 400, f"{accent} pixels of the accent colour in gpio-output.png"
        press(session, "-k", "Tab", "-k", "space")
        wait_for_line(r'hears \{"event": "pin", "gpio": 17, "as": "blink"')
        picture("blink")

        # The speed, Copy, and Open in Thonny, which is not installed here.
        press(session, "-k", "Tab", "-k", "Tab", "-k", "Tab", "-k", "Return")
        wait_for_line(r'hears \{"event": "released", "gpio": 17\}')
        program = Path(entry.pw_dir) / "Documents" / "GPIO Programs" / "blink_gpio17.py"
        assert wait_for(program.is_file, 10), text()[-4000:]
        wait_for_line(r"cannot open Thonny")
        picture("thonny")
        # The program runs as it is, for as long as it is let.
        ran = run("runuser", "-u", PERSON, "--", "env", "GPIOZERO_PIN_FACTORY=mock", "timeout", "3", "python3",
                  str(program), check=False)
        assert (ran.returncode, ran.stderr) == (124, ""), (ran, program.read_text())

        assert process.poll() is None, text()[-4000:]
        assert not re.search(r"qml: |\.qml:\d+|Traceback|look-failed", text()), text()[-4000:]
    finally:
        if process is not None:
            stop(process)
        stop(service)
        log.close()
    assert wait_for(lambda: run(*helper, check=False).returncode == 1, 10), "the helper is still there"


# mFruit Store -----------------------------------------------------------------------

def test_store_files():
    files = files_of("mfruitos-store")
    for path in ("/usr/bin/mfruit-store", "/usr/share/applications/org.mfruitos.Store.desktop",
                 "/usr/share/icons/hicolor/scalable/apps/org.mfruitos.Store.svg",
                 "/usr/share/mfruit-store/discover.json", "/usr/share/man/man1/mfruit-store.1.gz"):
        assert path in files, path
    assert Path("/usr/bin/mfruit-store").read_bytes()[:4] == b"\x7fELF"
    version = run("dpkg-query", "-W", "-f", "${Version}", "mfruitos-store").stdout.strip()
    assert run("mfruit-store", "--version").stdout.strip() == f"mfruit-store {version}"


def package_state(name):
    return run("dpkg-query", "-W", "-f", "${db:Status-Status}", name, check=False).stdout


@contextlib.contextmanager
def apt_lock():
    """The lock that apt and dpkg have while they install, held here."""
    with open("/var/lib/dpkg/lock-frontend", "a") as lock:
        fcntl.lockf(lock, fcntl.LOCK_EX | fcntl.LOCK_NB)
        yield


def pictures_that_came(log, listed):
    """How many of an app's pictures its page has: those that Debian's server
    lists, but for each that it then did not send."""
    return listed - log.count(": QML Image: ")


def test_store_installs_opens_and_removes_vlc(session, shell, status, system_service):
    """The done-when of the mFruit Store prompt's first task, with the keyboard,
    against the real PackageKit and apt and the archives the image uses:
    mFruit Store gets the catalogue, which came with no lists so far, and finds
    VLC; waits while something else has apt's lock, for longer than PackageKit
    does, and then installs it by itself; starts it; and removes it, once
    asked, leaving what came along."""
    entry, runtime, display = session
    _, shell_log = shell
    log_path = OUT / "store.log"
    log = open(log_path, "w")

    def text():
        return log_path.read_text(errors="replace")

    def wait_for_line(pattern, seconds=60, start=0):
        assert wait_for(lambda: re.search(pattern, text()[start:]), seconds), \
            (pattern, text()[-6000:], (OUT / "packagekit.log").read_text(errors="replace")[-4000:])
        return re.search(pattern, text()[start:])

    def picture(name):
        time.sleep(1.5)
        return grim(runtime, display, OUT / f"store-{name}.png")

    assert package_state("vlc") != "installed"
    # What labwc does on a real screen: hand the session's variables to
    # D-Bus, for the apps that mfruitos-core starts.
    update = as_person(entry, runtime, display, "dbus-update-activation-environment", f"WAYLAND_DISPLAY={display}",
                       "XDG_CURRENT_DESKTOP=mFruit:wlroots", f"DISPLAY={x_display(entry, labwc_pid(entry))}")
    assert update.returncode == 0, update.stderr
    with packagekitd(status, system_service, ("system-sources-refresh", "package-install", "package-remove")):
        process = as_user(entry, runtime, ["mfruit-store"],
                          {"WAYLAND_DISPLAY": display, "QT_QPA_PLATFORM": "wayland", "QT_QUICK_BACKEND": "software",
                           "QT_LOGGING_RULES": "mfruit.store.debug=true;mfruit.packagekit.debug=true",
                           **session_bus_environment(runtime), **status.environment()}, log)
        try:
            # Debian's catalogue: well over a thousand desktop apps.
            wait_for_line(r"catalogue: \d{4,} apps", 300)
            # It opens with Discover, and every app chosen for that is there.
            wait_for_line(r"discover: 3 cards, 6 rows, not there: none\n")
            picture("discover")

            press(session, "vlc")
            time.sleep(1)
            picture("search")
            press(session, "-k", "Return")
            wait_for_line(r"showing org\.videolan\.vlc in vlc\n")
            found = wait_for_line(r"package: vlc \S*Available version (\S+) new  download (.+) extras (\d+) ", 120)
            print(f"VLC {found[1]}: {found[2]} to download, with {found[3]} other packages")
            # Its pictures come from Debian's web site, which is not what is
            # tested here: there may be none.
            pictures = int(wait_for_line(r"pictures: org\.videolan\.vlc (\d+)\n", 90)[1])
            print(f"{pictures} pictures")
            time.sleep(5 if pictures else 0)
            picture("vlc")

            # Something else has the lock, for longer than the ten seconds
            # PackageKit waits: mFruit Store says so, and goes on waiting.
            with apt_lock():
                press(session, "-k", "Return")
                wait_for_line(r'"InstallPackages" waits for another installation', 30)
                time.sleep(15)
                assert "Could not get lock" in text(), text()[-4000:]
                waiting = text()
                picture("waiting")
                assert "goes on" not in waiting[waiting.index("waits for another installation"):], waiting[-4000:]
                assert package_state("vlc") != "installed"
            began = time.monotonic()
            wait_for_line(r'"InstallPackages" goes on', 60)
            time.sleep(3)
            picture("installing")
            wait_for_line(r"package: vlc \S*Installed version", 600)
            print(f"installed {time.monotonic() - began:.0f} s after the lock was free")
            assert package_state("vlc") == "installed"
            picture("installed")

            # The keyboard is on Open now.
            mark = len(shell_log.read_text(errors="replace"))
            press(session, "-k", "Return")
            wait_for_line(r"opens \S*vlc\.desktop")
            assert wait_for(lambda: core_running(session) == ["vlc.desktop"], 30), core_running(session)
            assert wait_for(lambda: re.search(r"dock: .*vlc\.desktop \[running", since(shell_log, mark)), 60), \
                since(shell_log, mark)[-4000:] + (OUT / "session-bus.log").read_text(errors="replace")[-4000:]
            picture("vlc-open")
            run("pkill", "-u", PERSON, "-x", "vlc", check=False)
            assert wait_for(lambda: core_running(session) == [], 20)
            assert wait_for(lambda: re.search(r"dock: .*org\.mfruitos\.Store\.desktop \[running 1 window\(s\) active",
                                              since(shell_log, mark)), 20), since(shell_log, mark)[-4000:]
            time.sleep(1)

            # Remove, which asks first: Return does not do it, a click does.
            # The keyboard passes the pictures, if any came, the version, the
            # size and the package.
            came = pictures_that_came(text(), pictures)
            print(f"{came} of the pictures came")
            press(session, *["-k", "Tab"] * (5 if came else 4), "-k", "Return")
            width, height, rows = picture("remove")
            assert package_state("vlc") == "installed"
            # In the middle of the page, beside the sidebar.
            x0, x1, y0, y1 = width // 2 - 150, width // 2 + 300, height // 4, height * 3 // 4
            red = [(x, y) for y in range(y0, y1) for x in range(x0, x1) if close_to(rows[y][x], RED, 24)]
            assert red, "no Remove button in store-remove.png"
            start = len(text())
            click_at(session, sum(x for x, _ in red) // len(red), sum(y for _, y in red) // len(red))
            wait_for_line(r"package: vlc \S*Available version", 180, start)
            assert package_state("vlc") != "installed"
            # What came along stays: mFruit Store clears nothing out.
            assert package_state("vlc-bin") == "installed"
            assert run("dpkg", "--audit").stdout == ""
            picture("removed")

            # Again, from the list this time: Space presses the row's button.
            start = len(text())
            press(session, "-k", "Escape")
            time.sleep(1)
            press(session, "-k", "Down", "-k", "space")
            wait_for_line(r"gets org\.videolan\.vlc\n", 20, start)
            wait_for_line(r"package: vlc \S*Installed version", 300, start)
            assert package_state("vlc") == "installed"
            picture("list-button")

            asked = {json.loads(line)["action"] for line in (system_service / "polkit.jsonl").read_text().splitlines()}
            assert {"org.freedesktop.packagekit.package-install",
                    "org.freedesktop.packagekit.package-remove"} <= asked, asked
            assert process.poll() is None, text()[-4000:]
            # But for a picture that did not come.
            own = "".join(line for line in text().splitlines(True) if "QML Image: " not in line)
            assert not re.search(r"qml: |\.qml:\d+", own), own[-4000:]
        finally:
            run("pkill", "-u", PERSON, "-x", "vlc", check=False)
            stop(process)
            log.close()
            # As it was, for the tests that follow.
            run("apt-get", "remove", "-y", "-q", "vlc", check=False)


def test_store_updates_page(session, status, package_kit):
    """mFruit Store's Updates page with the keyboard, against the real
    PackageKit and apt: it finds the new version of a package that is no app,
    lists it with the system's, installs it with Update All, and restarts the
    computer for it once asked."""
    entry, runtime, display = session
    log_path = OUT / "store-updates.log"
    log = open(log_path, "w")
    note = Path(runtime) / "mfruit-settings-restart-for-updates"
    asked = STATUS_DIR / "system" / "logind.jsonl"

    def text():
        return log_path.read_text(errors="replace")

    def wait_for_line(line, seconds=60):
        assert wait_for(lambda: line in text(), seconds), \
            (line, text()[-4000:], (OUT / "packagekit.log").read_text(errors="replace")[-4000:])

    def installed():
        return run("dpkg-query", "-W", "-f", "${Version}", package_kit).stdout

    def restarts():
        return asked.read_text().splitlines() if asked.exists() else []

    assert installed() == "1.0"
    before = len(restarts())
    process = as_user(entry, runtime, ["mfruit-store"],
                      {"WAYLAND_DISPLAY": display, "QT_QPA_PLATFORM": "wayland", "QT_QUICK_BACKEND": "software",
                       "QT_LOGGING_RULES": "mfruit.store.debug=true;mfruit.packagekit.debug=true",
                       **session_bus_environment(runtime), **status.environment()}, log)
    try:
        wait_for_line("mfruit.store: catalogue:")
        time.sleep(1.5)
        press_after_pointer(session, "-M", "ctrl", "-k", "3", "-m", "ctrl")
        wait_for_line("mfruit.store: updates: 1 to install, 0 to remove, 0 held back")
        time.sleep(1.5)
        grim(runtime, display, OUT / "store-updates.png")
        assert installed() == "1.0"

        # Down from the search field goes to Update All.
        press(session, "-k", "Down", "-k", "Return")
        wait_for_line("mfruit.store: updates: installed 1 exit 1")
        assert installed() == "2.0"
        wait_for_line("mfruit.store: updates: SoftwareUpdates::UpToDate")
        # Settings says so too, from the same note.
        assert note.exists()
        time.sleep(1.5)
        grim(runtime, display, OUT / "store-updates-done.png")

        # Restart is next, and asks first.
        press(session, "-k", "Tab", "-k", "Return")
        time.sleep(1)
        grim(runtime, display, OUT / "store-updates-restart.png")
        assert len(restarts()) == before
        press(session, "-k", "Return")
        assert wait_for(lambda: len(restarts()) > before), text()[-4000:]
        assert json.loads(restarts()[-1])["method"] == "Reboot"

        assert process.poll() is None, text()[-4000:]
        assert not re.search(r"qml: |\.qml:\d+", text()), text()[-4000:]
    finally:
        stop(process)
        log.close()
        note.unlink(missing_ok=True)


def window_pictures(log):
    """The sizes of the pictures that a program's window showed, one after the
    other and each once, as (width, height); from a log with WAYLAND_DEBUG."""
    window = re.search(r"\.get_xdg_surface\(new id xdg_surface#\d+, (wl_surface#\d+)\)", log)
    assert window, log[-4000:]
    sizes, shown = {}, []
    for line in log.splitlines():
        # In shared memory, after the offset there; or the graphics chip's.
        made = re.search(r"\.create_buffer\(new id (wl_buffer#\d+), \d+, (\d+), (\d+), ", line) \
            or re.search(r"\.create_immed\(new id (wl_buffer#\d+), (\d+), (\d+), ", line)
        if made:
            sizes[made[1]] = (int(made[2]), int(made[3]))
        attached = re.search(rf"{window[1]}\.attach\((wl_buffer#\d+), ", line)
        if attached and shown[-1:] != [sizes[attached[1]]]:
            shown.append(sizes[attached[1]])
    return shown


@pytest.mark.parametrize("program,ready,size", [("store", "mfruit.store: catalogue:", (1100, 760)),
                                                ("processing", "mfruit.processing: list:", (1000, 720))])
def test_apps_that_open_at_their_size(session, status, program, ready, size):
    """mFruit Store and Processing open as windows of their own size on a
    monitor. This one is not as tall as they are: labwc makes them fit, with
    their title bar, once. In full screen they fill it, and are that size
    again after it. On a built-in screen they ask for full screen themselves
    (tst_builtinscreen): a headless screen is not one to them."""
    entry, runtime, display = session
    log_path = OUT / f"{program}-opens.log"
    with on_a_monitor(entry), open(log_path, "w") as log:
        process = as_user(entry, runtime, [f"mfruit-{program}"],
                          {"WAYLAND_DISPLAY": display, "WAYLAND_DEBUG": "1", "QT_QPA_PLATFORM": "wayland",
                           "QT_QUICK_BACKEND": "software", "QT_LOGGING_RULES": f"mfruit.{program}.debug=true",
                           **session_bus_environment(runtime), **status.environment()}, log)
        try:
            text = lambda: log_path.read_text(errors="replace")  # noqa: E731
            assert wait_for(lambda: ready in text() and ".attach(wl_buffer" in text(), 60), \
                text()[-4000:]
            time.sleep(2)
            width, height, _ = grim(runtime, display, OUT / f"{program}-opens.png")
            shown = window_pictures(text())
            assert len(shown) <= 2 and {wide for wide, _ in shown} == {size[0]}, shown
            # The status bar and a title bar are over it.
            assert height - 100 < shown[-1][1] < height - 50, shown
            # labwc's key for the title bar's green button, twice.
            press_after_pointer(session, "-M", "logo", "-k", "a", "-m", "logo")
            assert wait_for(lambda: window_pictures(text())[-1][0] == width, 10), window_pictures(text())
            time.sleep(1)
            grim(runtime, display, OUT / f"{program}-full.png")
            press_after_pointer(session, "-M", "logo", "-k", "a", "-m", "logo")
            assert wait_for(lambda: window_pictures(text())[-1][0] == size[0], 10), window_pictures(text())
            time.sleep(1)
            assert window_pictures(text())[-1] == shown[-1], window_pictures(text())
            assert process.poll() is None, text()[-4000:]
        finally:
            stop(process)


# Browser ----------------------------------------------------------------------------

def test_browser_files():
    files = files_of("mfruitos-browser")
    for path in ("/usr/bin/mfruit-browser", "/usr/share/applications/org.mfruitos.Browser.desktop",
                 "/usr/share/icons/hicolor/scalable/apps/org.mfruitos.Browser.svg",
                 "/usr/share/man/man1/mfruit-browser.1.gz"):
        assert path in files, path
    version = run("dpkg-query", "-W", "-f", "${Version}", "mfruitos-browser").stdout.strip()
    assert run("mfruit-browser", "--version").stdout.strip() == f"mfruit-browser {version}"


def test_browser_opens_a_page(session, shell):
    """A page that the test serves, as Raspberry Pi OS's own GTK and WebKit
    draw it in labwc; the dock has the browser as an app that runs. A container
    has no rights for WebKit's sandbox, which is off here only."""
    entry, runtime, display = session
    _, shell_log = shell
    pages = partial(SimpleHTTPRequestHandler, directory=REPO / "applications" / "mfruit-browser" / "tests" / "pages")
    server = ThreadingHTTPServer(("127.0.0.1", 0), pages)
    threading.Thread(target=server.serve_forever, daemon=True).start()
    log_path = OUT / "browser.log"
    mark = len(shell_log.read_text(errors="replace"))
    with open(log_path, "w") as log:
        process = as_user(entry, runtime, ["mfruit-browser", f"http://127.0.0.1:{server.server_port}/hills.html"],
                          {"WAYLAND_DISPLAY": display, "GDK_BACKEND": "wayland", "LIBGL_ALWAYS_SOFTWARE": "1",
                           "WEBKIT_DISABLE_SANDBOX_THIS_IS_DANGEROUS": "1", **session_bus_environment(runtime)}, log)
        try:
            running = r"dock: .*org\.mfruitos\.Browser\.desktop \[running 1 window\(s\)"
            assert wait_for(lambda: re.search(running, since(shell_log, mark)), 60), log_path.read_text()[-4000:]

            def drawn():
                """The three coloured fields of the page."""
                _, _, rows = grim(runtime, display, OUT / "browser.png")
                points = [px for row in rows[::6] for px in row[::6]]
                return all(sum(close_to(px, colour, 8) for px in points) > 50
                           for colour in ((0x38, 0xa5, 0xb8), (0xf1, 0x9c, 0x45), (0x72, 0x69, 0xe3)))

            assert wait_for(drawn, 60), log_path.read_text()[-4000:]
            assert process.poll() is None
        finally:
            stop(process)
            server.shutdown()
    said = log_path.read_text(errors="replace")
    assert "CRITICAL" not in said and "Theme parser" not in said, said[-4000:]


# Processing -------------------------------------------------------------------------

def test_processing_files():
    files = files_of("mfruitos-processing")
    for path in ("/usr/bin/mfruit-processing", "/usr/share/applications/org.mfruitos.Processing.desktop",
                 "/usr/share/icons/hicolor/scalable/apps/org.mfruitos.Processing.svg",
                 "/usr/share/man/man1/mfruit-processing.1.gz"):
        assert path in files, path
    assert Path("/usr/bin/mfruit-processing").read_bytes()[:4] == b"\x7fELF"
    version = run("dpkg-query", "-W", "-f", "${Version}", "mfruitos-processing").stdout.strip()
    assert run("mfruit-processing", "--version").stdout.strip() == f"mfruit-processing {version}"


def processing_pids():
    return run("pgrep", "-u", PERSON, "-x", "mfruit-processi", check=False).stdout.split()


def test_ctrl_shift_escape_opens_processing(session, shell):
    """From anywhere, through mfruitos-core. Pressed again, the window that is
    open comes forward."""
    entry, runtime, display = session
    _, log_path = shell
    # What labwc does on a real screen: hand the session's variables to D-Bus,
    # for the apps that mfruitos-core starts. It starts again, to have them.
    update = as_person(entry, runtime, display, "dbus-update-activation-environment", f"WAYLAND_DISPLAY={display}",
                       "XDG_CURRENT_DESKTOP=mFruit:wlroots", f"DISPLAY={x_display(entry, labwc_pid(entry))}",
                       "QT_QPA_PLATFORM=wayland", "QT_QUICK_BACKEND=software")
    assert update.returncode == 0, update.stderr
    run("pkill", "-u", PERSON, "-x", "mfruitos-core", check=False)
    mark = len(log_path.read_text(errors="replace"))
    keys = ("-M", "ctrl", "-M", "shift", "-k", "Escape", "-m", "shift", "-m", "ctrl")
    active = r"dock: .*org\.mfruitos\.Processing\.desktop \[running 1 window\(s\) active"
    try:
        press(session, *keys)
        assert wait_for(lambda: re.search(active, since(log_path, mark)), 30), since(log_path, mark)[-4000:]
        assert core_running(session) == ["org.mfruitos.Processing.desktop"]
        [pid] = processing_pids()
        time.sleep(2)
        grim(runtime, display, OUT / "processing.png")
        press(session, *keys)
        time.sleep(3)
        assert processing_pids() == [pid]
        assert "2 window(s)" not in since(log_path, mark), since(log_path, mark)[-4000:]
    finally:
        run("pkill", "-u", PERSON, "-x", "mfruit-processi", check=False)
    assert wait_for(lambda: core_running(session) == [], 10)


def computer_with_units(folder, units):
    """A /proc for Processing where the processes in units ({pid: control
    group}) have a systemd unit, as every app has on a Raspberry Pi: this
    container has no systemd. The rest is real, links to the files there."""
    shutil.rmtree(folder, ignore_errors=True)
    (folder / "proc").mkdir(parents=True)
    (folder / "sys").symlink_to("/sys")
    for name in ("stat", "meminfo", "net", "uptime"):
        (folder / "proc" / name).symlink_to(f"/proc/{name}")
    for pid, group in units.items():
        place = folder / "proc" / str(pid)
        place.mkdir()
        for name in ("stat", "statm", "cmdline", "smaps_rollup"):
            (place / name).symlink_to(f"/proc/{pid}/{name}")
        (place / "cgroup").write_text(f"0::{group}\n")
    return folder


def test_processing_lists_an_app_and_quits_it(session, shell):
    """The file manager, started by mfruitos-core: Processing names it, finds
    its window among labwc's, and Quit closes that, all with the keyboard.
    The process ends, and its line and its details with it."""
    entry, runtime, display = session
    _, shell_log = shell
    log_path = OUT / "processing.log"

    def text():
        return log_path.read_text(errors="replace")

    def wait_for_line(line, seconds=20):
        assert wait_for(lambda: f"mfruit.processing: {line}\n" in text(), seconds), (line, text()[-4000:])

    mark = len(shell_log.read_text(errors="replace"))
    [pid] = core(session, "call", "org.mfruitos.Core1.Apps", "Launch", "s", "pcmanfm.desktop")
    slices = f"/user.slice/user-{entry.pw_uid}.slice/user@{entry.pw_uid}.service"
    root = computer_with_units(Path("/tmp/processing-root"), {
        pid: f"{slices}/app.slice/app-mfruit-pcmanfm-1f.scope",
        shell_pid(entry): f"{slices}/session.slice/mfruit-shell.service"})
    with open(log_path, "w") as log:
        process = None
        try:
            assert wait_for(lambda: re.search(r"dock: .*pcmanfm\.desktop \[running 1 window\(s\)",
                                              since(shell_log, mark)), 30), since(shell_log, mark)[-4000:]
            process = as_user(entry, runtime, ["mfruit-processing"],
                              {"WAYLAND_DISPLAY": display, "QT_QPA_PLATFORM": "wayland",
                               "QT_QUICK_BACKEND": "software", "MFRUIT_PROCESSING_ROOT": str(root),
                               "QT_LOGGING_RULES": "mfruit.processing.debug=true",
                               **session_bus_environment(runtime)}, log)
            wait_for_line("windows: listed by the compositor")
            # The shell is no app: it is in Everything.
            wait_for_line("list: File")
            time.sleep(3)
            grim(runtime, display, OUT / "processing-list.png")
            press(session, "-k", "Down", "-k", "Return")
            wait_for_line("details: File with 1 windows")
            time.sleep(1)
            width, height, rows = grim(runtime, display, OUT / "processing-details.png")
            # Its icon, and not the plain grey tile that is there without one.
            assert count(rows, GRAY, 8, width // 4, width // 2, height // 3, height * 2 // 3) < 500
            # The keyboard is on Quit.
            press(session, "-k", "Return")
            wait_for_line("quit pcmanfm.desktop with 1 windows")
            wait_for_line("ended: File")
            wait_for_line("list: nothing")
            assert not Path(f"/proc/{pid}").exists()
            assert wait_for(lambda: not re.search(r"pcmanfm\.desktop \[running",
                                                  since(shell_log, mark).rsplit("dock: ", 1)[-1]), 10)
            time.sleep(1)
            grim(runtime, display, OUT / "processing-quit.png")
            assert process.poll() is None and not QML_ERROR.search(text()), text()[-4000:]
        finally:
            if process:
                stop(process)
            run("pkill", "-u", PERSON, "-x", "pcmanfm", check=False)
            shutil.rmtree(root, ignore_errors=True)
    assert wait_for(lambda: core_running(session) == [], 10)


@pytest.fixture
def cable_of_the_screen(session):
    with cable(session, "HEADLESS-1"):
        yield


def test_shell_comes_back_with_the_screen(session, shell, app, cable_of_the_screen):
    """The screen goes and comes back, as when its cable is pulled out and
    pushed in again. The shell takes its surfaces down, draws nothing on the
    stand-in Qt makes for no screen at all, and draws them once more, once,
    when the screen is back. The app fits under the status bar again."""
    entry, runtime, display = session
    _, log_path = shell
    _, app_log = app
    mark = len(log_path.read_text(errors="replace"))
    press(session, "-M", "logo", "-k", "F11", "-m", "logo")
    wait_in_log(log_path, mark, "mfruit-shell: HEADLESS-1 has gone")
    wait_in_log(log_path, mark, "mfruit-shell: no screen")
    # The Super key with no screen: search waits, and the shell runs on. On
    # the Pi it opened on Qt's stand-in, labwc closed it, and Qt quit the
    # shell with its last window, exit 0, which systemd does not restart.
    call_shell(session, "ToggleSearch")
    wait_in_log(log_path, mark, "mfruit-shell: no screen to open a panel on")
    # A notification with no screen: no banner on the stand-in either. It
    # lasts a second, so it is gone before the screen comes back.
    notify = as_person(*session, "notify-send", "-t", "1000", "No screen", "Kept in Notification Centre")
    assert notify.returncode == 0, notify.stderr
    time.sleep(2)
    assert shell[0].poll() is None, since(log_path, mark)[-4000:]
    back = len(log_path.read_text(errors="replace"))
    press(session, "-M", "logo", "-k", "F12", "-m", "logo")
    wait_in_log(log_path, back, "mfruit-shell: in place on HEADLESS-1")
    time.sleep(2)
    # layershellqt warns when a surface is made for Qt's stand-in.
    assert "for placeholder screen" not in since(log_path, mark), since(log_path, mark)[-4000:]
    after = since(log_path, back)
    assert shell[0].poll() is None, after[-4000:]
    for part in ("background", "status bar", "dock", "home screen"):
        assert after.count(f"mfruit-shell: {part} on HEADLESS-1") == 1, part
    assert sorted(LAYER_SURFACE.findall(after)) == [("1", "mfruit-shell-background"), ("1", "mfruit-shell-dock"),
                                                    ("2", "mfruit-shell-dock-front"),
                                                    ("2", "mfruit-shell-status-bar")], after[-4000:]
    assert wait_for(lambda: clear_of_the_shell(app_log.read_text(errors="replace"), zones(log_path)), 10), \
        app_sizes(app_log.read_text(errors="replace"))
    grim(runtime, display, OUT / "screen-back.png")


def test_shell_comes_back_and_apps_survive(session, status, shell, app):
    """As if the shell crashed and mfruit-shell.service started it again."""
    entry, runtime, display = session
    app_process, app_log = app
    os.kill(shell_pid(entry), signal.SIGKILL)
    assert wait_for(lambda: shell[0].poll() is not None, 10)
    # Without the shell, labwc gives the app the whole screen.
    assert wait_for(lambda: not clear_of_the_shell(app_log.read_text(errors="replace"), zones(shell[1])), 10)
    log_path = OUT / "shell-again.log"
    process, log = start_shell(entry, runtime, display, status, log_path)
    try:
        text = log_path.read_text(errors="replace")
        check_surfaces(text)
        # It finds the app's window, and shows what the services say now;
        # with the window showing, the dock hides.
        assert wait_for(lambda: "dock: mfruit-session-probe.desktop [pinned running 1 window(s)"
                        in log_path.read_text(errors="replace"), 10), log_path.read_text(errors="replace")[-4000:]
        assert wait_for(lambda: "mfruit-shell: dock hidden on HEADLESS-1" in log_path.read_text(errors="replace"),
                        10), log_path.read_text(errors="replace")[-4000:]
        for line in ("network: wifi strength 20 name mFruitNet", "volume: 40% muted",
                     "power: battery 50 not charging warning level 1 voltage ok"):
            assert line in log_path.read_text(errors="replace"), line
        # The app ran on, and is clear of the status bar again.
        assert app_process.poll() is None, app_log.read_text()[-4000:]
        assert wait_for(lambda: clear_of_the_shell(app_log.read_text(errors="replace"), zones(log_path)), 10), \
            app_sizes(app_log.read_text(errors="replace"))
        grim(runtime, display, OUT / "shell-again.png")
    finally:
        stop(process)
        log.close()


def test_startup_apps_open_once_a_login(session, status):
    """What ~/.config/autostart has, once the desktop is there, and not again
    when the shell comes back. systemd would give the shell its folder."""
    entry, runtime, display = session
    folder = runtime / "mfruit-shell"
    folder.mkdir(mode=0o700)
    os.chown(folder, entry.pw_uid, entry.pw_gid)
    # As Settings adds one, with a program that the app has no more; and one
    # that added itself, which is turned off.
    added = MARKER_DESKTOP.replace("/usr/bin/touch", "/nonexistent/touch")
    files = [write_as(entry, ".config/autostart/mfruit-marker.desktop",
                      added + "X-mFruit-Added=true\nX-mFruit-Choice=on\n"),
             write_as(entry, ".config/autostart/off.desktop",
                      "[Desktop Entry]\nType=Application\nName=Off\nExec=/bin/true\nHidden=true\n")]
    marker = Path(MARKER)
    marker.unlink(missing_ok=True)
    extra = {"RUNTIME_DIRECTORY": str(folder)}
    try:
        for name, line in (("startup", "startup: 1 apps to open"),
                           ("startup-again", "startup: the apps were opened before in this session")):
            log_path = OUT / f"shell-{name}.log"
            process, log = start_shell(entry, runtime, display, status, log_path, extra)
            try:
                text = lambda: log_path.read_text(errors="replace")  # noqa: E731
                assert wait_for(lambda: line in text(), 10), text()[-4000:]
                if name == "startup":
                    assert wait_for(marker.exists, 10), text()[-4000:]
                    # The desktop was there first.
                    assert text().index("in place") < text().index("started mfruit-marker.desktop")
                    marker.unlink()
                    # An app that adds itself is told of.
                    files.append(write_as(entry, ".config/autostart/chat.desktop",
                                          "[Desktop Entry]\nType=Application\nName=Chat\nExec=/bin/true\n"))
                    assert wait_for(lambda: '"Chat Opens at Login"' in text(), 10), text()[-4000:]
                    time.sleep(1)
                    grim(runtime, display, OUT / "startup-apps-news.png")
                else:
                    time.sleep(3)
                    assert not marker.exists()
                    assert "Opens at Login" not in text()
                assert "off.desktop" not in text()
                assert not QML_ERROR.search(text()), QML_ERROR.search(text())
            finally:
                stop(process)
                log.close()
    finally:
        for path in files:
            path.unlink(missing_ok=True)
        shutil.rmtree(folder)


def test_gtk_apps_get_the_mfruit_theme_by_default(session):
    entry, runtime, display = session
    picture = OUT / "gtk.png"
    env = {"PATH": "/usr/bin:/bin", "HOME": entry.pw_dir, "XDG_RUNTIME_DIR": str(runtime),
           "WAYLAND_DISPLAY": display}
    # The probe runs as the person, without GTK_THEME: GSettings' defaults.
    command = ["runuser", "-u", entry.pw_name, "--", "env", "-i", *(f"{k}={v}" for k, v in env.items()),
               "python3", "-I", str(GTK_PROBE), "/tmp/gtk-probe.png"]
    result = run(*command, check=False)
    output = result.stdout + result.stderr
    assert result.returncode == 0, output
    shutil.copy("/tmp/gtk-probe.png", picture)
    probe = [line for line in output.splitlines() if line.startswith("PROBE ")]
    assert probe, output
    values = json.loads(probe[0][6:])
    assert values["theme"] == "mFruit", values
    for part in ("button", "switch", "check", "scale", "row"):
        assert values[part] == "#b94d00", (part, values)
    assert css_errors(output) == [], output


def test_the_file_manager_gets_the_shells_look(session):
    """With the packages' own files, and Debian's GTK and Adwaita icons:
    PCManFM's window, put together from its widgets' names, has the bar's
    grey, and pictures in its toolbar in the label's colour (New Folder's
    comes from the Adwaita icon theme)."""
    entry, runtime, display = session
    env = {"PATH": "/usr/bin:/bin", "HOME": entry.pw_dir, "XDG_RUNTIME_DIR": str(runtime),
           "WAYLAND_DISPLAY": display}
    result = run("runuser", "-u", entry.pw_name, "--", "env", "-i", *(f"{k}={v}" for k, v in env.items()),
                 "python3", "-I", str(FILE_MANAGER_PROBE), check=False)
    output = result.stdout + result.stderr
    assert result.returncode == 0, output
    assert css_errors(output) == [], output
    [probe] = [json.loads(line[6:]) for line in output.splitlines() if line.startswith("PROBE ")]
    window = probe["pcmanfm"]
    for part in ("menubar", "toolbar", "sidePane", "statusbar"):
        assert tuple(round(c * 255) for c in window[part][:3]) == TITLE_BAR, (part, window[part])
    for button in ("home", "newFolder"):
        assert "#141312" in window[button], (button, window[button])
    assert Path("/usr/lib/environment.d/60-mfruitos-desktop.conf").is_file()
    assert Path("/usr/share/mfruitos/xdg/pcmanfm/default/pcmanfm.conf").is_file()


def test_qt_apps_get_the_accent_through_gtk(session):
    entry, runtime, display = session
    env = {"PATH": "/usr/bin:/bin", "HOME": entry.pw_dir, "XDG_RUNTIME_DIR": str(runtime),
           "WAYLAND_DISPLAY": display, "QT_QPA_PLATFORM": "wayland", "QT_QPA_PLATFORMTHEME": "gtk3",
           "QT_QUICK_BACKEND": "software"}
    command = ["runuser", "-u", entry.pw_name, "--", "env", "-i", *(f"{k}={v}" for k, v in env.items()),
               "/usr/lib/qt6/bin/qml", str(PALETTE_PROBE)]
    result = run(*command, check=False)
    output = result.stdout + result.stderr
    assert result.returncode == 0, output
    assert '"highlight":"#b94d00"' in output, output
    assert '"highlightedText":"#ffffff"' in output, output


# The login screen in cage -----------------------------------------------------

@contextlib.contextmanager
def login_screen_on(screens, log_name):
    """greeter-session as greetd runs it: as _greetd, against a stand-in
    greetd's socket, on that many headless screens."""
    greeter = pwd.getpwnam("_greetd")
    runtime = Path(f"/run/user/{greeter.pw_uid}")
    runtime.mkdir(parents=True, exist_ok=True)
    os.chown(runtime, greeter.pw_uid, greeter.pw_gid)
    runtime.chmod(0o700)
    # Not in pytest's own folder, which only root may enter.
    sockets = Path(tempfile.mkdtemp(prefix="greetd-", dir="/run"))
    sockets.chmod(0o755)
    fake = FakeGreetd(sockets / "greetd.sock", {PERSON: "secret"})
    (sockets / "greetd.sock").chmod(0o777)
    # udev's stand-in: no keyboard is connected.
    no_keyboards = sockets / "keyboards"
    no_keyboards.mkdir(mode=0o755)
    OUT.mkdir(parents=True, exist_ok=True)
    log_path = OUT / log_name
    log = open(log_path, "w")
    process = as_user(greeter, runtime, ["/usr/libexec/mfruitos-greeter/greeter-session"],
                      {"GREETD_SOCK": str(sockets / "greetd.sock"), "MFRUIT_KEYBOARDS": str(no_keyboards), **HEADLESS,
                       "WLR_HEADLESS_OUTPUTS": str(screens)},
                      log)
    try:
        display = wait_for_socket(runtime, process, log_path)
        assert wait_for(lambda: run("pgrep", "-u", "_greetd", "-f", "mfruitos-greeter/Main.qml",
                                    check=False).returncode == 0), log_path.read_text()
        time.sleep(3)
        yield runtime, display, process, fake, log_path
    finally:
        stop(process)
        log.close()
        fake.close()
        shutil.rmtree(sockets)


def test_login_screen_is_in_the_middle_of_the_first_of_two_screens(person):
    """cage stretches the login screen's window over both, so the middle of the
    window is where they meet."""
    def orange(name):
        """The columns with the submit button's orange."""
        picture = OUT / f"login-two-{name}.png"
        run("env", f"XDG_RUNTIME_DIR={runtime}", f"WAYLAND_DISPLAY={display}", "grim", "-o", name, str(picture))
        width, _, rows = read_png(picture)
        return width, [x for row in rows[::2] for x, px in enumerate(row) if close_to(px, DARK_ACCENT, 12)], rows

    def randr(*arguments):
        return run("env", f"XDG_RUNTIME_DIR={runtime}", f"WAYLAND_DISPLAY={display}", "wlr-randr", *arguments).stdout

    def in_the_middle(name):
        width, columns, _ = orange(name)
        # The password field is 300 wide and in the middle, with its button at the
        # right end.
        return bool(columns) and width / 2 + 90 < min(columns) and max(columns) < width / 2 + 160

    with login_screen_on(2, "greeter-two.log") as (runtime, display, process, fake, log_path):
        places = dict(re.findall(r"^(HEADLESS-\d).*?Position: (\d+),0$", randr(), re.M | re.S))
        assert sorted(places.values(), key=int)[0] == "0" and len(places) == 2, places
        first, other = sorted(places, key=lambda name: int(places[name]))
        assert in_the_middle(first), log_path.read_text(errors="replace")[-2000:]
        _, columns, rows = orange(other)
        assert columns == [] and max(max(px) for row in rows[::8] for px in row[::8]) < 8, "the other is not black"
        # The first is unplugged: the login screen goes to the other.
        randr("--output", first, "--off")
        assert wait_for(lambda: in_the_middle(other), 10), log_path.read_text(errors="replace")[-2000:]

    # A port forced on with nothing plugged in says nothing of itself, as a
    # headless screen: with the first one taken for such a port, the login
    # screen is on the other.
    main = Path("/usr/share/mfruitos-greeter/Main.qml")
    original = main.read_text()
    assert original.count('startsWith("HDMI-")') == 1
    try:
        main.write_text(original.replace('startsWith("HDMI-")', f'startsWith("{first}")'))
        with login_screen_on(2, "greeter-empty-port.log") as (runtime, display, process, fake, log_path):
            assert in_the_middle(other), log_path.read_text(errors="replace")[-2000:]
            assert orange(first)[1] == []
    finally:
        main.write_text(original)


@pytest.fixture(scope="module")
def login_screen(person):
    with login_screen_on(1, "greeter.log") as screen:
        yield screen


def test_login_screen_shows_in_cage(login_screen):
    runtime, display, process, fake, log_path = login_screen
    assert process.poll() is None, log_path.read_text()
    width, height, rows = grim(runtime, display, OUT / "login.png")
    # Dark, with the accent of the dark scheme on the submit button.
    assert sum(rows[4][4]) < 3 * 60, rows[4][4]
    accent = sum(1 for row in rows[::2] for px in row[::2] if close_to(px, DARK_ACCENT, 12))
    assert accent > 20, accent
    # It has not asked greetd for anything: nobody has typed yet.
    assert fake.requests == []
    log = log_path.read_text(errors="replace")
    assert "is not installed" not in log and "is not a type" not in log, log


def test_login_screen_keyboard_logs_in(login_screen):
    """With no keyboard connected, a click on the password field brings up
    the login screen's own on-screen keyboard, and clicks on its keys log
    in: under cage, as the greeter's user, with a real pointer."""
    runtime, display, process, fake, log_path = login_screen
    width, height, _ = grim(runtime, display, OUT / "login.png")

    # Where ScreenKeyboard.qml puts its keys.
    gap = 6
    key_height = round(max(40, min(56, min(width, height) * 0.085)))
    key = min((width - 16 - 9 * gap) / 10, key_height * 1.6)
    row = 10 * key + 9 * gap
    wide = 1.5 * key + gap / 2
    left = (width - row) / 2
    top = height - (4 * key_height + 3 * gap + 24) + 12
    line = lambda number: top + number * (key_height + gap) + key_height / 2  # noqa: E731
    where = {}
    for number, (letters, start) in enumerate((("qwertyuiop", left), ("asdfghjkl", left + (key + gap) / 2),
                                               ("zxcvbnm", left + wide + gap))):
        for i, letter in enumerate(letters):
            where[letter] = (start + i * (key + gap) + key / 2, line(number))
    log_in = (left + row - wide, line(3))

    def shown():
        # The orange Log In key.
        _, _, rows = grim(runtime, display, OUT / "login-keyboard.png")
        x, y = round(log_in[0]), round(log_in[1])
        return count(rows, DARK_ACCENT, 12, x - round(wide) + 8, x + round(wide) - 8, y - 20, y + 20) > 3000

    assert not shown()
    # The field is 300 wide, in the middle, with the orange Log in button at
    # its right end.
    _, _, rows = grim(runtime, display, OUT / "login.png")
    button = [y for y, pixels in enumerate(rows) for px in pixels[width // 2 + 100:width // 2 + 160]
              if close_to(px, DARK_ACCENT, 12)]
    field_y = round(sum(button) / len(button))
    answers = lambda: [r["response"] for r in fake.requests if r["type"] == "post_auth_message_response"]  # noqa: E731
    # wlrctl's clicks do not arrive under cage: see VirtualMouse.
    with VirtualMouse(runtime / display, width, height) as mouse:
        mouse.click(width / 2 - 60, field_y)
        assert wait_for(shown, 5), log_path.read_text(errors="replace")[-3000:]
        for letter in "secret":
            mouse.click(*where[letter])
        mouse.click(*log_in)
        assert wait_for(answers, 10), (fake.requests, log_path.read_text(errors="replace")[-3000:])
    assert answers() == ["secret"]
    # It lets the login screen go, and never prints what is typed.
    assert wait_for(lambda: process.poll() is not None, 15)
    assert fake.requests[-1]["type"] == "start_session" and "secret" not in log_path.read_text(errors="replace")
