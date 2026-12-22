"""The mFruit OS desktop packages, installed with apt on Raspberry Pi OS Lite:
mfruitos-greeter, mfruitos-session, mfruitos-shell, mfruitos-desktop-theme
and mfruitos-theme, with labwc, cage, greetd and Qt from Raspberry Pi OS's
own sources.

tests/session/run.sh runs this in a container made from the official image,
as root, after tests/session/inside.sh has installed the packages. There is
no screen and no systemd there, so labwc and cage run on wlroots' headless
backend with the software renderer, Qt Quick draws in software, and the
tests start the shell themselves, as mfruit-shell.service would, and a D-Bus
session bus for the person, as dbus-user-session would. What the
status bar shows comes from stand-ins (tests/statusmocks.py: NetworkManager,
UPower and BlueZ on a bus of their own, and a hardware monitor) and a
PulseAudio with a silent output. Pictures go to $MFRUITOS_TEST_OUT/session/.
"""

import gzip
import json
import os
import pwd
import re
import shutil
import signal
import subprocess
import time
from pathlib import Path

import pytest

from desktoptools import GTK_PROBE, PALETTE_PROBE, css_errors
from fake_greetd import FakeGreetd
from qmltools import close_to, read_png
from statusmocks import StatusMocks

REPO = Path(__file__).resolve().parent.parent
OUT = Path(os.environ.get("MFRUITOS_TEST_OUT", "/tmp/session-test")) / "session"
WINDOW_PROBE = REPO / "tests" / "qml" / "window-probe.qml"
PACKAGES = ["mfruitos-greeter", "mfruitos-session", "mfruitos-shell", "mfruitos-desktop-theme", "mfruitos-theme"]
PERSON = "mfruit-test"
# The colours of the MFruit tokens (light) that the pictures should show.
TITLE_BAR = (0xf5, 0xf4, 0xf2)       # secondaryBackground; the thin material's plain colour too
WINDOW_PROBE_COLOUR = (0x3c, 0x4f, 0xa2)
DARK_ACCENT = (0xff, 0x9a, 0x3c)      # the greeter is dark
ORANGE = (0xf0, 0x8a, 0x24)           # the low-voltage bolt
RED = (0xe5, 0x37, 0x2c)              # a low battery
GRAY = (0x8a, 0x87, 0x82)             # an app icon with no picture
# The status bar's stand-in system bus and hardware monitor; the shell's user
# reaches them here.
STATUS_DIR = Path("/tmp/mfruit-status")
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
SEARCH_LOG = re.compile(r'search: "([^"]*)" -> (\d+) apps in ([\d.]+) ms')

pytestmark = [
    pytest.mark.skipif(os.environ.get("MFRUITOS_SESSION_TEST") != "1",
                       reason="needs the packages installed: run tests/session/run.sh"),
    pytest.mark.skipif(os.environ.get("MFRUITOS_SESSION_TEST") == "1" and os.geteuid() != 0,
                       reason="makes a user: needs root"),
]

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


def test_session_files():
    files = files_of("mfruitos-session")
    for path in ("/usr/bin/mfruitos-session", "/usr/share/wayland-sessions/mfruitos.desktop",
                 "/usr/lib/systemd/user/mfruitos-session.target", "/usr/share/man/man1/mfruitos-session.1.gz",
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
                   for name in ("Main", "ShellWindow", "Background", "Wallpaper", "StatusBar", "Dock", "HomeScreen",
                                "HomeCell", "FolderIcon", "FolderView", "Search", "SearchPanel")),
                 f"{module}/qmldir", f"{module}/libmfruitshell.so", f"{module}/mfruitshell.qmltypes"):
        assert path in files, path
    # The dock's settings are a conffile: a change to them survives an
    # upgrade.
    conffiles = Path("/var/lib/dpkg/info/mfruitos-shell.conffiles").read_text().split()
    assert "/etc/xdg/mfruitos/shell.conf" in conffiles
    assert "/etc/xdg/mfruitos/home.json" in conffiles


def test_greeter_files_and_greetd():
    files = files_of("mfruitos-greeter")
    for path in ("/usr/bin/mfruitos-greeter", "/usr/share/mfruitos-greeter/Main.qml",
                 "/usr/libexec/mfruitos-greeter/greeter-session", "/usr/libexec/mfruitos-greeter/boot-to-desktop",
                 "/etc/greetd/mfruitos.toml", "/usr/lib/systemd/system/greetd.service.d/mfruitos-greeter.conf",
                 "/usr/lib/systemd/system/mfruitos-boot-to-desktop.service",
                 "/usr/lib/aarch64-linux-gnu/qt6/qml/MFruit/Greeter/qmldir"):
        assert path in files, path
    # The drop-in runs the greetd that greetd's package installs, with our file.
    dropin = Path("/usr/lib/systemd/system/greetd.service.d/mfruitos-greeter.conf").read_text()
    [command] = [line.split("=", 1)[1] for line in dropin.splitlines() if line.startswith("ExecStart=/")]
    program, option, config = command.split()
    assert os.access(program, os.X_OK) and option == "--config" and Path(config).is_file()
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
    system = run("systemd-analyze", "verify", "--man=no",
                 "/usr/lib/systemd/system/mfruitos-boot-to-desktop.service", check=False)
    assert system.returncode == 0, system.stdout + system.stderr


def test_user_units_load(person):
    entry, runtime = person
    user = run("runuser", "-u", entry.pw_name, "--", "env", f"XDG_RUNTIME_DIR={runtime}", f"HOME={entry.pw_dir}",
               "systemd-analyze", "--user", "verify", "--man=no", "/usr/lib/systemd/user/mfruitos-session.target",
               "/usr/lib/systemd/user/mfruit-shell.service", check=False)
    assert user.returncode == 0, user.stdout + user.stderr


def test_gtk_defaults_come_from_gsettings():
    env = dict(os.environ, GSETTINGS_BACKEND="memory")
    get = lambda schema, key: run("gsettings", "get", schema, key, env=env).stdout.strip()  # noqa: E731
    assert get("org.gnome.desktop.interface", "gtk-theme") == "'mFruit'"
    assert get("org.gnome.desktop.interface", "icon-theme") == "'mFruit'"
    assert get("org.gnome.desktop.interface", "cursor-theme") == "'Adwaita'"
    assert get("org.gnome.desktop.interface", "font-name") == "'Inter 11'"


def test_inter_is_the_sans_serif_font():
    assert run("fc-match", "sans-serif").stdout.split(":")[1].strip().startswith('"Inter"')


def test_labwc_knows_every_theme_key():
    manual = Path("/usr/share/man/man5/labwc-theme.5.gz")
    if not manual.exists():
        pytest.skip("labwc-theme(5) is not installed")
    text = gzip.decompress(manual.read_bytes()).decode().replace("\\-", "-").replace("\\&", "")
    for theme in ("mFruit", "mFruit-Dark"):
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


@pytest.fixture(scope="module")
def session(person, session_bus):
    """mfruitos-session, as greetd would start it, on a headless screen."""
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
    on, and the sound at 40%."""
    entry, runtime = person
    OUT.mkdir(parents=True, exist_ok=True)
    shutil.rmtree(STATUS_DIR, ignore_errors=True)
    STATUS_DIR.mkdir(mode=0o755)
    mocks = StatusMocks(STATUS_DIR)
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
        yield mocks
    finally:
        stop(sound)
        log.close()
        mocks.stop()
        for path in STATUS_DIR.glob("*.log"):
            shutil.copy(path, OUT / f"status-{path.name}")


def start_shell(entry, runtime, display, status, log_path):
    """mfruit-shell, as its service would run it, with the stand-ins, its
    debug messages, and its Wayland requests in the log."""
    log = open(log_path, "w")
    process = as_user(entry, runtime, ["mfruit-shell"],
                      {"WAYLAND_DISPLAY": display, "WAYLAND_DEBUG": "1", "QT_QUICK_BACKEND": "software",
                       "QT_LOGGING_RULES": "mfruit.shell.*.debug=true", **status.environment(),
                       **session_bus_environment(runtime)}, log)
    text = lambda: log_path.read_text(errors="replace")  # noqa: E731
    assert wait_for(lambda: all(f"{part} on" in text() for part in ("background", "status bar", "dock",
                                                                     "home screen"))), text()
    time.sleep(1)
    return process, log


def shell_pid(entry):
    """The shell's own process: as_user's runuser is its parent."""
    found = run("pgrep", "-u", entry.pw_name, "-f", "mfruitos-shell/Main.qml", check=False).stdout.split()
    assert len(found) == 1, found
    return int(found[0])


@pytest.fixture(scope="module")
def shell(session, status):
    """mfruit-shell, with the session probe pinned in the dock."""
    entry, runtime, display = session
    home = Path(entry.pw_dir)
    for path, text in ((home / ".local/share/applications/mfruit-session-probe.desktop", PROBE_DESKTOP),
                       (home / ".local/share/applications/mfruit-marker.desktop", MARKER_DESKTOP),
                       # An app that is not installed is left out.
                       (home / ".config/mfruitos/shell.conf",
                        "[Dock]\npinned=mfruit-session-probe.desktop, not-installed.desktop\n")):
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_text(text)
        for part in (path, *path.relative_to(home).parents):
            os.chown(home / part, entry.pw_uid, entry.pw_gid)
    log_path = OUT / "shell.log"
    process, log = start_shell(entry, runtime, display, status, log_path)
    try:
        yield process, log_path
    finally:
        stop(process)
        log.close()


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


def check_surfaces(log):
    # The background on layer 0 (background) and the status bar and the dock
    # on layer 2 (top), over maximised apps; on the one headless screen.
    assert sorted(LAYER_SURFACE.findall(log)) == [("0", "mfruit-shell-background"), ("2", "mfruit-shell-dock"),
                                                  ("2", "mfruit-shell-status-bar")], log[-4000:]
    # Never an app window: it would sit among apps and in Alt+Tab.
    assert "get_toplevel" not in log
    for part in ("background", "status bar", "dock", "home screen"):
        assert f"mfruit-shell: {part} on HEADLESS-1" in log, part
    # It is on the session bus, for the Super key.
    assert "search: on the session bus as \"org.mfruitos.Shell\"" in log, log[-4000:]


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
    # spans the top and the dock sits in the middle of the bottom, each
    # keeping apps clear of it; none takes the keyboard.
    assert layer_requests(log, "set_anchor") == {"mfruit-shell-background": 15, "mfruit-shell-status-bar": 13,
                                                 "mfruit-shell-dock": 2}
    reserved = layer_requests(log, "set_exclusive_zone")
    assert reserved["mfruit-shell-background"] == -1, reserved
    assert 24 <= reserved["mfruit-shell-status-bar"] <= 48, reserved
    assert 40 <= reserved["mfruit-shell-dock"] <= 80, reserved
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
    reserved = zones(log_path)
    bar, dock = reserved["mfruit-shell-status-bar"], reserved["mfruit-shell-dock"]
    # The status bar: the thin material's plain colour (Qt Quick's software
    # renderer does not blur) with the time on the left, and on the right the
    # orange low-voltage bolt and the red of a low battery.
    assert close_to(rows[4][4], TITLE_BAR, 8), rows[4][4]
    assert close_to(rows[4][width - 5], TITLE_BAR, 8), rows[4][width - 5]
    assert count(rows, (0x14, 0x13, 0x12), 60, 0, width // 4, 0, bar) > 20
    assert count(rows, ORANGE, 24, width * 3 // 4, width, 0, bar) > 5
    assert count(rows, RED, 24, width * 3 // 4, width, 0, bar) > 5
    # The dock, in the middle of the bottom: the material, and the probe's
    # icon, grey for want of a picture. Beside it, the wallpaper.
    assert close_to(rows[height - dock + 3][width // 2], TITLE_BAR, 12), rows[height - dock + 3][width // 2]
    assert count(rows, GRAY, 30, width // 2 - dock, width // 2 + dock, height - dock, height) > 100
    beside = rows[height - dock // 2][width // 2 - 3 * dock]
    assert not close_to(beside, TITLE_BAR, 12) and not close_to(beside, GRAY, 30), beside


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
    # Marker Pen's icon, grey for want of a picture, among the wallpaper
    # between the status bar and the dock.
    width, height, rows = grim(runtime, display, OUT / "home.png")
    reserved = zones(log_path)
    bar, dock = reserved["mfruit-shell-status-bar"], reserved["mfruit-shell-dock"]
    assert count(rows, GRAY, 30, 0, width, bar, height - dock) > 400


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
    """The screen's size, and the sizes labwc gave the app's window."""
    [screen] = {(int(w), int(h)) for w, h in re.findall(r"wl_output[@#]\d+\.mode\(\d+, (\d+), (\d+), \d+\)", log)}
    sizes = [(int(w), int(h)) for w, h in re.findall(r"xdg_toplevel[@#]\d+\.configure\((\d+), (\d+),", log)]
    return screen, [size for size in sizes if size != (0, 0)]


def clear_of_the_shell(log, reserved):
    """Whether the app's last size is the screen's less the status bar's,
    the dock's and labwc's title bar's."""
    (out_w, out_h), sizes = app_sizes(log)
    width, height = sizes[-1]
    free = out_h - reserved["mfruit-shell-status-bar"] - reserved["mfruit-shell-dock"]
    return out_w - 4 <= width <= out_w and free - 80 < height < free


def test_apps_open_maximised_with_a_title_bar(shell, app):
    _, log_path = app
    log = log_path.read_text(errors="replace")
    # As wide as the screen, and as tall as what the status bar and the dock
    # leave less labwc's title bar, though the app asked for 480 by 320.
    assert clear_of_the_shell(log, zones(shell[1])), (app_sizes(log), zones(shell[1]))
    # labwc draws the title bar (server-side decorations).
    assert re.search(r"zxdg_toplevel_decoration_v1[@#]\d+\.configure\(2\)", log), log[-4000:]


def test_app_window_has_the_mfruit_title_bar(session, shell, app):
    _, runtime, display = session
    width, height, rows = grim(runtime, display, OUT / "app.png")
    reserved = zones(shell[1])
    bar, dock = reserved["mfruit-shell-status-bar"], reserved["mfruit-shell-dock"]
    # The title bar under the status bar, in the theme's colour, then the app
    # down to the dock's space, and the wallpaper beside the dock.
    assert close_to(rows[bar + 6][width // 5], TITLE_BAR, 8), rows[bar + 6][width // 5]
    assert close_to(rows[height // 2][width // 2], WINDOW_PROBE_COLOUR, 8), rows[height // 2][width // 2]
    assert close_to(rows[height - dock - 3][3], WINDOW_PROBE_COLOUR, 8), rows[height - dock - 3][3]
    assert not close_to(rows[height - 3][3], WINDOW_PROBE_COLOUR, 40), rows[height - 3][3]
    # The status bar is still drawn over the top.
    assert count(rows, ORANGE, 24, width * 3 // 4, width, 0, bar) > 5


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
    # The result's icon, grey for want of a picture, in the card in the
    # middle of the screen.
    assert count(rows, GRAY, 30, width // 4, width * 3 // 4, height // 6, height * 2 // 3) > 100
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
        # It finds the app's window, and shows what the services say now.
        assert wait_for(lambda: "dock: mfruit-session-probe.desktop [pinned running 1 window(s)"
                        in log_path.read_text(errors="replace"), 10), log_path.read_text(errors="replace")[-4000:]
        for line in ("network: wifi strength 20 name mFruitNet", "volume: 40% muted",
                     "power: battery 50 not charging warning level 1 voltage ok"):
            assert line in log_path.read_text(errors="replace"), line
        # The app ran on, and is clear of the status bar and the dock again.
        assert app_process.poll() is None, app_log.read_text()[-4000:]
        assert wait_for(lambda: clear_of_the_shell(app_log.read_text(errors="replace"), zones(log_path)), 10), \
            app_sizes(app_log.read_text(errors="replace"))
        grim(runtime, display, OUT / "shell-again.png")
    finally:
        stop(process)
        log.close()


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

@pytest.fixture(scope="module")
def login_screen(person, tmp_path_factory):
    """greeter-session as greetd runs it: as _greetd, against a stand-in
    greetd's socket, on a headless screen."""
    greeter = pwd.getpwnam("_greetd")
    runtime = Path(f"/run/user/{greeter.pw_uid}")
    runtime.mkdir(parents=True, exist_ok=True)
    os.chown(runtime, greeter.pw_uid, greeter.pw_gid)
    runtime.chmod(0o700)
    sockets = tmp_path_factory.mktemp("greetd")
    sockets.chmod(0o755)
    fake = FakeGreetd(sockets / "greetd.sock", {PERSON: "secret"})
    (sockets / "greetd.sock").chmod(0o777)
    OUT.mkdir(parents=True, exist_ok=True)
    log_path = OUT / "greeter.log"
    log = open(log_path, "w")
    process = as_user(greeter, runtime, ["/usr/libexec/mfruitos-greeter/greeter-session"],
                      {"GREETD_SOCK": str(sockets / "greetd.sock"), **HEADLESS}, log)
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
