"""mfruitos-light (platform/system): the light of the Whisplay HAT Plus, and
org.mfruitos.Light1, which tells the desktop of the warnings.

Which colour wins, and what counts as a microphone, a camera, copying or a
warning, is tested by platform/system/tests/test-light.c and test-guard.c.
Here the program runs on a private system bus, with a folder that stands for
/sys and /proc, and a journalctl that says what the test writes. The light
itself, udev and systemd's sandbox are tests/device/whisplay.sh's.
"""

import re
import subprocess
import xml.etree.ElementTree as ElementTree

import pytest

from test_system import REPO, SYSTEM, SystemBus, build, write  # noqa: F401 (build is a fixture)

gi = pytest.importorskip("gi")
from gi.repository import Gio, GLib  # noqa: E402

POLKIT_ANNOTATION = "org.mfruitos.Polkit.Action"
NAME, PATH = "org.mfruitos.Light1", "/org/mfruitos/Light1"
INTERFACE = "org.mfruitos.Light1.Warnings"
ACTION = "org.mfruitos.light1.warnings"
SSHD = "/usr/lib/openssh/sshd-session"
SECOND = 1000000
BEFORE = 1500000000 * SECOND  # before it first ran: what the log says of then is only remembered
NOW = 4102444800 * SECOND


class Light:
    def __init__(self, root, build):
        self.bus = SystemBus(root, build / "mfruitos-system")
        self.root = root / "computer"
        self.state = root / "state"
        self.state.mkdir()
        self.bus.run.mkdir(exist_ok=True)
        self.journal = root / "journal"
        self.journal.write_bytes(b"")
        for colour in ("red", "green", "blue"):
            write(self.root / "sys/class/leds" / f"whisplay:{colour}" / "brightness", "1\n")
            write(self.root / "sys/class/leds" / f"whisplay:{colour}" / "max_brightness",
                  "255\n" if colour == "green" else "1\n")
        self.microphone = write(self.root / "proc/asound/card0/pcm0c/sub0/status", "closed\n")
        (self.root / "sys/block").mkdir()
        (self.root / "dev").mkdir()
        tool = write(root / "journalctl", f"""
            #!/bin/sh
            echo "$@" >{root}/journalctl-was-called
            exec tail -n +1 -f {self.journal}
            """)
        tool.chmod(0o755)
        self.bus.env.update(MFRUITOS_LIGHT_ROOT=str(self.root), MFRUITOS_LIGHT_JOURNALCTL=str(tool),
                            STATE_DIRECTORY=str(self.state))
        self.program = build / "mfruitos-light"
        self.changes = []
        self.bus.connection.signal_subscribe(None, INTERFACE, "Changed", PATH, None, Gio.DBusSignalFlags.NONE,
                                             lambda *_: self.changes.append(1))
        self.bus.polkit({ACTION: "yes"})
        self.start()

    def start(self):
        self.bus.spawn([str(self.program)])
        self.process = self.bus.processes[-1]
        self.bus.wait(lambda: self.bus.has_owner(NAME))

    def stop(self):
        self.process.terminate()
        code = self.process.wait(10)
        self.bus.processes.remove(self.process)
        self.bus.wait(lambda: not self.bus.has_owner(NAME))
        return code

    def says(self, program, message, when):
        entry = f"__CURSOR=s=1\n__REALTIME_TIMESTAMP={when}\n_EXE={program}\n".encode()
        text = message.encode()
        if b"\n" in text:  # as journalctl writes what is not one line of text
            entry += b"MESSAGE\n" + len(text).to_bytes(8, "little") + text + b"\n\n"
        else:
            entry += b"MESSAGE=" + text + b"\n\n"
        with open(self.journal, "ab") as journal:
            journal.write(entry)

    def leds(self):
        return tuple(int((self.root / "sys/class/leds" / f"whisplay:{c}" / "brightness").read_text())
                     for c in ("red", "green", "blue"))

    def call(self, method, parameters=None, interactive=False):
        flags = Gio.DBusCallFlags.ALLOW_INTERACTIVE_AUTHORIZATION if interactive else Gio.DBusCallFlags.NONE
        try:
            return self.bus.connection.call_sync(NAME, PATH, INTERFACE, method, parameters, None, flags, 30000,
                                                 None).unpack()
        except GLib.Error as error:
            return Gio.DBusError.get_remote_error(error)

    def warnings(self):
        return self.call("GetWarnings")[0]


@pytest.fixture
def light(tmp_path, build):  # noqa: F811
    one = Light(tmp_path, build)
    yield one
    one.bus.close()


def wrong_password(name="ann", address="192.0.2.7"):
    return f"Failed password for {name} from {address} port 50000 ssh2"


def login(address, key="SHA256:one"):
    return f"Accepted publickey for ann from {address} port 50000 ssh2: ED25519 {key}"


def test_it_is_off_at_first_and_orange_while_a_microphone_is_in_use(light):
    light.bus.wait(lambda: light.leds() == (0, 0, 0))
    light.microphone.write_text("state: RUNNING\nowner_pid   : 99\n")
    light.bus.wait(lambda: light.leds()[0] == 1 and 0 < light.leds()[1] < 255)
    assert light.leds()[2] == 0
    light.microphone.write_text("closed\n")
    light.bus.wait(lambda: light.leds() == (0, 0, 0))


def test_wrong_passwords_make_it_blink_until_they_are_put_away(light):
    for number in range(4):
        light.says(SSHD, wrong_password(), NOW + number * SECOND)
    # Another program's words, and a message over several lines.
    light.says("/usr/bin/python3", wrong_password(), NOW + 5 * SECOND)
    light.says(SSHD, "one line\n" + wrong_password(), NOW + 6 * SECOND)
    light.says(SSHD, "a marker", NOW + 7 * SECOND)
    handled = light.bus.run / "handled"
    light.bus.wait(lambda: handled.exists() and int(handled.read_text()) == NOW + 7 * SECOND)
    assert light.warnings() == []
    light.says(SSHD, wrong_password("root"), NOW + 8 * SECOND)
    light.bus.wait(lambda: light.changes)
    [(number, kind, when, who, address)] = light.warnings()
    assert (kind, when, who, address) == ("passwords", NOW // SECOND + 8, "root", "192.0.2.7")
    # It blinks, and a microphone does not change that.
    light.microphone.write_text("state: RUNNING\n")
    for state in ((1, 0, 0), (0, 0, 0), (1, 0, 0), (0, 0, 0)):
        light.bus.wait(lambda: light.leds() == state)
    light.changes.clear()
    assert light.call("Dismiss", GLib.Variant("(t)", (number,))) == ()
    light.bus.wait(lambda: light.changes)
    assert light.warnings() == []
    light.bus.wait(lambda: light.leds()[1] > 0)
    # Once more is no error.
    assert light.call("Dismiss", GLib.Variant("(t)", (number,))) == ()


def test_a_new_device_warns_once(light):
    # In the log from before it first ran: it belongs here.
    light.says(SSHD, login("192.0.2.7"), BEFORE)
    light.says(SSHD, login("192.0.2.7"), NOW)
    light.says(SSHD, login("192.0.2.8", "SHA256:two"), NOW + SECOND)
    light.bus.wait(lambda: light.changes)
    assert [(w[1], w[3], w[4]) for w in light.warnings()] == [("newDevice", "ann", "192.0.2.8")]


def test_started_again_it_does_not_say_the_same_twice(light):
    light.says(SSHD, login("192.0.2.8"), NOW)
    light.bus.wait(lambda: light.changes)
    assert light.stop() == 0
    assert light.leds() == (0, 0, 0)
    light.start()
    light.says(SSHD, login("192.0.2.8"), NOW + SECOND)
    light.says(SSHD, login("192.0.2.9", "SHA256:three"), NOW + 2 * SECOND)
    light.bus.wait(lambda: light.warnings())
    assert [w[4] for w in light.warnings()] == ["192.0.2.9"]


def test_it_asks_journalctl_for_the_trusted_programs_alone(light):
    called = light.bus.root / "journalctl-was-called"
    light.bus.wait(called.exists)
    light.bus.wait(lambda: called.read_text().endswith("\n"))
    words = called.read_text().split()
    assert {"--follow", "--output=export"} <= set(words)
    assert f"_EXE={SSHD}" in words
    assert all(w.startswith(("--", "_EXE=/usr/")) for w in words)
    # The line of a wrong passcode, as the system service writes it.
    assert "_EXE=/usr/libexec/mfruitos-system" in words
    service = (SYSTEM / "src" / "service.c").read_text()
    assert '"the passcode of %s: %s"' in service and '"a wrong one"' in service


def test_it_ends_with_journalctl(light):
    """systemd starts both again."""
    light.bus.wait((light.bus.root / "journalctl-was-called").exists)
    subprocess.run(["pkill", "-P", str(light.process.pid)], check=True)
    assert light.process.wait(10) == 1
    light.bus.processes.remove(light.process)


# Every method is up to polkit ---------------------------------------------------

METHODS = {"GetWarnings": None, "Dismiss": GLib.Variant("(t)", (1,))}


def test_every_method_asks_polkit(light):
    interface = ElementTree.parse(REPO / "platform/dbus" / f"{INTERFACE}.xml").getroot().find("interface")
    annotated = {m.get("name"): {a.get("value") for a in m.findall("annotation")
                                 if a.get("name") == POLKIT_ANNOTATION} for m in interface.findall("method")}
    assert annotated == {name: {ACTION} for name in METHODS}
    for name, parameters in METHODS.items():
        light.bus.polkit({})
        light.bus.records("polkit.jsonl")
        assert light.call(name, parameters) == "org.freedesktop.DBus.Error.AccessDenied", name
        light.bus.polkit({ACTION: "password"})
        assert light.call(name, parameters) == "org.freedesktop.DBus.Error.InteractiveAuthorizationRequired", name
        assert {r["action"] for r in light.bus.records("polkit.jsonl")} == {ACTION}


def test_the_files_around_it_agree():
    policy = ElementTree.parse(SYSTEM / "org.mfruitos.light1.policy").getroot()
    [action] = policy.findall("action")
    assert action.get("id") == ACTION
    defaults = {d.tag: d.text for d in action.find("defaults")}
    assert defaults["allow_active"] == "yes"
    assert all(defaults[d].startswith("auth_admin") for d in ("allow_any", "allow_inactive"))
    conf = ElementTree.parse(SYSTEM / "org.mfruitos.Light1.conf").getroot()
    owners = [p.get("user") for p in conf.findall("policy") for a in p.findall("allow") if a.get("own") == NAME]
    assert owners == ["root"]
    unit = (SYSTEM / "mfruitos-light.service").read_text()
    assert f"BusName={NAME}\n" in unit and "\n[Install]" not in unit
    rules = (SYSTEM / "70-mfruitos-whisplay.rules").read_text()
    assert 'ENV{SYSTEMD_WANTS}+="mfruitos-light.service"' in rules
    # The shell finds the button by its mark.
    assert 'ENV{MFRUITOS_BUTTON}="1"' in rules
    assert '"MFRUITOS_BUTTON", "1"' in (REPO / "desktop/shell/src/hatbutton.cpp").read_text()
    overlay = (REPO / "packages/mfruitos-whisplay-drivers/controls.dtsi").read_text()
    for led in re.findall(r"whisplay:(?!button)\w+", rules):
        assert f'label = "{led}"' in overlay
    assert re.search(r"^\t\t\twhisplay-button \{$", overlay, re.M)
