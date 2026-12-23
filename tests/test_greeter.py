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


def probe(qml, world, scenario, users=None, notes=None, passwd=None, socket_name="greetd.sock"):
    tmp, default_passwd, defs, home = world
    socket = tmp / socket_name
    fake = None
    if users is not None:
        fake = FakeGreetd(socket, users, notes)
    env = dict(os.environ, HOME=str(home), XDG_CONFIG_HOME=str(home / ".config"))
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

def test_greetd_runs_the_greeter_as_its_own_user():
    config = tomllib.loads((GREETER / "greetd" / "mfruitos.toml").read_text())
    assert config["default_session"] == {
        "command": "/usr/libexec/mfruitos-greeter/greeter-session",
        "user": "_greetd",
    }
    # VT 1, the boot splash's, in place of the text login on tty1.
    assert config["terminal"]["vt"] == 1
    dropin = (GREETER / "greetd" / "greetd.service.d" / "mfruitos-greeter.conf").read_text()
    assert "ExecStart=\nExecStart=/usr/sbin/greetd --config /etc/greetd/mfruitos.toml" in dropin
    assert "[Unit]\nConflicts=getty@tty1.service\nAfter=getty@tty1.service\n" in dropin


def plymouth_quit(tmp_path, jobs):
    """What plymouth-quit runs, with a stand-in systemctl whose job list is
    jobs and a stand-in plymouth that says how it was called."""
    bin_dir = tmp_path / "bin"
    bin_dir.mkdir(exist_ok=True)
    systemctl = bin_dir / "systemctl"
    systemctl.write_text(f"#!/bin/sh\n[ \"$*\" = \"list-jobs --no-legend greetd.service\" ] || exit 9\n"
                         f"printf '%s' '{jobs}'\n")
    plymouth = bin_dir / "plymouth"
    plymouth.write_text('#!/bin/sh\necho "plymouth $*"\n')
    for program in (systemctl, plymouth):
        program.chmod(0o755)
    env = {"PATH": "/usr/bin:/bin", "MFRUITOS_SYSTEMCTL": str(systemctl), "MFRUITOS_PLYMOUTH": str(plymouth)}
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
