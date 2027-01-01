"""The system bus's rule against PackageKit's SetHints
(platform/system/mfruitos-packagekit.conf), on a private bus that reads its
rules as Debian's system bus does: /usr/share/dbus-1/system.d, with
PackageKit's own file, then /etc/dbus-1/system.d.

PackageKit in Trixie takes a language from any caller, unchecked, and runs
code as root for it (GHSA-rrjq-gjgq-xvgj). SetHints is the only way to give it
one. A stand-in for PackageKit counts what reaches it; nothing here attacks
anything. Needs dbus-daemon and python3-gi, which the build container has.
"""

import getpass
import re
import shutil
import subprocess
import time
from pathlib import Path
from xml.etree import ElementTree

import pytest

gi = pytest.importorskip("gi")
from gi.repository import Gio, GLib  # noqa: E402

TOP = Path(__file__).resolve().parent.parent
SYSTEM = TOP / "platform" / "system"
RULE = SYSTEM / "mfruitos-packagekit.conf"
# As Debian Trixie's packagekit 1.3.1-1+deb13u1 installs it.
PACKAGEKITS_OWN = TOP / "tests" / "fixtures" / "packagekit" / "org.freedesktop.PackageKit.conf"
NAME = "org.freedesktop.PackageKit"
PATH = "/1_test"
TRANSACTION = "org.freedesktop.PackageKit.Transaction"
DENIED = "org.freedesktop.DBus.Error.AccessDenied"

# What counts of Debian's /usr/share/dbus-1/system.conf: a method call needs a
# rule that allows it, and the folders are read in this order.
BUS = """<!DOCTYPE busconfig PUBLIC "-//freedesktop//DTD D-BUS Bus Configuration 1.0//EN"
 "http://www.freedesktop.org/standards/dbus/1.0/busconfig.dtd">
<busconfig>
  <listen>unix:path={root}/bus</listen>
  <auth>EXTERNAL</auth>
  <policy context="default">
    <allow user="*"/>
    <deny own="*"/>
    <deny send_type="method_call"/>
    <allow send_type="signal"/>
    <allow send_requested_reply="true" send_type="method_return"/>
    <allow send_requested_reply="true" send_type="error"/>
    <allow receive_type="method_call"/>
    <allow receive_type="method_return"/>
    <allow receive_type="error"/>
    <allow receive_type="signal"/>
    <allow send_destination="org.freedesktop.DBus"/>
  </policy>
  <includedir>{root}/usr</includedir>
  <includedir>{root}/etc</includedir>
</busconfig>
"""


class Bus:
    """The bus, a stand-in for PackageKit on it, and a caller. This test's
    user stands for root to own the name, and for root in our rule if asked."""

    def __init__(self, root, rule=True, as_root=False):
        me = getpass.getuser()
        for folder in ("usr", "etc"):
            (root / folder).mkdir(parents=True)
        own = PACKAGEKITS_OWN.read_text()
        assert own.count('<policy user="root">') == 1
        # The same rights, but this user runs the stand-in.
        (root / "usr" / PACKAGEKITS_OWN.name).write_text(own.replace('user="root"', f'user="{me}"'))
        if rule:
            text = RULE.read_text()
            (root / "etc" / RULE.name).write_text(text.replace('user="root"', f'user="{me}"') if as_root else text)
        (root / "bus.conf").write_text(BUS.format(root=root))
        self.daemon = subprocess.Popen(["dbus-daemon", f"--config-file={root / 'bus.conf'}", "--nofork",
                                        "--nopidfile"], stderr=subprocess.DEVNULL)
        deadline = time.monotonic() + 10
        while not (root / "bus").exists():
            assert time.monotonic() < deadline and self.daemon.poll() is None, "dbus-daemon did not start"
            time.sleep(0.02)
        self.kit, self.caller = (Gio.DBusConnection.new_for_address_sync(
            f"unix:path={root / 'bus'}", Gio.DBusConnectionFlags.AUTHENTICATION_CLIENT
            | Gio.DBusConnectionFlags.MESSAGE_BUS_CONNECTION, None, None) for _ in range(2))
        self.reached = []
        self.kit.add_filter(self.heard)
        answer = self.kit.call_sync("org.freedesktop.DBus", "/", "org.freedesktop.DBus", "RequestName",
                                    GLib.Variant("(su)", (NAME, 0)), None, 0, 5000, None)
        assert answer.unpack() == (1,)

    def heard(self, connection, message, incoming):
        if incoming and message.get_message_type() == Gio.DBusMessageType.METHOD_CALL:
            self.reached.append(message.get_member())
            connection.send_message(Gio.DBusMessage.new_method_reply(message), Gio.DBusSendMessageFlags.NONE)
            return None
        return message

    def call(self, member, interface=TRANSACTION, body=None, destination=NAME):
        """The error's name, or None when it reached PackageKit."""
        message = Gio.DBusMessage.new_method_call(destination, PATH, interface, member)
        if body is not None:
            message.set_body(body)
        reply, _ = self.caller.send_message_with_reply_sync(message, Gio.DBusSendMessageFlags.NONE, 5000, None)
        return reply.get_error_name()

    def close(self):
        for connection in (self.kit, self.caller):
            connection.close_sync(None)
        self.daemon.terminate()
        self.daemon.wait(10)


@pytest.fixture
def bus(tmp_path):
    if shutil.which("dbus-daemon") is None:
        pytest.skip("needs dbus-daemon")
    made = []

    def make(**how):
        made.append(Bus(tmp_path / str(len(made)), **how))
        return made[-1]
    yield make
    for one in made:
        one.close()


HINTS = GLib.Variant("(as)", (["interactive=false", "background=false"],))


def test_without_the_rule_anyone_may(bus):
    # Why the rule is there: PackageKit's own file lets the call through.
    system = bus(rule=False)
    assert system.call("SetHints", body=HINTS) is None
    assert system.reached == ["SetHints"]


def test_nobody_but_root_gives_packagekit_hints(bus):
    system = bus()
    assert system.call("SetHints", body=HINTS) == DENIED
    # Nor by leaving out the interface, or by its name on the bus.
    assert system.call("SetHints", interface=None, body=HINTS) == DENIED
    assert system.call("SetHints", body=HINTS, destination=system.kit.get_unique_name()) == DENIED
    assert system.reached == []


def test_everything_else_reaches_packagekit(bus):
    system = bus()
    calls = ("Resolve", "InstallPackages", "UpdatePackages", "RemovePackages", "RefreshCache", "Cancel")
    for member in calls:
        assert system.call(member) is None, member
    assert system.call("CreateTransaction", interface=NAME) is None
    assert system.call("GetAll", interface="org.freedesktop.DBus.Properties") is None
    assert system.reached == [*calls, "CreateTransaction", "GetAll"]


def test_root_may(bus):
    system = bus(as_root=True)
    assert system.call("SetHints", body=HINTS) is None
    assert system.reached == ["SetHints"]


def test_the_rule_is_read_after_packagekits():
    """Files in one folder are read in no order that can be relied on, and
    the last rule wins. Debian's bus reads /etc after /usr/share."""
    cmake = (SYSTEM / "CMakeLists.txt").read_text()
    assert re.search(rf"install\(FILES {RULE.name}\s+DESTINATION \$\{{CMAKE_INSTALL_FULL_SYSCONFDIR\}}/dbus-1/system\.d\)",
                     cmake)
    contexts = [(p.get("context") or p.get("user"), [(rule.tag, dict(rule.attrib)) for rule in p])
                for p in ElementTree.parse(RULE).getroot()]
    call = {"send_destination": NAME, "send_interface": TRANSACTION, "send_member": "SetHints"}
    assert contexts == [("default", [("deny", call)]), ("root", [("allow", call)])]
