"""The mFruit OS desktop packages, installed with apt on Raspberry Pi OS Lite:
mfruitos-greeter, mfruitos-session, mfruitos-shell, mfruitos-desktop-theme
and mfruitos-theme, with labwc, cage, greetd and Qt from Raspberry Pi OS's
own sources.

tests/session/run.sh runs this in a container made from the official image,
as root, after tests/session/inside.sh has installed the packages. There is
no screen and no systemd there, so labwc and cage run on wlroots' headless
backend with the software renderer, Qt Quick draws in software, and the
tests start the shell themselves, as mfruit-shell.service would. Pictures go
to $MFRUITOS_TEST_OUT/session/.
"""

import gzip
import json
import os
import pwd
import re
import shutil
import subprocess
import time
from pathlib import Path

import pytest

from desktoptools import GTK_PROBE, PALETTE_PROBE, css_errors
from fake_greetd import FakeGreetd
from qmltools import close_to, read_png

REPO = Path(__file__).resolve().parent.parent
OUT = Path(os.environ.get("MFRUITOS_TEST_OUT", "/tmp/session-test")) / "session"
WINDOW_PROBE = REPO / "tests" / "qml" / "window-probe.qml"
PACKAGES = ["mfruitos-greeter", "mfruitos-session", "mfruitos-shell", "mfruitos-desktop-theme", "mfruitos-theme"]
PERSON = "mfruit-test"
# The colours of the MFruit tokens (light) that the pictures should show.
TITLE_BAR = (0xf5, 0xf4, 0xf2)       # secondaryBackground
WINDOW_PROBE_COLOUR = (0x3c, 0x4f, 0xa2)
DARK_ACCENT = (0xff, 0x9a, 0x3c)      # the greeter is dark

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
    for path in ("/usr/bin/mfruit-shell", "/usr/share/mfruitos-shell/Main.qml",
                 "/usr/share/mfruitos-shell/ShellWindow.qml", "/usr/lib/systemd/user/mfruit-shell.service"):
        assert path in files, path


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


@pytest.fixture(scope="module")
def session(person):
    """mfruitos-session, as greetd would start it, on a headless screen."""
    entry, runtime = person
    OUT.mkdir(parents=True, exist_ok=True)
    log_path = OUT / "labwc.log"
    log = open(log_path, "w")
    labwc = as_user(entry, runtime, ["mfruitos-session"], HEADLESS, log)
    try:
        display = wait_for_socket(runtime, labwc, log_path)
        yield entry, runtime, display
    finally:
        stop(labwc)
        log.close()


@pytest.fixture(scope="module")
def shell(session):
    """mfruit-shell, as its service would run it, logging its Wayland
    requests."""
    entry, runtime, display = session
    log_path = OUT / "shell.log"
    log = open(log_path, "w")
    process = as_user(entry, runtime, ["mfruit-shell"],
                      {"WAYLAND_DISPLAY": display, "WAYLAND_DEBUG": "1", "QT_QUICK_BACKEND": "software"}, log)
    try:
        assert wait_for(lambda: "background on" in log_path.read_text(errors="replace")), log_path.read_text()
        time.sleep(1)
        yield process, log_path
    finally:
        stop(process)
        log.close()


LAYER_SURFACE = re.compile(r'zwlr_layer_shell_v1[@#]\d+\.get_layer_surface\(new id zwlr_layer_surface_v1[@#]\d+, '
                           r'wl_surface[@#]\d+, (?:wl_output[@#]\d+|nil), (\d+), "([^"]*)"\)')


def test_labwc_reads_the_mfruit_configuration(session):
    log = (OUT / "labwc.log").read_text(errors="replace")
    complaints = [line for line in log.splitlines()
                  if re.search(r"(rc\.xml|menu\.xml|themerc|labwc/environment)", line)
                  and re.search(r"error|invalid|unknown|cannot|failed", line, re.I)]
    assert complaints == [], log


def test_shell_is_a_layer_surface_on_the_background(shell):
    process, log_path = shell
    log = log_path.read_text(errors="replace")
    surfaces = LAYER_SURFACE.findall(log)
    # One background on the one headless screen, on layer 0, background.
    assert surfaces == [("0", "mfruit-shell-background")], log[-4000:]
    # Never an app window: it would sit among apps and in Alt+Tab.
    assert "get_toplevel" not in log
    assert "mfruit-shell: background on HEADLESS-1" in log
    assert process.poll() is None, "the shell has quit"


def test_shell_draws_the_desktop(session, shell):
    _, runtime, display = session
    width, height, rows = grim(runtime, display, OUT / "shell.png")
    # The background's top is the light secondary background.
    assert close_to(rows[4][4], TITLE_BAR, 8), rows[4][4]
    assert close_to(rows[4][width - 5], TITLE_BAR, 8), rows[4][width - 5]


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


def test_apps_open_maximised_with_a_title_bar(app):
    _, log_path = app
    log = log_path.read_text(errors="replace")
    [(out_w, out_h)] = {(int(w), int(h)) for w, h in re.findall(r"wl_output[@#]\d+\.mode\(\d+, (\d+), (\d+), \d+\)", log)}
    sizes = [(int(w), int(h)) for w, h in re.findall(r"xdg_toplevel[@#]\d+\.configure\((\d+), (\d+),", log)]
    width, height = [s for s in sizes if s != (0, 0)][-1]
    # As wide as the screen, as tall as the screen less labwc's title bar,
    # though the app asked for 480 by 320.
    assert out_w - 4 <= width <= out_w, (sizes, out_w)
    assert out_h - 80 < height < out_h, (sizes, out_h)
    # labwc draws the title bar (server-side decorations).
    assert re.search(r"zxdg_toplevel_decoration_v1[@#]\d+\.configure\(2\)", log), log[-4000:]


def test_app_window_has_the_mfruit_title_bar(session, app):
    _, runtime, display = session
    width, height, rows = grim(runtime, display, OUT / "app.png")
    # The title bar along the top, in the theme's colour, then the app.
    assert close_to(rows[6][width // 5], TITLE_BAR, 8), rows[6][width // 5]
    assert close_to(rows[height // 2][width // 2], WINDOW_PROBE_COLOUR, 8), rows[height // 2][width // 2]
    assert close_to(rows[height - 3][3], WINDOW_PROBE_COLOUR, 8), rows[height - 3][3]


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
