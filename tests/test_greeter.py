"""mfruitos-greeter: the login screen, its greetd client, and the files that
make greetd show it.

The QML tests drive the login screen (tests/qml/greeter-probe.qml) against a
stand-in greetd (fake_greetd.py) with Qt's qml tool. They need the module
MFruit.Greeter: built from desktop/greeter, with its directory in
$MFRUITOS_GREETER_IMPORT (the build's qml/ folder), or installed by the
package. Without it, or without the qml tool, they are skipped. `make
pkgtest` runs them against the installed package.
"""

import os
import pty
import socket
import subprocess
import tomllib
from pathlib import Path

import pytest

from fake_greetd import FakeGreetd
from qmltools import THEMES, qml_runtime, run_qml, tagged, warnings

REPO = Path(__file__).resolve().parent.parent
GREETER = REPO / "desktop" / "greeter"
PROBE = REPO / "tests" / "qml" / "greeter-probe.qml"
INSTALLED = Path("/usr/lib/aarch64-linux-gnu/qt6/qml/MFruit/Greeter/qmldir")

# Home, clear the screen and what scrolled off it, hide the cursor.
CLEAR = "\033[H\033[2J\033[3J\033[?25l"

PASSWD = """\
root:x:0:0:root:/root:/bin/bash
daemon:x:1:1:daemon:/usr/sbin:/usr/sbin/nologin
alice:x:1000:1000:Alice Liddell,,,:/home/alice:/bin/bash
bob:x:1001:1001::/home/bob:/bin/bash
carol:x:1002:1002:Carol:/home/carol:/usr/sbin/nologin
dave:x:1003:1003:Dave Bowman:/home/dave:/bin/false
_greetd:x:998:998::/var/lib/greetd:/usr/sbin/nologin
nobody:x:65534:65534:nobody:/nonexistent:/usr/sbin/nologin
"""


def module_imports():
    """-I options for the qml tool: the source MFruit and the built
    MFruit.Greeter, or none for the installed ones."""
    built = os.environ.get("MFRUITOS_GREETER_IMPORT")
    if built:
        return ["-I", str(THEMES), "-I", built]
    if INSTALLED.exists():
        return []
    return None


@pytest.fixture
def qml():
    tool = qml_runtime()
    if tool is None or module_imports() is None:
        pytest.skip("needs Qt's qml tool and MFruit.Greeter ($MFRUITOS_GREETER_IMPORT or the package)")
    return tool


@pytest.fixture
def world(tmp_path):
    passwd = tmp_path / "passwd"
    passwd.write_text(PASSWD)
    defs = tmp_path / "login.defs"
    defs.write_text("UID_MIN                  1000\nUID_MAX                 60000\n")
    home = tmp_path / "home"
    home.mkdir()
    return tmp_path, passwd, defs, home


def probe(qml, world, scenario, users=None, notes=None, passwd=None, socket_name="greetd.sock", keyboards=1):
    tmp, default_passwd, defs, home = world
    # The stand-in for udev: a file for each keyboard connected.
    folder = tmp / "keyboards"
    folder.mkdir()
    for number in range(keyboards):
        (folder / str(number)).touch()
    socket = tmp / socket_name
    fake = None
    if users is not None:
        fake = FakeGreetd(socket, users, notes)
    env = dict(os.environ, HOME=str(home), XDG_CONFIG_HOME=str(home / ".config"),
               MFRUIT_KEYBOARDS=str(folder))
    try:
        output = run_qml([qml, *module_imports(), str(PROBE), "--", scenario, str(socket),
                          str(passwd or default_passwd), str(defs)], env=env, timeout=60)
    finally:
        if fake:
            fake.close()
    assert warnings(output) == [], output
    [result] = tagged(output, "PROBE")
    assert "timedOut" not in result, result
    return result, (fake.requests if fake else []), home


def test_lists_people_and_logs_in_after_a_wrong_password(qml, world):
    result, requests, home = probe(qml, world, "login", users={"alice": "secret", "bob": "hunter2"})
    # People only: UIDs 1000 to 60000 with a login shell, sorted by name.
    assert result["users"] == [
        {"name": "alice", "realName": "Alice Liddell", "initials": "AL"},
        {"name": "bob", "realName": "bob", "initials": "B"},
    ]
    assert result["currentUser"] == 0
    # The wrong password: the attempt is cancelled, the field emptied, a message.
    assert result["afterWrong"]["errorText"] == "Incorrect password. Try again."
    assert result["afterWrong"]["field"] == ""
    assert [r["type"] for r in requests] == [
        "create_session", "post_auth_message_response", "cancel_session",
        "create_session", "post_auth_message_response", "start_session",
    ]
    assert requests[0]["username"] == "alice" and requests[3]["username"] == "alice"
    assert requests[1]["response"] == "nope" and requests[4]["response"] == "secret"
    start = requests[5]
    assert start["cmd"] == ["mfruitos-session"]
    assert "XDG_SESSION_TYPE=wayland" in start["env"]
    assert "XDG_SESSION_DESKTOP=mfruitos" in start["env"]
    # Started, and alice is remembered for next time.
    assert result["state"] == 4  # GreetdClient.Started
    # Until the greeter quits, an indicator turns where the field was.
    assert result["welcome"] == {"welcoming": True, "running": True, "fieldFaded": True, "powerEnabled": False}
    # It turns for welcomeTime at least, though greetd was ready at once; then
    # the screen fades to black (200 ms), and only then may the greeter quit.
    leave = result["leave"]
    assert leave["welcomeTime"] == 800
    assert leave["opacity"] == 0
    assert leave["welcomeTime"] + 100 <= leave["turned"] < 4000, leave
    assert 0 < leave["afterStarted"] <= leave["turned"], leave
    assert "lastUser=alice" in (home / ".config" / "mfruitos-greeter.conf").read_text()


def test_chooses_the_last_person_first(qml, world):
    _, _, _, home = world
    (home / ".config").mkdir()
    (home / ".config" / "mfruitos-greeter.conf").write_text("[General]\nlastUser=bob\n")
    result, requests, _ = probe(qml, world, "remember", users={})
    assert result == {"currentUser": 1, "userName": "bob"}
    assert requests == []


def test_shows_what_pam_says_before_the_password(qml, world):
    note = "Your password will expire in 3 days."
    result, requests, _ = probe(qml, world, "note", users={"alice": "secret"}, notes={"alice": note})
    assert result["message"] == note
    # An informative message is answered without a response.
    assert requests[1] == {"type": "post_auth_message_response"}
    assert requests[2]["response"] == "secret"
    assert requests[-1]["type"] == "start_session"


def test_asks_for_the_name_when_nobody_is_listed(qml, world):
    tmp, _, _, _ = world
    empty = tmp / "passwd-empty"
    empty.write_text("root:x:0:0:root:/root:/bin/bash\n")
    result, requests, _ = probe(qml, world, "nobody", users={"alice": "secret"}, passwd=empty)
    assert result == {"nameFieldVisible": True, "userName": "alice"}
    assert requests[0] == {"type": "create_session", "username": "alice"}


def test_says_so_when_greetd_cannot_be_reached(qml, world):
    result, _, _ = probe(qml, world, "unreachable", socket_name="missing.sock")
    assert result["message"].startswith("Cannot reach the login service")
    assert result["busy"] is False


# The files around the greeter.

def test_the_field_opens_the_keyboard_with_none_connected(qml, world):
    result, requests, _ = probe(qml, world, "none-connected", users={"alice": "secret"}, keyboards=0)
    # Not before the field is pressed. It covers the buttons in the corners,
    # and typing on it goes on in the field.
    assert result["start"] == {"shown": False, "button": True, "power": True, "focus": True}
    assert result["pressed"] == {"shown": True, "button": False, "power": False, "focus": True}
    # Any password a US keyboard types: every printable character but the
    # space, which has its own key.
    assert result["keys"] == "".join(sorted(set(map(chr, range(0x21, 0x7f))))), result["keys"]
    assert result["afterWrong"]["shown"]
    assert result["typed"] == "sEcREt1# a"
    assert result["error"] == ""


def test_only_the_button_opens_the_keyboard_with_one_connected(qml, world):
    result, _, _ = probe(qml, world, "connected", users={})
    assert not result["pressed"]["shown"]
    assert result["button"] == {"shown": True, "button": False, "power": False, "focus": True}
    assert result["hidden"] == {"shown": False, "button": True, "power": True, "focus": True}


def test_nothing_overlaps_on_a_small_screen(qml, world):
    """Raspberry Pi's 7-inch touch screen, with two people to choose from."""
    result, _, _ = probe(qml, world, "small", users={}, keyboards=0)
    for when, order in (("rest", ["clock", "userRow", "avatar", "userName", "passwordField"]),
                        ("typing", ["userRow", "userName", "passwordField", "keyboard"])):
        places = result[when]
        assert list(places) == order, (when, places)
        edges = [edge for name in order for edge in places[name]]
        assert edges == sorted(edges) and edges[0] >= 0 and edges[-1] <= 480, (when, places)


def test_the_keyboard_logs_in(qml, world):
    empty = world[0] / "nobody"
    empty.write_text("root:x:0:0:root:/root:/bin/bash\n")
    result, requests, _ = probe(qml, world, "keyboard-name", users={"alice": "secret"}, passwd=empty, keyboards=0)
    assert result["name"] == "alice" and result["onPassword"] and result["password"] == "secret"
    assert requests[0]["username"] == "alice" and requests[1]["response"] == "secret"
    # It fades with the rest while the session starts.
    assert result["shownStill"]


def test_greetd_runs_the_greeter_as_its_own_user():
    config = tomllib.loads((GREETER / "greetd" / "mfruitos.toml").read_text())
    assert config["default_session"] == {
        "command": "/usr/libexec/mfruitos-greeter/greeter-session",
        "user": "_greetd",
    }
    # VT 1, the boot splash's, in place of the text login on tty1.
    assert config["terminal"]["vt"] == 1
    dropin = (GREETER / "greetd" / "greetd.service.d" / "mfruitos-greeter.conf").read_text()
    assert "[Service]\nExecStart=\nExecStart=/usr/libexec/mfruitos-greeter/start-greetd\n" in dropin
    assert "[Unit]\nConflicts=getty@tty1.service\nAfter=getty@tty1.service\n" in dropin


LOGINS = """\
root:x:0:0:root:/root:/bin/bash
_greetd:x:990:990::/var/lib/greetd:/usr/sbin/nologin
ann:x:1000:1000:Ann,,,:/home/ann:/bin/bash
guest:x:1002:1002::/home/guest:/usr/sbin/nologin
"""


def start_greetd(tmp_path, autologin=None, config=None, writable=True):
    """The configuration start-greetd starts greetd with, and its path:
    greetd is a stand-in that says how it was called. autologin is what
    raspi-config's drop-in for tty1 holds, or None for no file."""
    ours = tmp_path / "mfruitos.toml"
    ours.write_text((GREETER / "greetd" / "mfruitos.toml").read_text() if config is None else config)
    dropin = tmp_path / "autologin.conf"
    dropin.unlink(missing_ok=True)
    if autologin is not None:
        dropin.write_text(autologin)
    passwd = tmp_path / "passwd"
    passwd.write_text(LOGINS)
    getent = tmp_path / "bin" / "getent"
    getent.parent.mkdir(exist_ok=True)
    getent.write_text(f'#!/bin/sh\n[ "$1" = passwd ] || exit 9\ngrep "^$2:" {passwd} || exit 2\n')
    greetd = tmp_path / "bin" / "greetd"
    greetd.write_text('#!/bin/sh\necho "$@"\n')
    for program in (getent, greetd):
        program.chmod(0o755)
    run = tmp_path / "run" if writable else tmp_path / "passwd" / "run"
    env = {"PATH": f"{getent.parent}:/usr/bin:/bin", "MFRUITOS_GREETD": str(greetd),
           "MFRUITOS_GREETD_CONFIG": str(ours), "MFRUITOS_AUTOLOGIN": str(dropin), "MFRUITOS_GREETD_RUN": str(run)}
    result = subprocess.run(["sh", str(GREETER / "start-greetd")], env=env, capture_output=True, text=True,
                            check=True)
    option, path = result.stdout.split()
    assert option == "--config"
    return Path(path), tomllib.loads(Path(path).read_text())


def autologin_for(user):
    """raspi-config's drop-in, as its do_autologin writes it."""
    return f"[Service]\nExecStart=\nExecStart=-/sbin/agetty --autologin {user} --noclear %I $TERM\n"


def test_greetd_shows_the_login_screen_unless_someone_logs_in_automatically(tmp_path):
    path, config = start_greetd(tmp_path)
    assert path == tmp_path / "mfruitos.toml" and "initial_session" not in config

    # Chosen with raspi-config or in Settings: greetd logs them in once per
    # boot; logging out shows the login screen.
    path, config = start_greetd(tmp_path, autologin_for("ann"))
    assert path != tmp_path / "mfruitos.toml"
    assert config["initial_session"] == {"command": "mfruitos-session", "user": "ann"}
    assert config["default_session"] == {"command": "/usr/libexec/mfruitos-greeter/greeter-session",
                                         "user": "_greetd"}
    assert config["terminal"]["vt"] == 1
    # Only root reads and changes it, as the file it comes from.
    assert (path.stat().st_mode & 0o022) == 0

    # Turned off again: what an earlier start wrote is not used.
    path, config = start_greetd(tmp_path, "[Service]\nExecStart=\nExecStart=-/sbin/agetty --noclear %I $TERM\n")
    assert path == tmp_path / "mfruitos.toml"


def test_automatic_login_is_only_for_someone_who_can_log_in(tmp_path):
    # Gone, root, a system account, without a shell, not a name at all.
    for user in ("zed", "root", "_greetd", "guest", "", "-a", 'ann"', "ann.*", "a\\n"):
        path, config = start_greetd(tmp_path, autologin_for(user))
        assert path == tmp_path / "mfruitos.toml" and "initial_session" not in config, user
    # A line that is commented out, or taken back.
    for text in ("[Service]\n#ExecStart=-/sbin/agetty --autologin ann %I\n",
                 autologin_for("ann") + "ExecStart=\nExecStart=-/sbin/agetty --noclear %I $TERM\n"):
        assert start_greetd(tmp_path, text)[0] == tmp_path / "mfruitos.toml", text


def test_greetd_starts_whatever_happens(tmp_path):
    # A configuration that has an automatic login of its own is left as it is.
    own = '[terminal]\nvt = 1\n[default_session]\ncommand = "x"\n[initial_session]\ncommand = "y"\nuser = "z"\n'
    path, config = start_greetd(tmp_path, autologin_for("ann"), config=own)
    assert path == tmp_path / "mfruitos.toml" and config["initial_session"]["user"] == "z"
    # /run cannot be written: the login screen.
    assert start_greetd(tmp_path, autologin_for("ann"), writable=False)[0] == tmp_path / "mfruitos.toml"


def plymouth_quit(tmp_path, jobs, config="[terminal]\nvt = 1\n"):
    """What plymouth-quit runs, with a stand-in systemctl whose job list is
    jobs and a stand-in plymouth that says how it was called. greetd's
    configuration is config, and tmp_path/dev/tty1 stands for VT 1."""
    bin_dir = tmp_path / "bin"
    bin_dir.mkdir(exist_ok=True)
    systemctl = bin_dir / "systemctl"
    systemctl.write_text(f"#!/bin/sh\n[ \"$*\" = \"list-jobs --no-legend greetd.service\" ] || exit 9\n"
                         f"printf '%s' '{jobs}'\n")
    plymouth = bin_dir / "plymouth"
    plymouth.write_text('#!/bin/sh\necho "plymouth $*"\n')
    for program in (systemctl, plymouth):
        program.chmod(0o755)
    (tmp_path / "mfruitos.toml").write_text(config)
    dev = tmp_path / "dev"
    dev.mkdir(exist_ok=True)
    (dev / "tty1").write_text("")
    env = {"PATH": "/usr/bin:/bin", "MFRUITOS_SYSTEMCTL": str(systemctl), "MFRUITOS_PLYMOUTH": str(plymouth),
           "MFRUITOS_GREETD_CONFIG": str(tmp_path / "mfruitos.toml"), "MFRUITOS_DEV": str(dev)}
    return subprocess.run(["sh", str(GREETER / "plymouth-quit")], env=env, capture_output=True, text=True,
                          check=True).stdout.strip()


def test_boot_splash_stays_until_the_login_screen(tmp_path):
    # greetd is waiting to start: the splash stays on the screen for the
    # login screen to draw over.
    assert plymouth_quit(tmp_path, "42 greetd.service start waiting\n") == "plymouth quit --retain-splash"
    # A boot to the console, or greetd already running: plymouth quits and
    # the console shows.
    assert plymouth_quit(tmp_path, "") == "plymouth quit"
    assert plymouth_quit(tmp_path, "43 greetd.service stop waiting\n") == "plymouth quit"
    dropin = (GREETER / "plymouth" / "plymouth-quit.service.d" / "mfruitos-greeter.conf").read_text()
    assert "[Service]\nExecStart=\nExecStart=-/usr/libexec/mfruitos-greeter/plymouth-quit\n" in dropin


def test_the_login_vt_is_cleared_under_the_kept_splash(tmp_path):
    # greetd puts VT 1 back in text mode before the login screen and the
    # session: cleared while the splash still hides it, those moments are
    # black, not the boot's text.
    tty = tmp_path / "dev" / "tty1"
    assert plymouth_quit(tmp_path, "42 greetd.service start waiting\n") == "plymouth quit --retain-splash"
    assert tty.read_text() == CLEAR
    # The VT is the one greetd's configuration names.
    assert plymouth_quit(tmp_path, "42 greetd.service start waiting\n", "[terminal]\nvt = 2\n") == \
        "plymouth quit --retain-splash"
    assert tty.read_text() == ""
    # A boot to the console keeps its text.
    assert plymouth_quit(tmp_path, "") == "plymouth quit"
    assert tty.read_text() == ""


def run_on_a_terminal(argv, env):
    """Runs argv with a pseudo-terminal as its stdin, stdout and stderr, as
    greetd runs a session on its VT; what it wrote there."""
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


@pytest.fixture
def journal_socket(tmp_path):
    """A stand-in for journald's stream socket."""
    path = tmp_path / "journal.socket"
    server = socket.socket(socket.AF_UNIX, socket.SOCK_STREAM)
    server.bind(str(path))
    yield path
    server.close()


def stand_ins(tmp_path, *names):
    bin_dir = tmp_path / "bin"
    bin_dir.mkdir(exist_ok=True)
    for name in names:
        program = bin_dir / name
        program.write_text(f'#!/bin/sh\necho "{name} $*"\n')
        program.chmod(0o755)
    return bin_dir


def test_greeter_session_keeps_the_vt_clear(tmp_path, journal_socket):
    # On greetd's VT: the terminal is cleared and its cursor hidden, and what
    # cage and the login screen print goes to the journal, not the screen.
    bin_dir = stand_ins(tmp_path, "cage", "systemd-cat")
    env = {"PATH": f"{bin_dir}:/usr/bin:/bin", "MFRUITOS_KEYBOARD_FILE": "/nonexistent",
           "MFRUITOS_JOURNAL_SOCKET": str(journal_socket)}
    out = run_on_a_terminal(["sh", str(GREETER / "greeter-session")], env)
    assert out == CLEAR + "systemd-cat -t mfruitos-greeter --stderr-priority=warning cage -s -d -- mfruitos-greeter\n"
    # No journal: still cleared, and cage prints on the terminal.
    env["MFRUITOS_JOURNAL_SOCKET"] = str(tmp_path / "none")
    assert run_on_a_terminal(["sh", str(GREETER / "greeter-session")], env) == \
        CLEAR + "cage -s -d -- mfruitos-greeter\n"


def test_greeter_session_uses_the_raspberry_pi_keyboard_layout(tmp_path):
    keyboard = tmp_path / "keyboard"
    keyboard.write_text('XKBMODEL="pc105"\nXKBLAYOUT="gb"\nXKBVARIANT=""\nXKBOPTIONS="ctrl:nocaps"\nBACKSPACE="guess"\n')
    bin_dir = tmp_path / "bin"
    bin_dir.mkdir()
    cage = bin_dir / "cage"
    cage.write_text('#!/bin/sh\necho "cage $*"\nenv | grep -E "^(XKB_DEFAULT_|QT_QPA_PLATFORM=)" | sort\n')
    cage.chmod(0o755)
    env = {"PATH": f"{bin_dir}:/usr/bin:/bin", "MFRUITOS_KEYBOARD_FILE": str(keyboard)}
    out = subprocess.run(["sh", str(GREETER / "greeter-session")], env=env, capture_output=True, text=True, check=True).stdout
    assert out.splitlines() == [
        "cage -s -d -- mfruitos-greeter",
        "QT_QPA_PLATFORM=wayland",
        "XKB_DEFAULT_LAYOUT=gb",
        "XKB_DEFAULT_MODEL=pc105",
        "XKB_DEFAULT_OPTIONS=ctrl:nocaps",
    ]
