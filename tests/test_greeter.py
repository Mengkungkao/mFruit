"""mfruitos-greeter: the login screen, its greetd client, and the files that
make greetd show it.

The QML tests drive the login screen (tests/qml/greeter-probe.qml) against a
stand-in greetd (fake_greetd.py) with Qt's qml tool. They need the module
MFruit.Greeter: built from desktop/greeter, with its directory in
$MFRUITOS_GREETER_IMPORT (the build's qml/ folder), or installed by the
package. Without it, or without the qml tool, they are skipped. `make
pkgtest` runs them against the installed package.
"""

import ctypes
import base64
import json
import os
import pty
import pwd
import re
import shutil
import socket
import subprocess
import sys
import time
import tomllib
from pathlib import Path

import pytest

from fake_greetd import FakeGreetd
from qmltools import THEMES, qml_runtime, run_qml, tagged, warnings

REPO = Path(__file__).resolve().parent.parent
GREETER = REPO / "desktop" / "greeter"
PROBE = REPO / "tests" / "qml" / "greeter-probe.qml"
# A PNG of one red pixel.
RED_DOT = "iVBORw0KGgoAAAANSUhEUgAAAAEAAAABCAIAAACQd1PeAAAADElEQVR4nGP4" \
          "z8AAAAMBAQDJ/pLvAAAAAElFTkSuQmCC"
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


def probe(qml, world, scenario, users=None, notes=None, passwd=None, socket_name="greetd.sock", keyboards=1,
          on_wrong=None):
    tmp, default_passwd, defs, home = world
    # The stand-in for udev: a file for each keyboard connected.
    folder = tmp / "keyboards"
    folder.mkdir()
    for number in range(keyboards):
        (folder / str(number)).touch()
    socket = tmp / socket_name
    fake = None
    if users is not None:
        fake = FakeGreetd(socket, users, notes, on_wrong)
    env = dict(os.environ, HOME=str(home), XDG_CONFIG_HOME=str(home / ".config"),
               MFRUIT_KEYBOARDS=str(folder), MFRUIT_PERSON_PICTURES=str(tmp / "pictures"))
    try:
        output = run_qml([qml, *module_imports(), str(PROBE), "--", scenario, str(socket),
                          str(passwd or default_passwd), str(defs), str(tmp / "passcodes")], env=env, timeout=60)
    finally:
        if fake:
            fake.close()
    assert warnings(output) == [], output
    [result] = tagged(output, "PROBE")
    assert "timedOut" not in result, result
    return result, (fake.requests if fake else []), home


def test_lists_people_and_logs_in_after_a_wrong_password(qml, world):
    # Alice chose a picture in Settings; what bob has is none.
    pictures = world[0] / "pictures"
    pictures.mkdir()
    (pictures / "alice").write_bytes(base64.b64decode(RED_DOT))
    (pictures / "bob").write_text("<svg xmlns='http://www.w3.org/2000/svg'/>")
    result, requests, home = probe(qml, world, "login", users={"alice": "secret", "bob": "hunter2"})
    # People only: UIDs 1000 to 60000 with a login shell, sorted by name.
    assert result["users"] == [
        {"name": "alice", "realName": "Alice Liddell", "initials": "AL", "picture": True},
        {"name": "bob", "realName": "bob", "initials": "B", "picture": False},
    ]
    assert result["pictured"]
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
    assert leave["welcomeTime"] == 300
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
    """Raspberry Pi's 7-inch touch screen: the person's name is over the field,
    with no large clock and no picture, as on the lock screen."""
    result, _, _ = probe(qml, world, "small", users={}, keyboards=0)
    for when, order in (("rest", ["changeUser", "userName", "passwordField"]),
                        ("typing", ["changeUser", "userName", "passwordField", "keyboard"])):
        places = result[when]
        assert list(places) == order, (when, places)
        edges = [edge for name in order[1:] for edge in places[name]]
        assert edges == sorted(edges) and edges[0] >= 0 and edges[-1] <= 480, (when, places)


def test_the_keyboard_logs_in(qml, world):
    empty = world[0] / "nobody"
    empty.write_text("root:x:0:0:root:/root:/bin/bash\n")
    result, requests, _ = probe(qml, world, "keyboard-name", users={"alice": "secret"}, passwd=empty, keyboards=0)
    assert result["name"] == "alice" and result["onPassword"] and result["password"] == "secret"
    assert requests[0]["username"] == "alice" and requests[1]["response"] == "secret"
    # It fades with the rest while the session starts.
    assert result["shownStill"]


# A passcode: 123456 is alice's, and greetd is told it in the password's place.

@pytest.fixture
def passcodes(world):
    folder = world[0] / "passcodes"
    folder.mkdir()
    (folder / "1000").touch()
    return folder


SHOWN = {"pane": True, "pad": True, "field": False, "error": "", "focus": True}
NOT_SHOWN = {"pane": False, "pad": False, "field": True, "error": "", "focus": True}


def test_the_passcode_logs_in_after_a_wrong_one(qml, world, passcodes):
    result, requests, _ = probe(qml, world, "passcode", users={"alice": "123456"}, keyboards=0)
    assert result["start"] == SHOWN
    # The sixth digit sends it.
    assert result["sent"] == ""
    assert result["afterWrong"] == {**SHOWN, "error": "Wrong passcode. Try again."}
    assert [r["response"] for r in requests if r["type"] == "post_auth_message_response"] == ["000000", "123456"]
    assert requests[-1]["type"] == "start_session"
    assert result["welcome"] == {"running": True, "faded": True, "power": False}


def test_the_passcode_is_typed_on_a_connected_keyboard(qml, world, passcodes):
    result, requests, _ = probe(qml, world, "passcode-typed", users={"alice": "123456"})
    assert result["start"] == {**SHOWN, "pad": False}
    assert requests[1]["response"] == "123456"


def test_after_too_many_wrong_ones_the_password_is_asked_for(qml, world, passcodes):
    result, requests, _ = probe(qml, world, "passcode-spent", users={"alice": "secret"}, keyboards=0,
                                on_wrong=lambda _: (passcodes / "1000.password").touch())
    assert result["spent"] == NOT_SHOWN
    assert result["error"] == "Too many wrong passcodes. Enter your password."
    assert requests[-1]["type"] == "start_session"


def test_who_has_no_passcode_gets_the_password_field(qml, world, passcodes):
    result, requests, _ = probe(qml, world, "passcode-people", users={}, keyboards=0)
    assert result["alice"] == result["again"] == result["passcode"] == SHOWN
    assert result["bob"] == result["password"] == NOT_SHOWN
    assert result["back"] is True
    assert requests == []


@pytest.mark.parametrize("keyboards", [0, 1])
def test_the_dots_turn_into_the_field_and_back(qml, world, passcodes, keyboards):
    result, _, _ = probe(qml, world, "passcode-turns", users={}, keyboards=keyboards)
    half, turned, end = result["half"], result["turned"], result["end"]
    assert 0 < half["mix"] < 1 and half["apart"] <= 1.5, result
    # The on-screen keyboard comes in the same movement, when it is needed.
    assert half["keyboard"] is end["keyboard"] is (keyboards == 0)
    # Halfway back again: no jump.
    assert turned["mix"] == half["mix"] and turned["keyboard"] is False
    assert result["back"] == {**SHOWN, "pad": keyboards == 0}
    assert result["password"] == NOT_SHOWN


def test_changes_the_user(qml, world, passcodes):
    """The button at the top left lists everyone, and last somebody else, whose
    name is typed. alice has a passcode."""
    result, requests, _ = probe(qml, world, "change-user", users={}, keyboards=0)
    alice = {"user": "alice", "list": [], "name": False, "passcode": True, "typing": True}
    bob = {**alice, "user": "bob", "passcode": False}
    other = {**bob, "user": "", "name": True}
    assert result["start"] == result["again"] == alice
    assert result["open"]["list"] == ["alice", "bob", "other"] and not result["open"]["typing"]
    assert result["bob"] == bob
    assert result["other"] == other
    # Closed without a choice, it is as it was.
    assert result["typed"] == "carol" and result["closed"] == {**other, "user": "carol"}
    assert requests == []


@pytest.mark.parametrize("people", [1, 2])
@pytest.mark.parametrize("keyboards, what", [(0, "passcode"), (1, "passcode"), (1, "password")])
def test_it_fits_every_screen(qml, world, passcodes, people, keyboards, what):
    passwd = world[0] / "people"
    passwd.write_text("".join(PASSWD.splitlines(keepends=True)[:2 + people]))
    result, _, _ = probe(qml, world, f"{what}-fits", users={}, passwd=passwd, keyboards=keyboards)
    # The first is the window's own size.
    sizes = result["sizes"][1:]
    assert len(sizes) == 6
    for size in sizes:
        boxes = size["boxes"]
        width, height = size["width"], size["height"]
        if not keyboards:
            key = boxes.pop("passcode 1")
            assert key[2] - key[0] >= 44, size
        # With the number buttons the time is small, in the corner; at a
        # monitor with a keyboard it is large.
        assert set(boxes) == {"clock" if keyboards else "smallClock", "changeUser", "card", "powerRow",
                              *(["passwordField", "usePasscode"] if what == "password" else
                                ["passcodeDots", "usePassword", *([] if keyboards else ["passcodePad"])])}, size
        for name, (left, top, right, bottom) in boxes.items():
            assert left >= 0 and top >= 0 and right <= width and bottom <= height, (name, size)
        # As on the lock screen: who it is and what is typed are in the middle,
        # one over the other.
        entry = ["card", "passwordField"] if what == "password" else ["card", "passcodeDots", "usePassword"]
        for name in entry + ([] if keyboards else ["passcodePad"]):
            assert abs((boxes[name][0] + boxes[name][2]) / 2 - width / 2) <= 1, (name, size)
        assert [boxes[name][1] for name in entry] == sorted(boxes[name][1] for name in entry), size
        assert 0 < boxes[entry[1]][1] - boxes["card"][3] <= 32, size
        # Changing the user is at the top left.
        assert boxes["changeUser"][0] <= 40 and boxes["changeUser"][1] <= 40, size
        names = sorted(boxes)
        for i, one in enumerate(names):
            for other in names[i + 1:]:
                a, b = boxes[one], boxes[other]
                assert a[2] <= b[0] or b[2] <= a[0] or a[3] <= b[1] or b[3] <= a[1], (one, other, size)


# After four wrong ones the next has to wait: mfruitos-system leaves how long.

def keep_wait(folder, name, left, takes):
    start = Path("/proc/sys/kernel/random/boot_id").read_text().strip()
    (folder / name).write_text(f"{start} {int(time.clock_gettime(time.CLOCK_BOOTTIME)) + left} {takes}\n")


HELD = {"held": True, "pane": False, "field": False, "keyboard": False, "button": False}


def test_while_the_passcode_waits_the_password_logs_in(qml, world, passcodes):
    keep_wait(passcodes, "1000.wait", 600, 600)
    result, requests, _ = probe(qml, world, "waits", users={"alice": "secret"}, keyboards=0)
    assert result["start"] == {**HELD, "says": "Try again in 10 minutes", "other": "Use Password"}
    assert result["typed"] == ""
    password = result["password"]
    assert (password["held"], password["pane"], password["field"], password["keyboard"]) == (False, False, True, True)
    # Nothing was asked of greetd before the password.
    assert [r.get("response") for r in requests if r["type"] == "post_auth_message_response"] == ["secret"]
    assert requests[-1]["type"] == "start_session"


def test_a_wrong_password_makes_the_next_one_wait(qml, world):
    folder = world[0] / "passcodes"
    folder.mkdir()
    result, requests, _ = probe(qml, world, "waits-begin", users={"alice": "secret"}, keyboards=0,
                                on_wrong=lambda _: keep_wait(folder, "1000.password-wait", 3, 60))
    assert re.fullmatch(r"Try again in [23] seconds", result["begun"].pop("says"))
    assert result["begun"] == {**HELD, "other": ""} and result["error"] == ""
    # What is typed meanwhile goes nowhere; afterwards it logs in.
    assert result["state"] == 0  # GreetdClient.Idle
    assert result["after"]["held"] is False and result["after"]["field"] is True
    assert [r.get("response") for r in requests if r["type"] == "post_auth_message_response"] == ["nope", "secret"]


def test_each_person_waits_for_themselves(qml, world, passcodes):
    keep_wait(passcodes, "1000.wait", 7200, 7200)
    keep_wait(passcodes, "1000.password-wait", 3600, 3600)
    result, requests, _ = probe(qml, world, "waits-people", users={}, keyboards=0)
    assert result["alice"] == result["again"] == {**HELD, "says": "Try again in 2 hours", "other": ""}
    assert result["bob"]["held"] is False and result["bob"]["field"] is True
    # Nobody's, while the name is typed.
    assert result["other"]["held"] is False and result["other"]["field"] is True
    assert requests == []


def test_a_wait_that_ends_leaves_the_list_of_people_alone(qml, world, passcodes):
    keep_wait(passcodes, "1000.wait", 2, 60)
    result, _, _ = probe(qml, world, "waits-list", users={}, keyboards=0)
    assert result["start"]["held"] is True
    assert result["listed"] is True and result["typing"] is True


@pytest.mark.parametrize("people", [1, 2])
@pytest.mark.parametrize("keyboards", [0, 1])
def test_the_wait_fits_every_screen(qml, world, passcodes, people, keyboards):
    keep_wait(passcodes, "1000.wait", 4800, 7200)
    passwd = world[0] / "people"
    passwd.write_text("".join(PASSWD.splitlines(keepends=True)[:2 + people]))
    result, _, _ = probe(qml, world, "waits-fits", users={}, passwd=passwd, keyboards=keyboards)
    sizes = result["sizes"][1:]
    assert len(sizes) == 6
    for size in sizes:
        boxes = size["boxes"]
        ring = boxes.pop("waitRing", None)
        if ring:
            boxes["waitRing"] = ring
        assert set(boxes) - {"waitRing"} == {"clock" if keyboards else "smallClock", "changeUser", "card", "powerRow",
                                          "waitTitle", "waitText", "waitOther"}, size
        for name, (left, top, right, bottom) in boxes.items():
            assert left >= 0 and top >= 0 and right <= size["width"] and bottom <= size["height"], (name, size)
        names = sorted(boxes)
        for i, one in enumerate(names):
            for other in names[i + 1:]:
                a, b = boxes[one], boxes[other]
                assert a[2] <= b[0] or b[2] <= a[0] or a[3] <= b[1] or b[3] <= a[1], (one, other, size)


def test_greetd_runs_the_greeter_as_its_own_user():
    config = tomllib.loads((GREETER / "greetd" / "mfruitos.toml").read_text())
    assert config["default_session"] == {
        "command": "/usr/libexec/mfruitos-greeter/greeter-session",
        "user": "_greetd",
        "service": "mfruitos-greeter",
    }
    assert config["general"] == {"service": "mfruitos-login"}
    # VT 1, the boot splash's, in place of the text login on tty1.
    assert config["terminal"]["vt"] == 1
    dropin = (GREETER / "greetd" / "greetd.service.d" / "mfruitos-greeter.conf").read_text()
    assert "[Service]\nExecStart=\nExecStart=/usr/libexec/mfruitos-greeter/start-greetd\n" in dropin
    assert "[Unit]\nConflicts=getty@tty1.service\nAfter=getty@tty1.service\n" in dropin


PAM = GREETER / "pam"
PAM_PROBE = REPO / "tests" / "pam_probe.py"


def pam_rules(name):
    """The rules of one of the package's PAM files, split into words."""
    text = (PAM / name).read_text()
    assert text.startswith("#%PAM-1.0\n"), name
    return [line.split() for line in text.splitlines() if line.strip() and not line.startswith("#")]


def test_greetd_logs_in_through_pam_files_without_the_login_message():
    config = tomllib.loads((GREETER / "greetd" / "mfruitos.toml").read_text())
    assert config["general"]["service"] == "mfruitos-login"
    assert config["default_session"]["service"] == "mfruitos-greeter"
    install = (REPO / "packages" / "mfruitos-greeter" / "debian" / "install").read_text().splitlines()
    for name in ("mfruitos-login", "mfruitos-greeter"):
        assert f"greeter/pam/{name} etc/pam.d/" in install
        rules = pam_rules(name)
        modules = {word for rule in rules for word in rule if word.endswith(".so")}
        includes = {rule[1] for rule in rules if rule[0] == "@include"}
        # pam_motd runs /etc/update-motd.d, which shows the welcome after
        # the first boot once and then forgets it. Debian's common files do
        # not run it; /etc/pam.d/login, which greetd's own files include,
        # does.
        assert "pam_motd.so" not in modules, name
        assert includes <= {"common-auth", "common-account", "common-session", "common-password"}, name

    # People log in as at Raspberry Pi OS's desktop (LightDM): not while the
    # system starts or shuts down, and with their password.
    login = pam_rules("mfruitos-login")
    assert login[0] == ["auth", "requisite", "pam_nologin.so"]
    assert ["@include", "common-auth"] in login and ["@include", "common-account"] in login
    assert ["session", "required", "pam_loginuid.so"] in login
    # Only the right passcode reaches pam_permit, and leaves the password out.
    helper = "/usr/libexec/mfruitos-passcode"
    assert [rule for rule in login if helper in rule or "pam_permit.so" in rule or "common-auth" in rule] == [
        ["auth", "[success=ignore", "default=2]", "pam_exec.so", "quiet", helper, "has"],
        ["auth", "[success=ignore", "default=1]", "pam_exec.so", "quiet", "expose_authtok", helper, "check"],
        ["auth", "sufficient", "pam_permit.so"],
        ["auth", "[success=ignore", "default=1]", "pam_exec.so", "quiet", "expose_authtok", helper, "refuse"],
        ["@include", "common-auth"],
        ["auth", "optional", "pam_exec.so", "quiet", "expose_authtok", helper, "renew"],
        # Once gnome-keyring runs.
        ["session", "optional", "pam_exec.so", "quiet", helper, "keyring"],
    ]
    assert login[login.index(["session", "optional", "pam_exec.so", "quiet", helper, "keyring"]) - 1] == [
        "-session", "optional", "pam_gnome_keyring.so", "auto_start"]
    at = login.index(["auth", "sufficient", "pam_permit.so"])
    assert helper in login[at - 1] and helper in login[at - 2]
    assert not any("pam_succeed_if.so" in rule for rule in login)

    # The login screen gets credentials and a session, as greetd asks for
    # both, and nobody but greetd's own user gets through with it.
    greeter = pam_rules("mfruitos-greeter")
    assert [rule for rule in greeter if rule[0].lstrip("-") == "auth"] == [
        ["auth", "required", "pam_succeed_if.so", "quiet", "user", "=", "_greetd"],
        ["auth", "required", "pam_permit.so"],
    ]
    assert [rule for rule in greeter if rule[0] == "password"] == [["password", "required", "pam_deny.so"]]
    assert ["@include", "common-session"] in greeter


PAM_USER = "mfruitos-pamtest"
PAM_PASSWORD = "Correct horse 7"
MOTD_PROBE = Path("/etc/update-motd.d/99-mfruitos-pam-probe")
MOTD_RAN = Path("/run/mfruitos-pam-probe")


@pytest.fixture
def system_pam():
    """The installed package's PAM files, with a person to log in and a part
    of the login message that leaves a mark when it runs. Only as root in the
    session test (tests/session/run.sh), which installs the package on
    Raspberry Pi OS Lite: it changes the system."""
    if not os.environ.get("MFRUITOS_SESSION_TEST") or os.geteuid() != 0:
        pytest.skip("changes the system: the session test runs it as root (MFRUITOS_SESSION_TEST=1)")
    if not Path("/etc/pam.d/mfruitos-login").exists():
        pytest.skip("needs the mfruitos-greeter package installed")
    subprocess.run(["useradd", "--create-home", "--shell", "/bin/bash", PAM_USER], check=True)
    subprocess.run(["chpasswd"], input=f"{PAM_USER}:{PAM_PASSWORD}\n", text=True, check=True)
    MOTD_PROBE.write_text(f"#!/bin/sh\ntouch {MOTD_RAN}\n")
    MOTD_PROBE.chmod(0o755)
    # A container has no systemd to take away the mark that the system is
    # still starting up.
    nologin = {path: path.read_bytes() for path in (Path("/run/nologin"), Path("/etc/nologin")) if path.exists()}
    for path in nologin:
        path.unlink()
    try:
        yield
    finally:
        MOTD_PROBE.unlink(missing_ok=True)
        MOTD_RAN.unlink(missing_ok=True)
        Path("/run/nologin").unlink(missing_ok=True)
        for path, data in nologin.items():
            path.write_bytes(data)
        subprocess.run(["userdel", "--remove", PAM_USER], check=False)


def run_pam(service, user, *steps, password=PAM_PASSWORD):
    """What each PAM step returned for service and user, and whether the
    login message ran."""
    MOTD_RAN.unlink(missing_ok=True)
    result = subprocess.run([sys.executable, str(PAM_PROBE), service, user, *steps], capture_output=True, text=True,
                            env={"PATH": "/usr/sbin:/usr/bin:/sbin:/bin", "MFRUITOS_PAM_PASSWORD": password},
                            check=True, timeout=60)
    return json.loads(result.stdout), MOTD_RAN.exists()


def test_logins_and_the_login_screen_leave_the_login_message_alone(system_pam):
    # greetd's own PAM files run it, at each start of the login screen and
    # each login: that is what used up the welcome.
    assert run_pam("greetd-greeter", "_greetd", "account", "open_session")[1]
    theirs, ran = run_pam("greetd", PAM_USER, "authenticate", "account", "open_session")
    assert ran

    # Ours do not, and otherwise go as greetd's own did.
    ours, ran = run_pam("mfruitos-login", PAM_USER, "authenticate", "account", "open_session")
    assert not ran
    assert ours == theirs
    assert ours["authenticate"] == "Success" and ours["account"] == "Success"
    greeter, ran = run_pam("mfruitos-greeter", "_greetd", "account", "open_session")
    assert not ran
    assert greeter == {"account": "Success", "open_session": "Success"}


def test_logins_need_the_password_and_a_running_system(system_pam):
    assert run_pam("mfruitos-login", PAM_USER, "authenticate", password="wrong")[0] != {"authenticate": "Success"}
    assert run_pam("mfruitos-login", "nobody-here", "authenticate")[0] != {"authenticate": "Success"}
    # systemd puts /run/nologin there while the system starts and shuts down.
    Path("/run/nologin").write_text("Shutting down\n")
    try:
        assert run_pam("mfruitos-login", PAM_USER, "authenticate")[0] != {"authenticate": "Success"}
    finally:
        Path("/run/nologin").unlink()
    assert run_pam("mfruitos-login", PAM_USER, "authenticate")[0] == {"authenticate": "Success"}
    # The login screen's file lets nobody else through, with or without a
    # password: only greetd's own user, which has neither password nor shell.
    for user in (PAM_USER, "root", "nobody-here"):
        assert run_pam("mfruitos-greeter", user, "authenticate")[0] != {"authenticate": "Success"}, user
    assert run_pam("mfruitos-greeter", "_greetd", "authenticate")[0] == {"authenticate": "Success"}


def hashed(secret):
    crypt = ctypes.CDLL("libcrypt.so.1").crypt
    crypt.restype = ctypes.c_char_p
    return crypt(secret.encode(), b"$6$mfruitos$").decode()


# What mfruitos-system keeps for PAM_USER, whose passcode is 123456: both open
# this key.
KEY = "0123456789abcdef" * 4
KEPT = (
    "name:mfruitos-pamtest\n"
    "passcode:$y$jAT$D5Pe1Uhg2JnFkNt5b3Z2T1:f856754f3d65e5bae4dae5e1:a40ceb765794f4577dccfd7702465aa8"
    "011eed23897c80cf99a9dddaccfaf70c414b3dcabbabd19ad4adb3733b949a66a842ecfe8b5d94863b34b89cadd1a60a"
    "6b436f1a75d88441670429164cbb188a\n"
    "password:$y$jAT$R55.T0FclVU3vkGsX7vVj/:92b0d43ffcdc8af790462a8d:4a15785de8d2fd30a60c5e50cf289a5e"
    "5e0c9107682c7c3a91c6f8e2042ccad8ccaa224bc1a73e29cc6d2bc1f823a9d680748ea2fb3323b6a0cb84cfefd02007"
    "34f921971be69f94190998694a14b1c7\n")


def test_logins_open_the_saved_passwords(system_pam, tmp_path):
    """With the passcode and with the password: gnome-keyring is a stand-in at
    the place where the session's would be."""
    if not Path("/usr/libexec/mfruitos-passcode").exists():
        pytest.skip("needs the mfruitos-system package installed")
    person = pwd.getpwnam(PAM_USER)
    folder = Path("/var/lib/mfruitos-passcode")
    memory = Path(f"/run/mfruitos-passcode/{person.pw_uid}.key")
    runtime = Path(f"/run/user/{person.pw_uid}")
    had_runtime = runtime.exists()
    control = runtime / "keyring/control"
    steps = ("authenticate", "account", "open_session")
    folder.mkdir(mode=0o755, exist_ok=True)
    kept = code, keys = folder / f"{person.pw_uid}", folder / f"{person.pw_uid}.keyring"
    state = Path(person.pw_dir) / "opens-with"
    asked = Path(f"{state}.asked")
    process = None
    try:
        for path in (runtime, control.parent):
            path.mkdir(mode=0o700, parents=True, exist_ok=True)
            os.chown(path, person.pw_uid, person.pw_gid)
        state.write_text(KEY)
        os.chown(state, person.pw_uid, person.pw_gid)
        # The person cannot read the tests' folder.
        script = Path(person.pw_dir) / "fakekeyring.py"
        script.write_text((Path(__file__).parent / "fakekeyring.py").read_text())
        script.chmod(0o644)
        process = subprocess.Popen([sys.executable, str(script), str(control), str(state)], user=person.pw_uid,
                                   group=person.pw_gid, extra_groups=[], cwd="/")
        for _ in range(100):
            if control.exists():
                break
            time.sleep(0.05)
        code.write_text(f"{PAM_USER}:{hashed('123456')}\n")
        keys.write_text(KEPT)
        for path in kept:
            path.chmod(0o600)
        for secret in ("123456", PAM_PASSWORD):
            asked.unlink(missing_ok=True)
            said, _ = run_pam("mfruitos-login", PAM_USER, *steps, password=secret)
            assert said["open_session"] == "Success", said
            assert asked.read_text().splitlines()[-1] == '["open", "done"]', secret
            # run_pam ends the session as well, which takes the key away.
            assert memory.parent.is_dir() and not memory.exists(), secret
        # A wrong one opens nothing.
        asked.unlink()
        assert run_pam("mfruitos-login", PAM_USER, "authenticate", password="123457")[0]["authenticate"] != "Success"
        assert not memory.exists() and not asked.exists()
    finally:
        if process is not None:
            process.terminate()
            process.wait(10)
        control.unlink(missing_ok=True)
        if not had_runtime:
            shutil.rmtree(runtime, ignore_errors=True)
        for path in (*kept, memory, *folder.glob(f"{person.pw_uid}.*tries"), *folder.glob(f"{person.pw_uid}.*wait")):
            path.unlink(missing_ok=True)


def test_logins_with_a_passcode(system_pam):
    """Through the installed files and mfruitos-system's helper, as greetd
    does it: the session is opened too, with its credentials."""
    if not Path("/usr/libexec/mfruitos-passcode").exists():
        pytest.skip("needs the mfruitos-system package installed")
    folder = Path("/var/lib/mfruitos-passcode")
    uid = pwd.getpwnam(PAM_USER).pw_uid
    endings = ("", ".tries", ".password", ".wait", ".password-tries", ".password-wait")
    kept = code, tries, needed, wait, password_tries, password_wait = [folder / f"{uid}{ending}" for ending in endings]
    steps = ("authenticate", "account", "open_session")

    def log_in(secret):
        return run_pam("mfruitos-login", PAM_USER, *steps, password=secret)[0]

    folder.mkdir(mode=0o755, exist_ok=True)
    try:
        # Without one, nothing is different.
        everything = log_in(PAM_PASSWORD)
        assert everything["authenticate"] == "Success" and everything["account"] == "Success"
        assert log_in("123456")["authenticate"] != "Success"
        # Counted as a wrong password, which the right one forgets.
        assert password_tries.read_text() == "1\n"
        assert log_in(PAM_PASSWORD) == everything and not password_tries.exists()
        code.write_text(f"{PAM_USER}:{hashed('123456')}\n")
        code.chmod(0o600)
        assert log_in("123456") == everything
        # The password is as good, and not counted as a wrong passcode.
        assert log_in(PAM_PASSWORD) == everything
        assert not tries.exists()
        for count in range(1, 11):
            assert log_in(f"{count:06}")["authenticate"] != "Success"
            assert not password_tries.exists(), count
            if count in (4, 9):
                # Not even the right one, but the password would do.
                assert wait.exists() and log_in("123456")["authenticate"] != "Success"
                # That was a wrong password: the same one again is not counted.
                assert password_tries.exists() == (count == 4)
                password_tries.unlink(missing_ok=True)
            wait.unlink(missing_ok=True)
        # Wrong too often: the password only, after which it counts again.
        assert needed.exists()
        assert log_in("123456")["authenticate"] != "Success"
        assert log_in(PAM_PASSWORD) == everything
        assert log_in("123456") == everything

        # Passwords wait too, and the right one as well. The same one again is
        # not counted.
        for word in ("pear", "pear", "plum", "quince", "apple"):
            assert log_in(word)["authenticate"] != "Success"
        assert password_tries.read_text() == "4\n" and password_wait.exists()
        assert log_in(PAM_PASSWORD)["authenticate"] != "Success"
        assert password_tries.read_text() == "4\n"
        password_wait.unlink()
        assert log_in(PAM_PASSWORD) == everything
        assert not password_tries.exists()
    finally:
        for path in kept:
            path.unlink(missing_ok=True)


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
                                         "user": "_greetd", "service": "mfruitos-greeter"}
    # greetd 0.10 opens the automatic login with general.service.
    assert config["general"] == {"service": "mfruitos-login"}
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


# systemd's own, as Debian Trixie ships it (257.13).
USER_SESSIONS = """\
#  SPDX-License-Identifier: LGPL-2.1-or-later

[Unit]
Description=Permit User Sessions
Documentation=man:systemd-user-sessions.service(8)
After=remote-fs.target nss-user-lookup.target network.target home.mount

[Service]
Type=oneshot
RemainAfterExit=yes
ExecStart=/usr/lib/systemd/systemd-user-sessions start
ExecStop=/usr/lib/systemd/systemd-user-sessions stop
"""


def login_generator(tmp_path, unit=USER_SESSIONS, own=None, writable=True):
    """The unit that mfruitos-login-generator puts before systemd's, or None.
    unit is systemd's own and own is one in /etc, or None for no file."""
    root = tmp_path / "root"
    shutil.rmtree(root, ignore_errors=True)
    for path, text in (("usr/lib/systemd/system", unit), ("etc/systemd/system", own)):
        (root / path).mkdir(parents=True)
        if text is not None:
            (root / path / "systemd-user-sessions.service").write_text(text)
    folders = [root / "run" / name for name in ("generator", "generator.early", "generator.late")]
    if writable:
        for folder in folders:
            folder.mkdir(parents=True)
    result = subprocess.run(["sh", str(GREETER / "systemd" / "mfruitos-login-generator"), *map(str, folders)],
                            env={"PATH": "/usr/bin:/bin", "MFRUITOS_ROOT": str(root)}, capture_output=True, text=True)
    # The computer starts whatever happens, and nothing half done is left.
    assert result.returncode == 0, result.stderr
    if not writable:
        return None
    assert not list(folders[0].iterdir()) and not list(folders[2].iterdir())
    made = list(folders[1].iterdir())
    assert [path.name for path in made] in ([], ["systemd-user-sessions.service"])
    return made[0].read_text() if made else None


def test_the_login_screen_does_not_wait_for_the_network(tmp_path):
    made = login_generator(tmp_path)
    # Only that wait goes. The ones for home folders and people that come over
    # the network stay, and so does what the unit does.
    assert "After=remote-fs.target nss-user-lookup.target home.mount\n" in made
    lines = [line for line in made.splitlines() if not line.startswith("# mFruit OS:")]
    assert lines == USER_SESSIONS.replace("network.target ", "").splitlines()
    assert "/usr/lib/systemd/system/systemd-user-sessions.service" in made.splitlines()[0]
    # On a line of its own, last, and beside a name that is nearly the same.
    for before, after in (("After=home.mount\nAfter=network.target\n", "After=home.mount\n"),
                          ("After=home.mount network.target\n", "After=home.mount\n"),
                          ("After=network.target my-network.target network.target.wants\n",
                           "After=my-network.target network.target.wants\n"),
                          # An empty one takes back those before it.
                          ("After=network.target\nAfter=\nAfter=home.mount\n", "After=\nAfter=home.mount\n")):
        made = login_generator(tmp_path, f"[Unit]\n{before}[Service]\nExecStart=/bin/true\n")
        assert made.endswith(f"[Unit]\n{after}[Service]\nExecStart=/bin/true\n"), before


def test_a_unit_that_is_not_as_expected_is_left_alone(tmp_path):
    # Not there, empty, without the wait, and one that goes on on the next line.
    for unit in (None, "", USER_SESSIONS.replace("network.target ", ""),
                 USER_SESSIONS.replace("network.target ", "\\\n  network.target ")):
        assert login_generator(tmp_path, unit) is None, unit
    # Somebody's own in /etc counts, and what a generator makes would hide it.
    assert login_generator(tmp_path, own=USER_SESSIONS) is None
    login_generator(tmp_path, writable=False)


@pytest.mark.skipif(not shutil.which("systemd-analyze"), reason="needs systemd-analyze")
def test_systemd_accepts_the_unit(tmp_path):
    folder = tmp_path / "check"
    folder.mkdir()
    unit = folder / "systemd-user-sessions.service"
    unit.write_text(login_generator(tmp_path).replace("/usr/lib/systemd/systemd-user-sessions", "/bin/true"))
    result = subprocess.run(["systemd-analyze", "verify", "--man=no", str(unit)], capture_output=True, text=True)
    assert "systemd-user-sessions" not in result.stderr, result.stderr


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


@pytest.mark.parametrize("line, transform, turns", [
    ("console=tty1 quiet video=DSI-1:panel_orientation=right_side_up rootwait\n", "270", "3"),
    ("video=DSI-1:panel_orientation=left_side_up\r\n", "90", "1"),
    ("video=DSI-1:panel_orientation=upside_down", "180", "2"),
    ("console=tty1 video=HDMI-A-1:1920x1080@60D\n", None, None),
    ("video=DSI-1:panel_orientation=normal\n", None, None),
    ("video=DSI-1:panel_orientation=sideways\n", None, None),
    ("quiet\nvideo=DSI-1:panel_orientation=left_side_up\n", None, None),
    ('video=DSI-1";exec:panel_orientation=left_side_up\n', None, None),
    (None, None, None),
])
def test_a_built_in_screen_is_turned_as_cmdline_txt_says(tmp_path, line, transform, turns):
    cmdline = tmp_path / "cmdline.txt"
    if line is not None:
        cmdline.write_bytes(line.encode())
    qml = tmp_path / "qml"
    qml.write_text('#!/bin/sh\nsleep 0.3\necho "$@"\n')
    kanshi = tmp_path / "kanshi"
    kanshi.write_text(f'#!/bin/sh\ncat "$2" > {tmp_path}/profiles\n')
    for program in (qml, kanshi):
        program.chmod(0o755)
    ran = subprocess.run([GREETER / "mfruitos-greeter"], capture_output=True, text=True, timeout=10, check=True,
                         env={"PATH": os.environ["PATH"], "XDG_RUNTIME_DIR": str(tmp_path), "MFRUIT_QML": str(qml),
                              "MFRUIT_KANSHI": str(kanshi), "MFRUITOS_CMDLINE_FILE": str(cmdline)})
    profiles = tmp_path / "profiles"
    if transform is None:
        assert ran.stdout == "/usr/share/mfruitos-greeter/Main.qml --\n"
        assert not profiles.exists()
        return
    assert ran.stdout == f"/usr/share/mfruitos-greeter/Main.qml -- --panel-turns {turns}\n"
    panel = f'output "DSI-1" enable transform {transform}'
    other = 'output "*" enable'
    sets = [block.strip().splitlines() for block in re.findall(r"profile \{\n(.*?)\n\}", profiles.read_text(), re.S)]
    assert sets == [[panel], [panel, other], [panel, other, other]]
