"""mfruitos-system (platform/system): org.mfruitos.System1 on the system bus.

The service is C, on GLib and GIO. It is built here with CMake as the
package builds it, and its unit tests (platform/system/tests/: running
raspi-config, the settings, the time zone, RestartNeeded, the interfaces
compiled in) run with ctest. Then it runs on a private bus that stands for
the system bus, started by D-Bus activation on the first call, as on a Pi,
and is driven with busctl and GDBus. Stand-ins take the place of what it
calls: raspi-config (platform/system/tests/raspi-config.sh), and polkit,
systemd-logind and systemd-timedated (fakepolkit.py), so the tests see whom it asks, what it does
with polkit's answer, and what it changes.

The task's check, a non-admin user gets a password prompt and an admin
succeeds, needs the real polkit and two users: tests/test_system_dpkg.py
runs it in the session test's container, and tests/device/system.sh on a
Pi.

Needs CMake, a C compiler and GLib's headers (libglib2.0-dev) to build it,
Python's GObject bindings (python3-gi), dbus-daemon, and busctl (systemd's
package). $MFRUITOS_SYSTEM_BUILD names a build folder to test instead of
building one (a build with sanitizers, say).
"""

import json
import os
import re
import shutil
import signal
import subprocess
import sys
import textwrap
import time
import xml.etree.ElementTree as ElementTree
from pathlib import Path

import pytest

gi = pytest.importorskip("gi")
gi.require_version("Gio", "2.0")
from gi.repository import Gio, GLib  # noqa: E402

REPO = Path(__file__).resolve().parent.parent
SYSTEM = REPO / "platform" / "system"
DBUS = REPO / "platform" / "dbus"
PACKAGE = REPO / "packages" / "mfruitos-system"

NAME = "org.mfruitos.System1"
PATH = "/org/mfruitos/System1"
SETTINGS = "org.mfruitos.System1.Settings"
POWER = "org.mfruitos.System1.Power"
STORAGE = "org.mfruitos.System1.Storage"
PASSCODE = "org.mfruitos.System1.Passcode"
PEOPLE = "org.mfruitos.System1.People"
PI_ACTION = "org.mfruitos.system1.raspberry-pi"
TIME_ACTION = "org.mfruitos.system1.set-time"
KEYBOARD_ACTION = "org.mfruitos.system1.set-keyboard"
CLEAR_ACTION = "org.mfruitos.system1.clear-packages"
USERS_ACTION = "org.mfruitos.system1.users"
CONFIRM_ACTION = "org.mfruitos.system1.confirm"

INVALID = "org.freedesktop.DBus.Error.InvalidArgs"
DENIED = "org.freedesktop.DBus.Error.AccessDenied"
INTERACTIVE = "org.freedesktop.DBus.Error.InteractiveAuthorizationRequired"
CANCELLED = "org.mfruitos.System1.Error.Cancelled"
FAILED = "org.freedesktop.DBus.Error.Failed"

# Who runs the tests, and the numbers of ann and bob (test_system's people).
ME = os.getuid()
OTHERS = [n for n in (1000, 1001, 1002) if n != ME][:2]

needs_busctl = pytest.mark.skipif(shutil.which("busctl") is None, reason="needs busctl (systemd)")


def write(path, text):
    path = Path(path)
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_text(textwrap.dedent(text).lstrip())
    return path


# The build ----------------------------------------------------------------------

@pytest.fixture(scope="session")
def build(tmp_path_factory):
    """A build folder of platform/system, with mfruitos-system and the unit
    tests in it."""
    given = os.environ.get("MFRUITOS_SYSTEM_BUILD")
    if given:
        return Path(given)
    if shutil.which("cmake") is None:
        pytest.skip("needs cmake")
    folder = tmp_path_factory.mktemp("system-build")
    configure = subprocess.run(["cmake", "-S", str(SYSTEM), "-B", str(folder), "-DCMAKE_BUILD_TYPE=RelWithDebInfo"],
                               capture_output=True, text=True)
    assert configure.returncode == 0, configure.stdout + configure.stderr
    built = subprocess.run(["cmake", "--build", str(folder), "-j", str(os.cpu_count() or 2)], capture_output=True,
                           text=True)
    output = built.stdout + built.stderr
    assert built.returncode == 0, output
    # It builds with -Wall -Wextra and no warnings.
    assert "warning:" not in output, output
    return folder


@pytest.fixture(scope="session")
def program(build):
    return build / "mfruitos-system"


def test_unit_tests_pass(build):
    result = subprocess.run(["ctest", "--test-dir", str(build), "--output-on-failure"], capture_output=True,
                            text=True, timeout=300)
    assert result.returncode == 0, result.stdout + result.stderr
    assert "100% tests passed" in result.stdout
    for name in ("raspi", "settings", "timezone", "clock", "boot", "firmware", "packages", "passcode", "keys", "keyring",
                 "people", "restart", "service", "wifi", "light", "guard"):
        assert f" {name} " in result.stdout, name


def test_every_source_file_is_built():
    cmake = (SYSTEM / "CMakeLists.txt").read_text()
    listed = set(re.findall(r"\bsrc/(\w+\.[ch])\b", cmake))
    assert listed | {"main.c"} == {p.name for p in (SYSTEM / "src").glob("*.[ch]")}
    tests = re.search(r"foreach\(name ([^)]*)\)", cmake).group(1).split()
    assert sorted(f"test-{t}.c" for t in tests) == sorted(p.name for p in (SYSTEM / "tests").glob("test-*.c"))


def test_version_is_the_packages(program):
    cmake = (SYSTEM / "CMakeLists.txt").read_text()
    version = re.search(r"project\(mfruitos-system VERSION (\S+) ", cmake).group(1)
    changelog = (PACKAGE / "debian" / "changelog").read_text().splitlines()[0]
    assert changelog.startswith(f"mfruitos-system ({version}) "), changelog
    result = subprocess.run([str(program), "--version"], capture_output=True, text=True, timeout=10)
    assert result.stdout == f"mfruitos-system {version}\n"


# The interface, bus, unit and polkit files ------------------------------------------------

def interfaces():
    infos = {}
    for name in (SETTINGS, POWER, STORAGE, PASSCODE, PEOPLE):
        node = Gio.DBusNodeInfo.new_for_xml((DBUS / f"{name}.xml").read_text())
        infos[name] = node.lookup_interface(name)
        assert infos[name] is not None, name
    return infos


def test_interface_files_name_their_interfaces():
    infos = interfaces()
    assert sorted(m.name for m in infos[SETTINGS].methods) == ["Get", "GetAll", "ListTimezones", "Set", "SetTime"]
    assert sorted(s.name for s in infos[SETTINGS].signals) == ["Changed"]
    assert sorted(m.name for m in infos[POWER].methods) == ["GetThrottled", "PowerOff", "Reboot"]
    assert [(p.name, p.signature) for p in infos[POWER].properties] == [("RestartNeeded", "as")]
    assert sorted(m.name for m in infos[STORAGE].methods) == ["ClearPackages"]
    assert sorted(m.name for m in infos[PASSCODE].methods) == ["Check", "Confirm", "Open", "Remove", "Renew",
                                                                 "Set", "Try"]
    assert sorted(m.name for m in infos[PEOPLE].methods) == ["Add", "Delete", "List", "SetAdministrator", "SetName",
                                                             "SetPassword"]
    # The settings the file describes are the service's.
    text = (DBUS / f"{SETTINGS}.xml").read_text()
    for setting in ("hostname", "timezone", "networkTime", "keyboardLayout", "i2c", "spi", "serial", "camera", "ssh",
                    "vnc", "bootTo", "autologin", "panelRotation", "wifiCountry"):
        assert re.search(rf"^    {setting} +[bs] ", text, re.M), setting


def test_activation_bus_policy_and_unit_files():
    activation = GLib.KeyFile()
    activation.load_from_file(str(SYSTEM / "org.mfruitos.System1.service"), GLib.KeyFileFlags.NONE)
    assert activation.get_string("D-BUS Service", "Name") == NAME
    assert activation.get_string("D-BUS Service", "Exec") == "/usr/libexec/mfruitos-system"
    # A system bus service needs a user to run as, and its unit.
    assert activation.get_string("D-BUS Service", "User") == "root"
    assert activation.get_string("D-BUS Service", "SystemdService") == "mfruitos-system.service"

    # Without a policy, it could not own its name on the system bus: root
    # may, and anyone may call it.
    policy = ElementTree.parse(SYSTEM / "org.mfruitos.System1.conf").getroot()
    rules = {(p.get("user") or p.get("context")): [(a.tag, dict(a.attrib)) for a in p] for p in policy}
    assert ("allow", {"own": NAME}) in rules["root"]
    assert rules["default"] == [("allow", {"send_destination": NAME})]
    assert not any("own" in attributes for _, attributes in rules["default"])

    unit = (SYSTEM / "mfruitos-system.service").read_text()
    for line in ("Type=dbus", f"BusName={NAME}", "ExecStart=/usr/libexec/mfruitos-system",
                 "RuntimeDirectory=mfruitos-system", "RuntimeDirectoryPreserve=yes"):
        assert f"\n{line}\n" in unit, line
    assert "\n[Install]" not in unit  # D-Bus starts it


def test_polkit_actions():
    policy = ElementTree.parse(SYSTEM / "org.mfruitos.system1.policy").getroot()
    actions = {}
    for action in policy.iter("action"):
        defaults = action.find("defaults")
        actions[action.get("id")] = tuple(defaults.find(k).text for k in ("allow_any", "allow_inactive",
                                                                          "allow_active"))
        assert action.find("description").text
        # The desktop's password prompt shows it as it is.
        assert re.fullmatch(r"A password is needed to [^.]+\.", action.find("message").text)
    admin = ("auth_admin_keep",) * 3
    assert actions == {
        "org.mfruitos.system1.set-hostname": admin,
        "org.mfruitos.system1.set-timezone": admin,
        "org.mfruitos.system1.set-time": admin,
        KEYBOARD_ACTION: admin,
        "org.mfruitos.system1.raspberry-pi": admin,
        "org.mfruitos.system1.clear-packages": admin,
        # Every time: no one adds or deletes people with a password typed for
        # something else.
        USERS_ACTION: ("auth_admin",) * 3,
        # Their own password, whoever they are, each time.
        CONFIRM_ACTION: ("auth_self",) * 3,
        # As systemd-logind: anyone at the screen may restart.
        "org.mfruitos.system1.power": ("auth_admin_keep", "auth_admin_keep", "yes"),
    }
    # Every action the service asks for is here.
    settings = (SYSTEM / "src" / "settings.c").read_text() + (SYSTEM / "src" / "service.c").read_text()
    asked = {"org.mfruitos.system1." + a for a in re.findall(r'SYSTEM_ACTION "([a-z-]+)"', settings)}
    asked.add(PI_ACTION)
    assert asked == set(actions)


def test_polkit_rule_lets_administrators_at_the_screen_go_ahead():
    """With everything but clearing the downloaded packages: Settings says
    that it asks for a password, so it does."""
    rule = (SYSTEM / "org.mfruitos.system1.rules").read_text()
    code = "\n".join(line for line in rule.splitlines() if not line.startswith("//"))
    assert 'action.id.indexOf("org.mfruitos.system1.") == 0' in code
    for condition in ("subject.local", "subject.active", 'subject.isInGroup("sudo")'):
        assert condition in code
    assert 'action.id != "org.mfruitos.system1.clear-packages"' in code
    assert f'action.id != "{USERS_ACTION}"' in code
    assert f'action.id != "{CONFIRM_ACTION}"' in code
    assert code.count("polkit.Result.YES") == 1 and "polkit.Result.NO" not in code
    if shutil.which("node"):
        # The rule as polkit runs it, with a stand-in for polkit.
        script = """
            let rules = [];
            const polkit = {Result: {YES: "yes"}, addRule: (f) => rules.push(f)};
            %s
            const ask = (id, local, active, groups) => rules[0]({id: id},
                {local: local, active: active, isInGroup: (g) => groups.includes(g)});
            console.log(JSON.stringify([
                ask("org.mfruitos.system1.raspberry-pi", true, true, ["sudo"]),
                ask("org.mfruitos.system1.power", true, true, ["sudo", "users"]),
                ask("org.mfruitos.system1.raspberry-pi", false, true, ["sudo"]),
                ask("org.mfruitos.system1.raspberry-pi", true, false, ["sudo"]),
                ask("org.mfruitos.system1.raspberry-pi", true, true, ["users"]),
                ask("org.mfruitos.system1.clear-packages", true, true, ["sudo"]),
                ask("org.mfruitos.system1.confirm", true, true, ["sudo"]),
                ask("org.mfruitos.system1.users", true, true, ["sudo"]),
                ask("org.freedesktop.login1.reboot", true, true, ["sudo"])]));
        """ % rule
        result = subprocess.run(["node", "-e", script], capture_output=True, text=True, timeout=30)
        assert json.loads(result.stdout) == ["yes", "yes"] + [None] * 7, result.stderr


def test_polkit_rule_lets_administrators_at_the_screen_install():
    rule = (SYSTEM / "org.mfruitos.packages.rules").read_text()
    # Whole names, so that nothing like package-install-untrusted slips in.
    allowed = set(re.findall(r'action\.id == "([^"]+)"', rule))
    assert allowed == {f"org.freedesktop.packagekit.{name}"
                       for name in ("package-install", "package-remove", "system-update")}
    assert "indexOf" not in rule and rule.count("polkit.Result.YES") == 1
    # Never less than PackageKit's own policy asks for.
    assert set(re.findall(r"polkit\.Result\.(\w+)", rule)) == {"YES", "AUTH_ADMIN_KEEP"}
    assert "org.mfruitos.packages.rules" in (SYSTEM / "CMakeLists.txt").read_text()
    if not shutil.which("node"):
        pytest.skip("node is not here to run the rule")
    script = """
        let rules = [];
        const polkit = {Result: {YES: "yes", AUTH_ADMIN_KEEP: "keep"}, addRule: (f) => rules.push(f)};
        %s
        const ask = (name, local, active, groups) => rules[0]({id: "org.freedesktop.packagekit." + name},
            {local: local, active: active, isInGroup: (g) => groups.includes(g)}) || "";
        console.log(JSON.stringify([
            ...["package-install", "package-remove", "system-update"].map(n => ask(n, true, true, ["sudo"])),
            ask("package-install", false, true, ["sudo"]),
            ask("package-remove", true, false, ["sudo"]),
            ask("system-update", true, true, ["users"]),
            // mFruit Store asks polkit before PackageKit does: the password
            // for a removal has to last until then, as for the others.
            ask("package-remove", true, true, ["users"]),
            ask("package-remove", false, true, ["users"]),
            ...["package-install-untrusted", "package-downgrade", "system-sources-configure",
                "system-trust-signing-key", "repair-system"].map(n => ask(n, true, true, ["sudo"]))]));
    """ % rule
    result = subprocess.run(["node", "-e", script], capture_output=True, text=True, timeout=30)
    assert json.loads(result.stdout) == ["yes"] * 3 + [""] * 3 + ["keep"] + [""] * 6, result.stderr


# The service on a private system bus ------------------------------------------------

BUS_CONFIG = """<!DOCTYPE busconfig PUBLIC "-//freedesktop//DTD D-BUS Bus Configuration 1.0//EN"
 "http://www.freedesktop.org/standards/dbus/1.0/busconfig.dtd">
<busconfig>
  <listen>unix:path={socket}</listen>
  <auth>EXTERNAL</auth>
  <servicedir>{services}</servicedir>
  <policy context="default">
    <allow send_destination="*" eavesdrop="true"/>
    <allow eavesdrop="true"/>
    <allow own="*"/>
  </policy>
</busconfig>
"""
# The stand-in's state: a Pi as Raspberry Pi OS leaves it.
STATE = {"i2c": "1", "spi": "1", "serial_hw": "1", "serial_cons": "0", "camera": "0", "ssh": "0", "vnc": "1",
         "hostname": "raspberrypi", "wifi_country": ""}
ZONES = ("Europe/London", "Australia/Sydney", "America/New_York", "Etc/UTC")


class SystemBus:
    """A private bus that stands for the system bus, whose activatable
    services include mfruitos-system from the build; the raspi-config,
    polkit and logind stand-ins; and a client that keeps the signals it
    hears."""

    def __init__(self, root, program, idle=0, raspi_config=True, env=None):
        self.root = root
        self.tools = root / "tools"
        self.state = self.tools / "state"
        self.sysroot = root / "sysroot"
        self.run = root / "run"
        self.socket = root / "bus"
        self.address = f"unix:path={self.socket}"
        self.processes = []
        self.tools.mkdir(parents=True)
        shutil.copy(SYSTEM / "tests" / "raspi-config.sh", self.tools / "raspi-config")
        write(self.tools / "vcgencmd", """
            #!/bin/sh
            [ "$*" = get_throttled ] || exit 2
            cat "$(dirname "$0")/throttled"
            """).chmod(0o755)
        # apt-get, which notes how it was called.
        write(self.tools / "apt-get", """
            #!/bin/sh
            here=$(dirname "$0")
            echo "$*" >>"$here/apt-calls"
            if [ -e "$here/apt-fails" ]; then cat "$here/apt-fails" >&2; exit 100; fi
            """).chmod(0o755)
        # setupcon, which notes the same.
        write(self.tools / "setupcon", f"""
            #!/bin/sh
            echo "$*" >>"{root}/setupcon"
            """).chmod(0o755)
        write(self.sysroot / "usr/share/X11/xkb/rules/evdev.lst",
              "! layout\n  us              English (US)\n  gb              English (UK)\n\n"
              "! variant\n  dvorak          us: English (Dvorak)\n")
        for name, value in STATE.items():
            write(self.state / name, value + "\n" if value else "")
        for zone in ZONES:
            write(self.sysroot / "usr/share/zoneinfo" / zone, "TZif2\n")
        write(self.sysroot / "usr/share/zoneinfo/zone1970.tab",
              "#codes\tcoordinates\tTZ\tcomments\n"
              "GB,GG,IM,JE\t+513030-0000731\tEurope/London\n"
              "AU\t-3352+15113\tAustralia/Sydney\tNew South Wales (most areas)\n"
              "US\t+404251-0740023\tAmerica/New_York\tEastern (most areas)\n")
        write(self.sysroot / "etc/passwd", """
            root:x:0:0:root:/root:/bin/bash
            _greetd:x:990:990::/var/lib/greetd:/usr/sbin/nologin
            ann:x:1000:1000:Ann,,,:/home/ann:/bin/bash
            """)
        # gpasswd, which puts people into groups and out of them.
        write(self.tools / "gpasswd", f"""
            #!/bin/sh
            echo "$*" >>"{root}/gpasswd"
            if [ -e "{root}/gpasswd-fails" ]; then echo "gpasswd: no" >&2; exit 1; fi
            """).chmod(0o755)
        # The VNC server is installed.
        write(self.sysroot / "usr/bin/wayvnc", "")
        (self.sysroot / "etc/localtime").symlink_to("/usr/share/zoneinfo/Europe/London")
        services = root / "services"
        write(services / f"{NAME}.service", f"""
            [D-BUS Service]
            Name={NAME}
            Exec={program} --debug --idle={idle}
            """)
        (root / "bus.conf").write_text(BUS_CONFIG.format(socket=self.socket, services=services))
        # What D-Bus hands mfruitos-system when it starts it.
        self.env = {
            "PATH": os.environ.get("PATH", "/usr/bin:/bin"),
            "HOME": str(root),
            "LANG": "C.UTF-8",
            "DBUS_SYSTEM_BUS_ADDRESS": self.address,
            "MFRUITOS_SYSTEM_RASPI_CONFIG": str(self.tools / ("raspi-config" if raspi_config else "missing")),
            "MFRUITOS_SYSTEM_ROOT": str(self.sysroot),
            "MFRUITOS_SYSTEM_APT_GET": str(self.tools / "apt-get"),
            "MFRUITOS_SYSTEM_VCGENCMD": str(self.tools / "vcgencmd"),
            "MFRUITOS_SYSTEM_SETUPCON": str(self.tools / "setupcon"),
            "MFRUITOS_SYSTEM_GPASSWD": str(self.tools / "gpasswd"),
            "RUNTIME_DIRECTORY": str(self.run),
        }
        self.env.update(env or {})
        # For a build with sanitizers.
        self.env.update({k: v for k, v in os.environ.items() if k in ("ASAN_OPTIONS", "UBSAN_OPTIONS")})
        self.log = root / "bus.log"
        self.spawn(["dbus-daemon", f"--config-file={root / 'bus.conf'}", "--nofork", "--nopidfile"])
        self.connection = None
        self.wait(self.listens)
        self.signals = []
        self.connection.signal_subscribe(None, None, None, PATH, None, Gio.DBusSignalFlags.NONE, self.heard)
        self.spawn([sys.executable, str(Path(__file__).parent / "fakepolkit.py"), str(root)])
        self.wait(lambda: all(self.has_owner(f"org.freedesktop.{n}") for n in ("PolicyKit1", "login1", "timedate1",
                                                                           "systemd1", "Accounts")))

    def connect(self):
        return Gio.DBusConnection.new_for_address_sync(
            self.address, Gio.DBusConnectionFlags.AUTHENTICATION_CLIENT
            | Gio.DBusConnectionFlags.MESSAGE_BUS_CONNECTION, None, None)

    def listens(self):
        """Its socket is there a moment before anybody may connect."""
        try:
            self.connection = self.connect()
        except GLib.Error:
            return False
        return True

    def spawn(self, argv):
        log = open(self.log, "a")
        self.processes.append(subprocess.Popen(argv, env=self.env, stdout=log, stderr=log))
        log.close()

    def heard(self, connection, sender, path, interface, name, parameters):
        self.signals.append((interface, name, parameters.unpack()))

    def pump(self):
        while GLib.MainContext.default().iteration(False):
            pass

    def wait(self, predicate, seconds=10):
        deadline = time.monotonic() + seconds
        while time.monotonic() < deadline:
            self.pump()
            if predicate():
                return True
            time.sleep(0.02)
        raise AssertionError(f"timed out; the bus's log:\n{self.log.read_text()[-4000:]}")

    def has_owner(self, name):
        reply = self.connection.call_sync("org.freedesktop.DBus", "/org/freedesktop/DBus", "org.freedesktop.DBus",
                                          "NameHasOwner", GLib.Variant("(s)", (name,)), None,
                                          Gio.DBusCallFlags.NONE, -1, None)
        return reply.unpack()[0]

    def owner(self, name):
        reply = self.connection.call_sync("org.freedesktop.DBus", "/org/freedesktop/DBus", "org.freedesktop.DBus",
                                          "GetNameOwner", GLib.Variant("(s)", (name,)), None,
                                          Gio.DBusCallFlags.NONE, -1, None)
        return reply.unpack()[0]

    def busctl(self, *args, check=True, interactive=True, timeout=30):
        """busctl --system call on the private bus, its reply as JSON."""
        result = subprocess.run(["busctl", "--system", "--json=short",
                                 f"--allow-interactive-authorization={'yes' if interactive else 'no'}",
                                 "call", NAME, PATH, *args],
                                env={"PATH": self.env["PATH"], "DBUS_SYSTEM_BUS_ADDRESS": self.address},
                                capture_output=True, text=True, timeout=timeout)
        if check:
            assert result.returncode == 0, (args, result.stderr, self.log.read_text()[-3000:])
            return json.loads(result.stdout)["data"] if result.stdout.strip() else []
        return result

    def call(self, interface, method, parameters=None, interactive=False):
        """The method's reply, unpacked, or the D-Bus error's name and
        message."""
        flags = Gio.DBusCallFlags.ALLOW_INTERACTIVE_AUTHORIZATION if interactive else Gio.DBusCallFlags.NONE
        try:
            reply = self.connection.call_sync(NAME, PATH, interface, method, parameters, None, flags, 30000, None)
        except GLib.Error as error:
            name = Gio.DBusError.get_remote_error(error)
            return name, error.message.removeprefix(f"GDBus.Error:{name}: ")
        return reply.unpack()

    def set(self, name, value, interactive=False):
        return self.call(SETTINGS, "Set", GLib.Variant("(sv)", (name, value)), interactive)

    def stop_service(self):
        """Ends mfruitos-system, as systemd would, if it runs."""
        if not self.has_owner(NAME):
            return
        pid = self.connection.call_sync("org.freedesktop.DBus", "/org/freedesktop/DBus", "org.freedesktop.DBus",
                                        "GetConnectionUnixProcessID", GLib.Variant("(s)", (NAME,)), None,
                                        Gio.DBusCallFlags.NONE, -1, None).unpack()[0]
        os.kill(pid, signal.SIGTERM)
        self.wait(lambda: not self.has_owner(NAME))

    def restart_needed(self):
        reply = self.connection.call_sync(NAME, PATH, "org.freedesktop.DBus.Properties", "Get",
                                          GLib.Variant("(ss)", (POWER, "RestartNeeded")), None,
                                          Gio.DBusCallFlags.NONE, -1, None)
        return reply.unpack()[0]

    def polkit(self, answers, password=None):
        (self.root / "polkit.json").write_text(json.dumps(answers))
        if password is None:
            (self.root / "password").unlink(missing_ok=True)
        else:
            (self.root / "password").write_text(password)

    def records(self, name):
        path = self.root / name
        records = [json.loads(line) for line in path.read_text().splitlines()] if path.exists() else []
        path.unlink(missing_ok=True)
        return records

    def stand_in(self, name):
        path = self.state / name
        return path.read_text().strip() if path.exists() else None

    def calls(self):
        """The stand-in's calls since the last time, as (SUDO_USER, the
        arguments after nonint)."""
        path = self.tools / "calls"
        calls = [tuple(line.split(" nonint ", 1)) for line in path.read_text().splitlines()] if path.exists() else []
        path.unlink(missing_ok=True)
        return calls

    def apt_calls(self):
        """The arguments apt-get was called with since the last time."""
        path = self.tools / "apt-calls"
        calls = path.read_text().splitlines() if path.exists() else []
        path.unlink(missing_ok=True)
        return calls

    def close(self):
        for process in reversed(self.processes):
            process.terminate()
            try:
                process.wait(10)
            except subprocess.TimeoutExpired:
                process.kill()
        # D-Bus started mfruitos-system; it ends when its bus does.
        time.sleep(0.2)


@pytest.fixture(scope="module")
def bus(tmp_path_factory, program):
    if shutil.which("dbus-daemon") is None:
        pytest.skip("needs dbus-daemon")
    b = SystemBus(tmp_path_factory.mktemp("system"), program)
    yield b
    b.close()


@pytest.fixture
def system(bus):
    """The bus, with polkit saying yes to everything, the stand-in as a
    fresh Pi just started (no service running, nothing waiting for a
    restart), and the records emptied."""
    bus.stop_service()
    (bus.run / "restart-needed").unlink(missing_ok=True)
    bus.polkit({a: "yes" for a in ("org.mfruitos.system1.set-hostname", "org.mfruitos.system1.set-timezone",
                                   TIME_ACTION, KEYBOARD_ACTION, PI_ACTION, "org.mfruitos.system1.power")})
    for path in bus.state.iterdir():
        path.unlink()
    for name, value in STATE.items():
        write(bus.state / name, value + "\n" if value else "")
    localtime = bus.sysroot / "etc/localtime"
    localtime.unlink()
    localtime.symlink_to("/usr/share/zoneinfo/Europe/London")
    shutil.rmtree(bus.sysroot / "etc/systemd", ignore_errors=True)
    shutil.rmtree(bus.sysroot / "var/lib/mfruitos-passcode", ignore_errors=True)
    for name in ("polkit.jsonl", "logind.jsonl", "timedate.jsonl", "timedate.json", "timedate-refuses",
                 "timedate-ignores", "systemd.jsonl", "default-target", "systemd-refuses"):
        (bus.root / name).unlink(missing_ok=True)
    (bus.tools / "calls").unlink(missing_ok=True)
    (bus.tools / "order").unlink(missing_ok=True)
    (bus.tools / "apt-calls").unlink(missing_ok=True)
    (bus.tools / "apt-fails").unlink(missing_ok=True)
    bus.signals.clear()
    return bus


def unpack(value):
    return {k: v["data"] for k, v in value.items()}


@needs_busctl
def test_busctl_reads_every_setting(system):
    began = time.monotonic()
    values, errors = system.busctl(SETTINGS, "GetAll")
    print(f"GetAll, with D-Bus starting the service: {(time.monotonic() - began) * 1000:.0f} ms")
    assert errors == {}
    assert unpack(values) == {"hostname": "raspberrypi", "timezone": "Europe/London", "networkTime": True,
                              "keyboardLayout": "us", "i2c": False, "spi": False,
                              "serial": "off", "camera": True, "ssh": True, "vnc": False,
                              "bootTo": "desktop", "autologin": "", "panelRotation": "0", "wifiCountry": ""}
    assert system.busctl(SETTINGS, "Get", "s", "i2c") == [{"type": "b", "data": False}]
    assert system.busctl(SETTINGS, "Get", "s", "hostname") == [{"type": "s", "data": "raspberrypi"}]
    # Reading asks no one, and changes nothing.
    assert system.records("polkit.jsonl") == []
    assert all(call.startswith("get_") for _, call in system.calls())


def test_reading_all_is_quick(system):
    # Each setting is read in a thread of its own: slow raspi-config calls
    # take no longer together than the slowest alone.
    for name in ("get_i2c", "get_spi", "get_ssh", "get_hostname"):
        write(system.state / f"slow-{name}", "0.5")
    began = time.monotonic()
    values, errors = system.call(SETTINGS, "GetAll")
    took = time.monotonic() - began
    assert errors == {} and values["i2c"] is False
    assert took < 1.5, took


def test_a_setting_that_cannot_be_read(system):
    write(system.state / "fail-get_vnc", "systemctl: not found")
    write(system.state / "print-get_spi", "maybe")
    values, errors = system.call(SETTINGS, "GetAll")
    assert errors == {"vnc": "raspi-config nonint get_vnc failed with exit status 1: systemctl: not found",
                      "spi": "raspi-config nonint get_spi printed 'maybe', not 0 or 1"}
    assert "vnc" not in values and "spi" not in values and values["ssh"] is True
    assert system.call(SETTINGS, "Get", GLib.Variant("(s)", ("vnc",)))[0] == FAILED


def test_reading_errors(system):
    assert system.call(SETTINGS, "Get", GLib.Variant("(s)", ("boot",))) == (INVALID, "no setting named 'boot'")
    # D-Bus checks the arguments against the interface file.
    assert system.call(SETTINGS, "Get", GLib.Variant("(i)", (1,)))[0] == INVALID


def test_list_timezones(system):
    [zones] = system.call(SETTINGS, "ListTimezones")
    assert zones == ["America/New_York", "Australia/Sydney", "Etc/UTC", "Europe/London"]


@needs_busctl
def test_busctl_changes_a_setting(system):
    assert system.busctl(SETTINGS, "Set", "sv", "i2c", "b", "true") == [True]
    assert system.stand_in("i2c") == "0"
    assert system.busctl(SETTINGS, "Get", "s", "i2c") == [{"type": "b", "data": True}]
    # raspi-config ran as for the person who asked, as `sudo raspi-config`.
    me = subprocess.run(["id", "-un"], capture_output=True, text=True).stdout.strip()
    assert (me, "do_i2c 0") in system.calls()
    [asked] = system.records("polkit.jsonl")
    assert asked["action"] == PI_ACTION and asked["subject"][0] == "system-bus-name"
    # busctl allows interactive authorization: polkit may ask for a password.
    assert asked["flags"] == 1


def test_a_change_is_announced(system):
    assert system.set("ssh", GLib.Variant("b", False)) == (False,)
    system.wait(lambda: (SETTINGS, "Changed", ({"ssh": False},)) in system.signals)
    [asked] = system.records("polkit.jsonl")
    # polkit is asked about the caller, by its name on the bus, not to ask
    # for a password, as the call did not allow it.
    assert asked == {"subject": ["system-bus-name", {"name": system.connection.get_unique_name()}],
                     "action": PI_ACTION, "flags": 0, "asked": False}
    # Setting the value it has changes nothing and announces nothing.
    system.signals.clear()
    system.calls()
    assert system.set("ssh", GLib.Variant("b", False)) == (False,)
    assert not [c for _, c in system.calls() if c.startswith("do_")]
    system.pump()
    assert not [s for s in system.signals if s[1] == "Changed"]


def test_each_setting_changes(system):
    for name, value, function, after in (
            ("hostname", GLib.Variant("s", "kitchen-pi"), "do_hostname kitchen-pi", "kitchen-pi"),
            ("spi", GLib.Variant("b", True), "do_spi 0", True),
            ("serial", GLib.Variant("s", "port"), "do_serial_cons 1", "port"),
            ("camera", GLib.Variant("b", False), "do_camera 1", False),
            ("vnc", GLib.Variant("b", True), "do_vnc 0", True),
            ("wifiCountry", GLib.Variant("s", "au"), "do_wifi_country AU", "AU"),
            ("timezone", GLib.Variant("s", "Australia/Sydney"), "do_change_timezone Australia/Sydney",
             "Australia/Sydney")):
        reply = system.set(name, value)
        assert isinstance(reply, tuple) and len(reply) == 1 and isinstance(reply[0], bool), (name, reply)
        assert function in [c for _, c in system.calls()], name
        assert system.call(SETTINGS, "Get", GLib.Variant("(s)", (name,))) == (after,), name
    assert os.readlink(system.sysroot / "etc/localtime") == "/usr/share/zoneinfo/Australia/Sydney"
    actions = [r["action"] for r in system.records("polkit.jsonl")]
    assert actions == ["org.mfruitos.system1.set-hostname"] + [PI_ACTION] * 5 + ["org.mfruitos.system1.set-timezone"]


def test_what_the_computer_starts_to(system):
    system.call(SETTINGS, "Get", GLib.Variant("(s)", ("bootTo",)))
    system.signals.clear()
    # It matters at the next start: nothing asks for a restart now.
    assert system.set("bootTo", GLib.Variant("s", "console")) == (False,)
    [asked] = system.records("systemd.jsonl")
    assert (asked["method"], asked["arguments"]) == ("SetDefaultTarget", ["multi-user.target", True])
    assert [r["action"] for r in system.records("polkit.jsonl")] == [PI_ACTION]
    assert system.call(SETTINGS, "Get", GLib.Variant("(s)", ("bootTo",))) == ("console",)
    system.wait(lambda: (SETTINGS, "Changed", ({"bootTo": "console"},)) in system.signals)
    assert system.restart_needed() == []
    assert system.set("bootTo", GLib.Variant("s", "desktop")) == (False,)
    assert (system.root / "default-target").read_text() == "graphical.target\n"

    (system.root / "systemd-refuses").write_text("Read-only file system")
    assert system.set("bootTo", GLib.Variant("s", "console")) == (FAILED, "systemd refused: Read-only file system")
    # Another target, set by hand, is neither: it cannot be read, and the
    # others can.
    (system.root / "default-target").write_text("rescue.target\n")
    values, errors = system.call(SETTINGS, "GetAll")
    assert errors == {"bootTo": "the computer starts to rescue.target, neither the desktop nor the console"}
    assert values["ssh"] is True


def test_automatic_login(system):
    dropin = system.sysroot / "etc/systemd/system/getty@tty1.service.d/autologin.conf"
    assert system.set("autologin", GLib.Variant("s", "ann")) == (False,)
    assert "--autologin ann " in dropin.read_text()
    assert ("ann", "do_autologin 1") in system.calls()
    assert [r["action"] for r in system.records("polkit.jsonl")] == [PI_ACTION]
    assert system.call(SETTINGS, "Get", GLib.Variant("(s)", ("autologin",))) == ("ann",)
    assert system.restart_needed() == []
    for name in ("root", "_greetd", "nobody-here", "ann\n"):
        assert system.set("autologin", GLib.Variant("s", name)) == (INVALID, f"'{name}' is not a person who can log in")
    assert system.set("autologin", GLib.Variant("s", "")) == (False,)
    assert not dropin.exists()


def test_the_built_in_screen_turned_at_the_start(system):
    line = system.sysroot / "boot/firmware/cmdline.txt"
    line.parent.mkdir(parents=True)
    line.write_text("console=tty1 root=PARTUUID=1-02 rootwait quiet splash\n")
    turned = GLib.Variant("s", "270")
    assert system.set("panelRotation", turned) == (FAILED, "no built-in screen is connected")
    panel = system.sysroot / "sys/class/drm/card1-DSI-1"
    panel.mkdir(parents=True)
    (panel / "status").write_text("connected\n")
    assert system.set("panelRotation", turned) == (False,)
    assert line.read_text() == ("console=tty1 root=PARTUUID=1-02 rootwait quiet splash "
                                "video=DSI-1:panel_orientation=right_side_up\n")
    assert system.call(SETTINGS, "Get", GLib.Variant("(s)", ("panelRotation",))) == ("270",)
    assert system.restart_needed() == []
    assert {r["action"] for r in system.records("polkit.jsonl")} == {PI_ACTION}
    asked = len(system.records("polkit.jsonl"))
    assert system.set("panelRotation", GLib.Variant("s", "45"))[0] == INVALID
    assert len(system.records("polkit.jsonl")) == asked


def test_the_keyboard_layout_of_the_login_screen(system):
    """Two lines of the file that the login screen and the session read, and
    the console's own copy for the next start."""
    keyboard = system.sysroot / "etc/default/keyboard"
    keyboard.parent.mkdir(parents=True, exist_ok=True)
    keyboard.write_text('XKBMODEL="pc105"\nXKBLAYOUT="gb"\nXKBVARIANT=""\nXKBOPTIONS=""\n\nBACKSPACE="guess"\n')
    get = GLib.Variant("(s)", ("keyboardLayout",))
    assert system.call(SETTINGS, "Get", get) == ("gb",)
    assert system.set("keyboardLayout", GLib.Variant("s", "us+dvorak")) == (False,)
    assert keyboard.read_text() == ('XKBMODEL="pc105"\nXKBLAYOUT="us"\nXKBVARIANT="dvorak"\nXKBOPTIONS=""\n\n'
                                    'BACKSPACE="guess"\n')
    assert system.call(SETTINGS, "Get", get) == ("us+dvorak",)
    assert (system.root / "setupcon").read_text() == "--save-only -k\n"
    assert system.restart_needed() == []
    assert [r["action"] for r in system.records("polkit.jsonl")] == [KEYBOARD_ACTION]
    system.wait(lambda: (SETTINGS, "Changed", ({"keyboardLayout": "us+dvorak"},)) in system.signals)
    # Not one of the list: nobody is asked, and nothing of it reaches the file.
    for name in ("", "nowhere", "us+nowhere", 'us"\nA="b', "us,au"):
        assert system.set("keyboardLayout", GLib.Variant("s", name)) == (INVALID, f"'{name}' is not a keyboard layout")
    assert system.records("polkit.jsonl") == []
    assert "nowhere" not in keyboard.read_text()


def test_values_are_checked_before_anyone_is_asked(system):
    for name, value, message in (
            ("i2c", GLib.Variant("s", "on"), "i2c takes a value of type b, not s"),
            ("serial", GLib.Variant("s", "on"), "the serial port is \"off\", \"port\" or \"console\", not 'on'"),
            ("wifiCountry", GLib.Variant("s", "Australia"),
             "a Wi-Fi country is a two-letter ISO 3166 code, not 'Australia'"),
            ("hostname", GLib.Variant("s", "pi;reboot"), "'pi;reboot' is not a hostname: use 1 to 63 letters, "
                                                         "digits and hyphens, not starting or ending with a hyphen"),
            ("bootTo", GLib.Variant("s", "B4"),
             "the computer starts to the \"desktop\" or the \"console\", not 'B4'"),
            ("timezone", GLib.Variant("s", "../../etc/passwd"), "'../../etc/passwd' is not a time zone"),
            ("timezone", GLib.Variant("s", "Mars/Olympus"), "'Mars/Olympus' is not a time zone"),
            ("boot", GLib.Variant("s", "console"), "no setting named 'boot'")):
        assert system.set(name, value, interactive=True) == (INVALID, message), name
    assert system.records("polkit.jsonl") == []
    assert not [c for _, c in system.calls() if c.startswith("do_")]


def test_polkit_decides(system):
    system.polkit({PI_ACTION: "no"})
    assert system.set("i2c", GLib.Variant("b", True)) == (DENIED, f"polkit does not allow {PI_ACTION}")
    assert system.stand_in("i2c") == "1"

    # An action that needs an administrator's password.
    system.polkit({PI_ACTION: "password"})
    assert system.set("i2c", GLib.Variant("b", True)) == (
        INTERACTIVE, f"{PI_ACTION} needs a password, and the call did not allow asking for it")
    assert system.stand_in("i2c") == "1"
    system.polkit({PI_ACTION: "password"}, password="wrong")
    assert system.set("i2c", GLib.Variant("b", True), interactive=True)[0] == DENIED
    assert system.stand_in("i2c") == "1"
    system.polkit({PI_ACTION: "password"}, password="right")
    assert system.set("i2c", GLib.Variant("b", True), interactive=True) == (True,)
    assert system.stand_in("i2c") == "0"
    assert [(r["flags"], r["asked"]) for r in system.records("polkit.jsonl")] == [
        (0, False), (0, False), (1, True), (1, True)]
    # Nothing ran raspi-config's do_ functions but the allowed change.
    assert [c for _, c in system.calls() if c.startswith("do_")] == ["do_i2c 0"]


def test_a_prompt_put_away_is_not_a_refusal(system):
    """The person cancelled the password prompt: nothing changes, and the app
    can tell it from a refusal, so it need not say anything."""
    system.polkit({PI_ACTION: "password"}, password="cancelled")
    assert system.set("i2c", GLib.Variant("b", True), interactive=True) == (
        CANCELLED, f"the password prompt for {PI_ACTION} was put away")
    assert system.stand_in("i2c") == "1"
    assert not [c for _, c in system.calls() if c.startswith("do_")]


def test_each_action_is_its_own(system):
    system.polkit({"org.mfruitos.system1.set-timezone": "yes"})
    assert system.set("timezone", GLib.Variant("s", "Etc/UTC")) == (False,)
    assert system.set("hostname", GLib.Variant("s", "other"))[0] == DENIED
    assert system.set("ssh", GLib.Variant("b", False))[0] == DENIED


# Every method, with polkit saying no: docs/security/rules.md -----------------------

POLKIT_ANNOTATION = "org.mfruitos.Polkit.Action"


def annotated_methods():
    """(interface, method, the polkit actions its annotation names) for each
    method in the interface files: [] for "none", None with no annotation."""
    found = []
    for path in sorted(DBUS.glob(f"{NAME}.*.xml")):
        for interface in ElementTree.parse(path).getroot().iter("interface"):
            for method in interface.iter("method"):
                values = [a.get("value") for a in method.findall("annotation") if a.get("name") == POLKIT_ANNOTATION]
                actions = None if len(values) != 1 else [] if values[0] == "none" else values[0].split()
                found.append((interface.get("name"), method.get("name"), actions))
    return found


# What each method is called with. A new method needs its arguments here.
ARGUMENTS = {
    (SETTINGS, "GetAll"): None,
    (SETTINGS, "Get"): GLib.Variant("(s)", ("hostname",)),
    (SETTINGS, "ListTimezones"): None,
    (SETTINGS, "SetTime"): GLib.Variant("(x)", (1798761600 * 1000000,)),  # 2027-01-01
    (POWER, "Reboot"): None,
    (POWER, "PowerOff"): None,
    (POWER, "GetThrottled"): None,
    (STORAGE, "ClearPackages"): None,
    (PASSCODE, "Check"): GLib.Variant("(s)", ("193847",)),
    (PASSCODE, "Try"): GLib.Variant("(s)", ("wrong",)),
    (PASSCODE, "Renew"): GLib.Variant("(s)", ("wrong",)),
    (PASSCODE, "Confirm"): None,
    (PASSCODE, "Open"): GLib.Variant("(s)", ("wrong",)),
    (PASSCODE, "Set"): GLib.Variant("(ss)", ("193847", "wrong")),
    (PASSCODE, "Remove"): GLib.Variant("(s)", ("wrong",)),
    (PEOPLE, "List"): None,
    (PEOPLE, "Add"): GLib.Variant("(sssb)", ("cleo", "Cleo", "apple pie", False)),
    (PEOPLE, "SetName"): GLib.Variant("(us)", (OTHERS[1], "Bob")),
    (PEOPLE, "SetAdministrator"): GLib.Variant("(ub)", (OTHERS[1], True)),
    (PEOPLE, "SetPassword"): GLib.Variant("(us)", (OTHERS[1], "apple pie")),
    (PEOPLE, "Delete"): GLib.Variant("(ub)", (OTHERS[1], False)),
}
# They take the person's password with the call, and ask polkit nothing.
WITH_A_PASSWORD = {(PASSCODE, "Set"), (PASSCODE, "Remove")}
# Set is called for each setting, with a value it takes. A new setting needs
# its value here.
SET_VALUES = {
    "hostname": GLib.Variant("s", "kitchen-pi"),
    "timezone": GLib.Variant("s", "Australia/Sydney"),
    "networkTime": GLib.Variant("b", False),
    "keyboardLayout": GLib.Variant("s", "us+dvorak"),
    "i2c": GLib.Variant("b", True),
    "spi": GLib.Variant("b", True),
    "serial": GLib.Variant("s", "port"),
    "camera": GLib.Variant("b", True),
    "ssh": GLib.Variant("b", False),
    "vnc": GLib.Variant("b", True),
    "bootTo": GLib.Variant("s", "console"),
    "autologin": GLib.Variant("s", "ann"),
    # Nothing to turn without a built-in screen: as it is.
    "panelRotation": GLib.Variant("s", "0"),
    "wifiCountry": GLib.Variant("s", "au"),
}
# What the stand-ins record when something changes.
CHANGES = {"logind.jsonl": {"Reboot", "PowerOff"}, "timedate.jsonl": {"SetTime", "SetNTP"},
           "systemd.jsonl": {"SetDefaultTarget"}}


def test_every_method_has_an_annotation_and_arguments():
    methods = annotated_methods()
    assert [(i, m) for i, m, actions in methods if actions is None] == []
    assert {(i, m) for i, m, _ in methods} == set(ARGUMENTS) | {(SETTINGS, "Set")}


def test_every_setting_has_a_value_to_set(system):
    values, errors = system.call(SETTINGS, "GetAll")
    assert set(values) | set(errors) == set(SET_VALUES)


@pytest.mark.parametrize("interface, method, actions",
                         [pytest.param(*m, id=m[1]) for m in annotated_methods()])
def test_every_method_obeys_polkit(people, interface, method, actions):
    """With polkit saying no to everything, a method that changes something
    is refused, having asked polkit for an action its annotation names, and
    nothing changes; one that only reads asks polkit nothing."""
    assert actions is not None, f"{method} has no {POLKIT_ANNOTATION} annotation"
    system = people
    system.polkit({})
    if (interface, method) == (SETTINGS, "Set"):
        calls = [GLib.Variant("(sv)", (name, value)) for name, value in SET_VALUES.items()]
    else:
        calls = [ARGUMENTS[(interface, method)]]
    asked = set()
    for parameters in calls:
        reply = system.call(interface, method, parameters)
        records = [r["action"] for r in system.records("polkit.jsonl")]
        if actions:
            assert isinstance(reply, tuple) and reply[:1] == (DENIED,), (method, parameters, reply)
            assert records == [reply[1].removeprefix("polkit does not allow ")], (method, parameters)
            asked.update(records)
        elif (interface, method) in WITH_A_PASSWORD:
            assert reply == (DENIED, "that is not the password") and records == []
            assert passcode_files(system) == []
        else:
            assert not (isinstance(reply, tuple) and reply[:1] in ((DENIED,), (INTERACTIVE,))), (method, reply)
            assert records == [], (method, parameters)
    assert asked == set(actions)
    assert [c for _, c in system.calls() if c.startswith("do_")] == []
    assert system.apt_calls() == []
    for name, changes in CHANGES.items():
        assert [r for r in system.records(name) if r["method"] in changes] == [], name
    assert system.records("accounts.jsonl") == []


def test_a_failed_change(system):
    write(system.state / "fail-do_spi", "cannot write /boot/firmware/config.txt")
    assert system.set("spi", GLib.Variant("b", True)) == (
        FAILED, "raspi-config nonint do_spi 0 failed with exit status 1: cannot write /boot/firmware/config.txt")
    write(system.state / "ignore-do_i2c", "")
    assert system.set("i2c", GLib.Variant("b", True)) == (FAILED, "raspi-config ran, but I2C is still off")
    system.pump()
    assert not [s for s in system.signals if s[1] in ("Changed", "PropertiesChanged")]
    assert system.restart_needed() == []
    assert "cannot change spi, as " in system.log.read_text()


def test_one_change_at_a_time(system):
    write(system.state / "slow-do_i2c", "0.5")
    write(system.state / "slow-do_spi", "0.5")
    env = {"PATH": system.env["PATH"], "DBUS_SYSTEM_BUS_ADDRESS": system.address}
    calls = [subprocess.Popen(["busctl", "--system", "call", NAME, PATH, SETTINGS, "Set", "sv", name, "b", "true"],
                              env=env, stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True)
             for name in ("i2c", "spi")]
    for call in calls:
        out, err = call.communicate(timeout=30)
        assert call.returncode == 0 and out == "b true\n", err
    order = (system.tools / "order").read_text().split("\n")
    (system.tools / "order").unlink()
    # Each ended before the other started.
    assert order[0].split()[0] == "start" and order[1] == "end " + order[0].split()[1], order
    assert order[2].split()[0] == "start" and order[3] == "end " + order[2].split()[1], order


def test_restart_needed(system):
    assert system.restart_needed() == []
    assert system.set("i2c", GLib.Variant("b", True)) == (True,)
    assert system.set("hostname", GLib.Variant("s", "kitchen")) == (True,)
    assert system.restart_needed() == ["hostname", "i2c"]
    changed = ("org.freedesktop.DBus.Properties", "PropertiesChanged", (POWER, {"RestartNeeded": ["i2c"]}, []))
    system.wait(lambda: changed in system.signals)
    # Settings that take effect at once need no restart.
    assert system.set("ssh", GLib.Variant("b", False)) == (False,)
    assert system.set("timezone", GLib.Variant("s", "Etc/UTC")) == (False,)
    assert system.restart_needed() == ["hostname", "i2c"]
    # Changed again, still not as it started: still needed.
    assert system.set("hostname", GLib.Variant("s", "study")) == (True,)
    # Changed back as it started: no restart needed for it.
    assert system.set("i2c", GLib.Variant("b", False)) == (False,)
    assert system.restart_needed() == ["hostname"]
    assert "i2c" not in (system.run / "restart-needed").read_text()
    # A new service, after this one ends, knows it too.
    system.stop_service()
    assert system.restart_needed() == ["hostname"]
    assert system.set("hostname", GLib.Variant("s", "raspberrypi")) == (False,)
    assert system.restart_needed() == []


def test_the_clock_sets_itself_or_not(system):
    get = GLib.Variant("(s)", ("networkTime",))
    assert system.call(SETTINGS, "Get", get) == (True,)
    assert system.set("networkTime", GLib.Variant("b", False)) == (False,)
    assert system.call(SETTINGS, "Get", get) == (False,)
    system.wait(lambda: (SETTINGS, "Changed", ({"networkTime": False},)) in system.signals)
    # systemd-timedated is asked by the service, as root, not to ask again.
    service = system.owner(NAME)
    assert system.records("timedate.jsonl") == [{"method": "SetNTP", "arguments": [False, False], "sender": service}]
    assert [r["action"] for r in system.records("polkit.jsonl")] == [TIME_ACTION]
    # Off already: nothing to do.
    assert system.set("networkTime", GLib.Variant("b", False)) == (False,)
    assert system.records("timedate.jsonl") == []
    assert system.set("networkTime", GLib.Variant("b", True)) == (False,)
    assert system.call(SETTINGS, "Get", get) == (True,)

    system.polkit({TIME_ACTION: "no"})
    assert system.set("networkTime", GLib.Variant("b", False)) == (DENIED, f"polkit does not allow {TIME_ACTION}")
    system.polkit({TIME_ACTION: "yes"})
    write(system.root / "timedate-ignores", "")
    assert system.set("networkTime", GLib.Variant("b", False)) == (
        FAILED, "systemd-timedated answered, but setting the clock from the network is still on")
    write(system.root / "timedate-refuses", "Unit systemd-timesyncd.service is masked.")
    assert system.set("networkTime", GLib.Variant("b", False)) == (
        FAILED, "systemd-timedated refused: Unit systemd-timesyncd.service is masked.")


def test_without_a_time_service(system):
    (system.root / "timedate.json").write_text(json.dumps({"NTP": False, "CanNTP": False}))
    values, errors = system.call(SETTINGS, "GetAll")
    assert "networkTime" not in values
    assert errors == {"networkTime": "no service that sets the clock from the network is installed"}


def test_set_the_time(system):
    noon = 1_800_000_000_000_000  # 15 January 2027, 08:00 UTC, in microseconds
    time_is = GLib.Variant("(x)", (noon,))
    # While it sets itself, it cannot be set.
    assert system.call(SETTINGS, "SetTime", time_is) == (
        FAILED, "the clock sets itself from the network: turn networkTime off first")
    (system.root / "timedate.json").write_text(json.dumps({"NTP": False, "CanNTP": True}))
    system.records("timedate.jsonl")
    system.records("polkit.jsonl")
    assert system.call(SETTINGS, "SetTime", time_is) == ()
    [asked] = system.records("timedate.jsonl")
    assert asked["method"] == "SetTime" and asked["sender"] == system.owner(NAME)
    usec, relative, interactive = asked["arguments"]
    # What passed since the call, such as typing a password, is added.
    assert 0 <= usec - noon < 5_000_000 and relative is False and interactive is False
    assert [r["action"] for r in system.records("polkit.jsonl")] == [TIME_ACTION]
    assert "the clock: 2027-01-15T08:00:0" in system.log.read_text()

    # Checked before anyone is asked, and up to polkit.
    for wrong in (0, -1, 946_684_799_999_999, 4_102_444_800_000_000):
        assert system.call(SETTINGS, "SetTime", GLib.Variant("(x)", (wrong,)), interactive=True) == (
            INVALID, "the time must be from 2000 to 2099")
    assert system.records("polkit.jsonl") == []
    system.polkit({TIME_ACTION: "password"})
    assert system.call(SETTINGS, "SetTime", time_is)[0] == INTERACTIVE
    assert system.records("timedate.jsonl") == []
    system.polkit({TIME_ACTION: "yes"})
    write(system.root / "timedate-refuses", "Failed to set local time: Operation not permitted")
    assert system.call(SETTINGS, "SetTime", time_is) == (
        FAILED, "systemd-timedated refused: Failed to set local time: Operation not permitted")


def test_restart_and_shut_down(system):
    assert system.call(POWER, "Reboot") == ()
    assert system.call(POWER, "PowerOff") == ()
    service = system.owner(NAME)
    # logind is asked by the service, as root, not to ask anyone again.
    assert system.records("logind.jsonl") == [
        {"method": "Reboot", "interactive": False, "sender": service},
        {"method": "PowerOff", "interactive": False, "sender": service}]
    assert [r["action"] for r in system.records("polkit.jsonl")] == ["org.mfruitos.system1.power"] * 2

    system.polkit({"org.mfruitos.system1.power": "no"})
    assert system.call(POWER, "Reboot") == (DENIED, "polkit does not allow org.mfruitos.system1.power")
    assert system.records("logind.jsonl") == []

    system.polkit({"org.mfruitos.system1.power": "yes"})
    (system.root / "logind-refuses").write_text("Operation denied due to active block inhibitor")
    try:
        assert system.call(POWER, "PowerOff") == (
            FAILED, "systemd-logind refused: Operation denied due to active block inhibitor")
    finally:
        (system.root / "logind-refuses").unlink()


def test_what_the_firmware_says_about_power_and_heat(system):
    """GetThrottled is vcgencmd's answer, for anyone: it changes nothing, so
    polkit is not asked."""
    says = system.tools / "throttled"
    says.write_text("throttled=0x0\n")
    assert system.call(POWER, "GetThrottled") == (0,)
    says.write_text("throttled=0x50005\n")
    assert system.call(POWER, "GetThrottled") == (0x50005,)
    assert system.records("polkit.jsonl") == []
    # Not a Raspberry Pi.
    says.unlink()
    name, message = system.call(POWER, "GetThrottled")
    assert name == FAILED
    assert message.startswith("vcgencmd get_throttled failed with exit status 1: "), message


@needs_busctl
def test_clearing_the_downloaded_packages(system):
    system.polkit({CLEAR_ACTION: "password"}, password="right")
    assert system.busctl(STORAGE, "ClearPackages") == []
    assert system.apt_calls() == ["clean"]
    assert [r["action"] for r in system.records("polkit.jsonl")] == [CLEAR_ACTION]


def test_no_password_no_clearing(system):
    # Being let through for the rest is not enough.
    system.polkit({PI_ACTION: "yes", CLEAR_ACTION: "password"}, password="cancelled")
    assert system.call(STORAGE, "ClearPackages", interactive=True) == (
        CANCELLED, f"the password prompt for {CLEAR_ACTION} was put away")
    system.polkit({CLEAR_ACTION: "password"}, password="wrong")
    assert system.call(STORAGE, "ClearPackages", interactive=True)[0] == DENIED
    assert system.call(STORAGE, "ClearPackages")[0] == INTERACTIVE
    assert system.apt_calls() == []


def test_clearing_while_something_is_being_installed(system):
    """apt keeps its folder while it works in it. Its own words come back:
    Settings knows them."""
    system.polkit({CLEAR_ACTION: "yes"})
    says = ("E: Could not get lock /var/cache/apt/archives/lock. It is held by process 412 (apt-get)\n"
            "E: Unable to lock directory /var/cache/apt/archives/")
    (system.tools / "apt-fails").write_text(says + "\n")
    assert system.call(STORAGE, "ClearPackages") == (FAILED, says)
    assert "cannot clear the downloaded packages, as " in system.log.read_text()
    (system.tools / "apt-fails").unlink()
    assert system.call(STORAGE, "ClearPackages") == ()


# The passcode ------------------------------------------------------------------------

# openssl passwd -6 -salt salt "apple pie"
HASH_OF_APPLE_PIE = ("$6$salt$McUi/yj0nn0QCFebhMBI7KbUqJtTa9LsJdcBlGrwzGmOSQQBShjJ"
                     "bDLRI/4bpj7OBX5z.xOpNUcJ2pabYV5Bn/")
# The same for "pear tart"
HASH_OF_PEAR_TART = ("$6$salt$3FpeLgx0ZeBneVRKvI8EgRJ4Pf5lhJ.UGOYTFRATpkynYTe2lHDk"
                     "5gv/I59gDV.dtPQPvM8gQlWhk0g.MkNAl0")


def passcode_files(system):
    folder = system.sysroot / "var/lib/mfruitos-passcode"
    return sorted(f.name for f in folder.iterdir()) if folder.is_dir() else []


def check(system, code):
    return system.call(PASSCODE, "Check", GLib.Variant("(s)", (code,)))


@pytest.fixture
def person(system):
    """Whoever runs the tests, with the password "apple pie", and how they
    set and remove their passcode."""
    import pwd
    name = pwd.getpwuid(os.getuid()).pw_name
    write(system.sysroot / "etc/shadow", f"{name}:{HASH_OF_APPLE_PIE}:20000:0:99999:7:::\n")

    class Person:
        def set(self, code, password="apple pie"):
            return system.call(PASSCODE, "Set", GLib.Variant("(ss)", (code, password)))

        def remove(self, password="apple pie"):
            return system.call(PASSCODE, "Remove", GLib.Variant("(s)", (password,)))

        def open(self, secret):
            return system.call(PASSCODE, "Open", GLib.Variant("(s)", (secret,)))
    return Person()


def test_a_passcode(system, person):
    """Set with the person's password, checked without one, and removed."""
    assert check(system, "193847") == ("password",)
    assert person.set("193847") == ()
    me = str(os.getuid())
    assert passcode_files(system) == [me, "lock"]
    assert check(system, "193847") == ("right",)
    assert check(system, "193848") == ("wrong",)
    assert person.remove() == ()
    assert passcode_files(system) == ["lock"]
    assert system.records("polkit.jsonl") == []
    # What was typed is in no log.
    log = system.log.read_text()
    assert "19384" not in log and "apple" not in log


def test_only_six_digits_make_a_passcode(system, person):
    for code in ("", "1234", "12345a", "1234567"):
        assert person.set(code) == (INVALID, "a passcode is six digits")
    assert passcode_files(system) == []


def test_no_password_no_passcode(system, person):
    """Being let through by polkit is no help, and a wrong one takes its time."""
    started = time.monotonic()
    for password in ("", "apple"):
        assert person.set("193847", password) == (DENIED, "that is not the password")
    assert time.monotonic() - started >= 4
    assert passcode_files(system) == []
    assert person.set("193847") == ()
    assert person.remove("apple") == (DENIED, "that is not the password")
    assert check(system, "193847") == ("right",)


@pytest.fixture
def keyring(system):
    """gnome-keyring, with passwords that were saved with "apple pie"."""
    socket = system.sysroot / f"run/user/{os.getuid()}/keyring/control"
    socket.parent.mkdir(parents=True, exist_ok=True)
    state = system.root / "keyring"
    state.write_text("apple pie")
    log = system.root / "keyring.asked"
    process = subprocess.Popen([sys.executable, str(Path(__file__).parent / "fakekeyring.py"), str(socket), str(state)])
    system.wait(socket.exists)

    class Keyring:
        file = state

        def asked(self):
            said = [json.loads(line) for line in log.read_text().splitlines()] if log.exists() else []
            log.unlink(missing_ok=True)
            return said
    yield Keyring()
    process.terminate()
    process.wait(10)
    socket.unlink()
    log.unlink(missing_ok=True)


def test_the_passcode_opens_the_saved_passwords(system, person, keyring):
    """And so does the password, until the passcode is removed."""
    me = str(os.getuid())
    # Before there is one, the password itself does.
    assert person.open("apple pie") == ("none", "")
    assert person.set("193847") == ()
    assert keyring.asked() == [["change", "done"]]
    assert passcode_files(system) == [me, f"{me}.keyring", "lock"]
    key = keyring.file.read_text()
    assert re.fullmatch("[0-9a-f]{64}", key)
    assert person.open("193847") == ("right", key)
    assert person.open("apple pie") == ("right", key)
    assert keyring.asked() == [["open", "done"]] * 2
    assert person.open("193848") == ("wrong", "")
    assert person.open("apple") == ("wrong", "")
    assert keyring.asked() == []

    # Another one gets the same key.
    assert person.set("111222") == ()
    assert person.open("193847") == ("wrong", "")
    assert person.open("111222") == ("right", key)
    assert keyring.file.read_text() == key

    assert person.remove() == ()
    assert keyring.file.read_text() == "apple pie"
    assert passcode_files(system) == ["lock"]
    assert person.open("111222") == ("none", "")
    log = system.log.read_text()
    for secret in (key, "apple", "193847", "111222"):
        assert secret not in log


def test_saved_passwords_that_something_else_opens(system, person, keyring):
    """They stay as they are, and the passcode is good for the screens only."""
    keyring.file.write_text("pear")
    assert person.set("193847") == ()
    assert keyring.file.read_text() == "pear"
    assert f"{os.getuid()}.keyring" not in passcode_files(system)
    assert check(system, "193847") == ("right",)
    assert person.open("193847") == ("none", "")
    assert "only the password opens them: the password does not open them" in system.log.read_text()


def test_a_password_that_was_changed(system, person, keyring):
    """With passwd, which knows nothing of the key: the first time it is used
    it gets it."""
    import pwd
    assert person.set("193847") == ()
    key = keyring.file.read_text()
    name = pwd.getpwuid(os.getuid()).pw_name
    write(system.sysroot / "etc/shadow", f"{name}:{HASH_OF_PEAR_TART}:20000:0:99999:7:::\n")
    assert person.open("pear tart") == ("wrong", "")
    assert system.call(PASSCODE, "Renew", GLib.Variant("(s)", ("pear tart",))) == (True,)
    assert person.open("pear tart") == ("right", key)
    assert person.open("apple pie") == ("wrong", "")
    assert person.open("193847") == ("right", key)


def test_passcodes_for_the_saved_passwords_are_counted(system, person, keyring):
    assert person.set("193847") == ()
    key = keyring.file.read_text()
    for count in range(1, 11):
        assert person.open(f"{count:06}") == ("wrong" if count < 10 else "password", "")
        if count == 4:
            assert person.open("193847") == ("wait", "")
        over(system, "wait")
    assert person.open("193847") == ("password", "")
    assert person.open("apple pie") == ("right", key)


def wait_file(system, name):
    """What a wait says: at which start, until when, and how long it takes."""
    start, end, takes = (system.sysroot / "var/lib/mfruitos-passcode" / f"{os.getuid()}.{name}").read_text().split()
    assert start == Path("/proc/sys/kernel/random/boot_id").read_text().strip()
    return int(end) - time.clock_gettime(time.CLOCK_BOOTTIME), int(takes)


def over(system, name):
    """As if it had been waited for."""
    (system.sysroot / "var/lib/mfruitos-passcode" / f"{os.getuid()}.{name}").unlink(missing_ok=True)


def test_who_it_is_is_asked_each_time(system):
    """For Settings' Lock Screen page: it allows nothing else."""
    system.polkit({CONFIRM_ACTION: "password"}, password="right")
    for _ in range(2):
        assert system.call(PASSCODE, "Confirm", interactive=True) == ()
    assert [r["action"] for r in system.records("polkit.jsonl")] == [CONFIRM_ACTION] * 2
    assert system.call(PASSCODE, "Confirm")[0] == INTERACTIVE
    system.polkit({CONFIRM_ACTION: "password"}, password="wrong")
    assert system.call(PASSCODE, "Confirm", interactive=True)[0] == DENIED
    system.polkit({CONFIRM_ACTION: "password"}, password="cancelled")
    assert system.call(PASSCODE, "Confirm", interactive=True)[0] == CANCELLED
    assert passcode_files(system) == []


def test_too_many_wrong_passcodes(system, person):
    """Then only the password helps, and it has to be the right one."""
    assert person.set("193847") == ()
    waits = []
    for count in range(1, 11):
        # The same one again is not counted.
        for _ in range(2 if count < 4 else 1):
            assert check(system, f"{count:06}") == ("wrong" if count < 10 else "password",)
        if f"{os.getuid()}.wait" in passcode_files(system):
            left, takes = wait_file(system, "wait")
            assert takes - 10 < left <= takes
            waits.append(takes // 60)
            assert check(system, "193847") == ("wait",)
            over(system, "wait")
    assert waits == [1, 5, 10, 60, 120, 120]
    assert check(system, "193847") == ("password",)
    assert f"{os.getuid()}.password" in passcode_files(system)
    started = time.monotonic()
    assert system.call(PASSCODE, "Renew", GLib.Variant("(s)", ("apple",))) == (False,)
    assert time.monotonic() - started >= 2
    assert check(system, "193847") == ("password",)
    assert system.call(PASSCODE, "Renew", GLib.Variant("(s)", ("apple pie",))) == (True,)
    assert check(system, "193847") == ("right",)
    assert "apple" not in system.log.read_text()


def test_passwords_of_the_lock_screen_wait(system, person):
    """Without a passcode too. Only Renew, with the right one, says that it was right."""

    def may(password):
        return system.call(PASSCODE, "Try", GLib.Variant("(s)", (password,)))[0]

    assert [may(word) for word in ("pear", "pear", "plum", "quince", "apple pie", "apple pie")] == [True] * 5 + [False]
    left, takes = wait_file(system, "password-wait")
    assert takes == 60 and 50 < left <= 60
    assert check(system, "193847") == ("password",)
    assert system.call(PASSCODE, "Renew", GLib.Variant("(s)", ("apple pie",))) == (False,)
    assert passcode_files(system) == ["lock"]
    assert may("pear") is True
    # Root's eyes only, and not as it was typed.
    memory = system.sysroot / "run/mfruitos-passcode"
    assert memory.stat().st_mode & 0o777 == 0o700
    assert not any(b"pear" in f.read_bytes() for f in memory.iterdir())
    for word in ("pear", "plum", "quince", "apple"):
        assert word not in system.log.read_text()


# The people ---------------------------------------------------------------------------

@pytest.fixture
def people(system):
    """Whoever runs the tests and ann are administrators, bob is not; the
    administrator's password is typed right."""
    for name in ("accounts.jsonl", "accounts-refuses", "accounts-slow", "logged-in.json", "hashes.json", "gpasswd", "gpasswd-fails"):
        (system.root / name).unlink(missing_ok=True)
    shutil.rmtree(system.sysroot / "home", ignore_errors=True)
    before = (system.sysroot / "etc/passwd").read_text()
    # The caller's number is the real one.
    write(system.sysroot / "etc/passwd", f"""
        root:x:0:0:root:/root:/bin/bash
        _greetd:x:990:990::/var/lib/greetd:/usr/sbin/nologin
        me:x:{ME}:{ME}:Me,,,:/home/me:/bin/bash
        ann:x:{OTHERS[0]}:{OTHERS[0]}:Ann,,,:/home/ann:/bin/bash
        bob:x:{OTHERS[1]}:{OTHERS[1]}::/home/bob:/bin/bash
        """)
    write(system.sysroot / "etc/group", """
        root:x:0:
        adm:x:4:me
        sudo:x:27:me,ann
        audio:x:29:me
        video:x:44:me
        gpio:x:993:me
        i2c:x:994:me
        """)
    for name in ("me", "ann", "bob"):
        write(system.sysroot / "home" / name / "file", "theirs")
    system.polkit({USERS_ACTION: "password"}, password="right")
    system.ann, system.bob = OTHERS
    yield system
    (system.sysroot / "etc/passwd").write_text(before)


def ask(system, method, signature, *values):
    return system.call(PEOPLE, method, GLib.Variant(signature, values), interactive=True)


def add(system, login="cleo", name="Cleo", password="apple pie", administrator=False):
    return ask(system, "Add", "(sssb)", login, name, password, administrator)


def lines(path):
    return path.read_text().splitlines() if path.exists() else []


def account_calls(system):
    return [call for call in system.records("accounts.jsonl") if call[0] != "FindUserById"]


def test_lists_the_people(people):
    (people.root / "logged-in.json").write_text(json.dumps([ME]))
    people.polkit({})
    assert people.call(PEOPLE, "List") == (sorted([
        (ME, "me", "Me", True, True), (people.ann, "ann", "Ann", True, False),
        (people.bob, "bob", "", False, False)]),)
    assert people.records("polkit.jsonl") == []


def test_adds_a_person(people):
    (uid,) = add(people)
    assert uid == max(ME, people.ann, people.bob) + 1
    assert account_calls(people) == [["CreateUser", "cleo", "Cleo", 0], ["SetPassword"]]
    # What is connected to the computer is theirs to use: the groups that
    # are there, and none of an administrator's.
    assert lines(people.root / "gpasswd") == [f"-a cleo {g}" for g in ("audio", "video", "gpio", "i2c")]
    hashed = json.loads((people.root / "hashes.json").read_text())["cleo"]
    assert hashed.startswith("$") and "apple" not in hashed
    assert "apple" not in people.log.read_text()
    assert [r["asked"] for r in people.records("polkit.jsonl")] == [True]
    assert (uid, "cleo", "Cleo", False, False) in people.call(PEOPLE, "List")[0]


def test_adds_an_administrator(people):
    (uid,) = add(people, administrator=True)
    assert (uid, "cleo", "Cleo", True, False) in people.call(PEOPLE, "List")[0]
    assert "-a cleo adm" in lines(people.root / "gpasswd")


@pytest.mark.parametrize("wrong", [
    {"login": ""}, {"login": "Cleo"}, {"login": "1cleo"}, {"login": "-r"}, {"login": "a b"}, {"login": "a" * 33},
    {"login": "ann"}, {"login": "root"}, {"login": "sudo"}, {"login": "old"},
    {"name": ""}, {"name": "a,b"}, {"name": "a:b"}, {"name": "a\nb"}, {"name": "a" * 65},
    {"password": ""}, {"password": "short"}, {"password": "two\nlines"}])
def test_what_cannot_be_added_asks_for_no_password(people, wrong):
    # The kept files of somebody deleted.
    write(people.sysroot / "home/old/file", "kept")
    assert add(people, **wrong)[0] == INVALID
    assert people.records("polkit.jsonl") == [] and account_calls(people) == []


@pytest.mark.parametrize("failing", ["SetPassword", "gpasswd"])
def test_half_a_person_is_taken_back(people, failing):
    write(people.root / ("gpasswd-fails" if failing == "gpasswd" else "accounts-refuses"), failing)
    assert add(people)[0] == FAILED
    assert account_calls(people)[-1][0] == "DeleteUser"
    assert "cleo" not in (people.sysroot / "etc/passwd").read_text()
    assert not (people.sysroot / "home/cleo").exists()


@pytest.mark.parametrize("password, error", [("cancelled", CANCELLED), ("wrong", DENIED)])
def test_nothing_about_people_without_the_password(people, password, error):
    people.polkit({USERS_ACTION: "password"}, password=password)
    assert add(people)[0] == error
    assert ask(people, "Delete", "(ub)", people.bob, False)[0] == error
    assert ask(people, "SetName", "(us)", people.bob, "Bob")[0] == error
    assert ask(people, "SetAdministrator", "(ub)", people.bob, True)[0] == error
    assert ask(people, "SetPassword", "(us)", people.bob, "apple pie")[0] == error
    assert account_calls(people) == []


def test_changes_a_person(people):
    passcode = write(people.sysroot / f"var/lib/mfruitos-passcode/{people.bob}", "bob hash")
    key = write(people.sysroot / f"var/lib/mfruitos-passcode/{people.bob}.keyring",
                "name:bob\npasscode:one\npassword:two\n")
    assert ask(people, "SetName", "(us)", people.bob, "Bob B.") == ()
    assert ask(people, "SetAdministrator", "(ub)", people.bob, True) == ()
    assert lines(people.root / "gpasswd") == ["-a bob adm"]
    assert (people.bob, "bob", "Bob B.", True, False) in people.call(PEOPLE, "List")[0]
    assert passcode.exists()
    # A new password is for somebody who is to come in no other way.
    assert ask(people, "SetPassword", "(us)", people.bob, "apple pie") == ()
    assert not passcode.exists()
    # Nor does the passcode open the saved passwords. The old password does.
    assert key.read_text() == "name:bob\npassword:two\n"


def test_no_longer_an_administrator(people):
    """Nor by Raspberry Pi OS's file that lets the first person use sudo
    without a password."""
    sudoers = write(people.sysroot / "etc/sudoers.d/010_pi-nopasswd", "ann ALL=(ALL) NOPASSWD: ALL\n")
    people.sysroot.joinpath("etc/group").write_text(
        people.sysroot.joinpath("etc/group").read_text().replace("adm:x:4:me", "adm:x:4:me,ann"))
    assert ask(people, "SetAdministrator", "(ub)", people.ann, False) == ()
    assert lines(people.root / "gpasswd") == ["-d ann adm"]
    assert not sudoers.exists()
    # And then there is one left, who stays one.
    assert ask(people, "SetAdministrator", "(ub)", ME, False) == (
        INVALID, "the computer needs an administrator, and this is the only one")


def test_deletes_a_person_with_their_files(people):
    left = [write(people.sysroot / where, "bob") for where in (
        f"var/lib/mfruitos-passcode/{people.bob}", "var/spool/cron/crontabs/bob", "var/lib/systemd/linger/bob",
        # How often they were wrong, and what that waits for.
        *(f"var/lib/mfruitos-passcode/{people.bob}{ending}" for ending in (
            ".tries", ".wait", ".password", ".password-tries", ".password-wait")),
        # What opens the passwords they saved.
        f"var/lib/mfruitos-passcode/{people.bob}.keyring", f"run/mfruitos-passcode/{people.bob}.key",
        f"run/mfruitos-passcode/{people.bob}.password")]
    assert ask(people, "Delete", "(ub)", people.bob, False) == ("",)
    assert account_calls(people) == [["DeleteUser", people.bob, True]]
    assert not (people.sysroot / "home/bob").exists()
    # The next person may get the same number, or the same name.
    assert [p for p in left if p.exists()] == []


def test_who_could_not_be_deleted_keeps_their_saved_passwords(people):
    key = write(people.sysroot / f"var/lib/mfruitos-passcode/{people.bob}.keyring", "name:bob\npassword:two\n")
    write(people.root / "accounts-refuses", "DeleteUser")
    assert ask(people, "Delete", "(ub)", people.bob, False)[0] == FAILED
    assert key.read_text() == "name:bob\npassword:two\n"


def test_keeps_the_files_of_a_deleted_person(people):
    home = people.sysroot / "home/bob"
    home.chmod(0o755)
    assert ask(people, "Delete", "(ub)", people.bob, True) == ("/home/bob",)
    assert account_calls(people) == [["DeleteUser", people.bob, False]]
    assert (home / "file").read_text() == "theirs"
    # For administrators only: the next person may get the same number.
    assert home.stat().st_mode & 0o777 == 0o700 and home.stat().st_uid == os.getuid()
    assert add(people, login="bob")[0] == INVALID


def test_the_next_person_of_a_number_is_not_the_deleted_one(people):
    """AccountsService notices a moment later who is gone, and useradd gives
    their number to the next: deleting takes that moment."""
    (people.root / "accounts-slow").write_text("0.8")
    assert ask(people, "Delete", "(ub)", people.bob, True) == ("/home/bob",)
    assert add(people) == (people.bob,)
    assert list(json.loads((people.root / "hashes.json").read_text())) == ["cleo"]


def test_who_cannot_be_deleted(people):
    (people.root / "logged-in.json").write_text(json.dumps([ME, people.bob]))
    for uid, says in ((ME, "you cannot delete yourself"), (people.bob, "bob is logged in"),
                      (0, "there is no such person"), (990, "there is no such person"),
                      (4242, "there is no such person")):
        assert ask(people, "Delete", "(ub)", uid, False) == (INVALID, says)
    # Not known is not "no".
    (people.root / "logged-in.json").write_text("null")
    assert ask(people, "Delete", "(ub)", people.ann, False)[0] == FAILED
    assert account_calls(people) == [] and people.records("polkit.jsonl") == []


def test_ones_own_password_is_not_changed_here(people):
    """It needs the old one, and takes the saved passwords with it: passwd."""
    assert ask(people, "SetPassword", "(us)", ME, "apple pie")[0] == INVALID


@pytest.fixture
def pam_helper(build, tmp_path):
    """mfruitos-passcode, as pam_exec runs it: the secret and a zero byte on
    the standard input, and the person's name."""
    import pwd
    name = pwd.getpwuid(os.getuid()).pw_name

    def run(step, typed="", user=name, kind=""):
        return subprocess.run([str(build / "mfruitos-passcode"), step], input=typed + "\0", text=True,
                              capture_output=True, timeout=30,
                              env={"PAM_USER": user, "MFRUITOS_PASSCODE_FOLDER": str(tmp_path / "passcodes"),
                                   "MFRUITOS_PASSCODE_MEMORY": str(tmp_path / "memory"),
                                   "MFRUITOS_PASSCODE_ROOT": str(tmp_path), "PAM_TYPE": kind})
    return run


def test_pams_program_without_a_passcode(pam_helper):
    for step in ("has", "check"):
        result = pam_helper(step, "193847")
        assert (result.returncode, result.stdout, result.stderr) == (1, "", ""), step
    assert pam_helper("renew").returncode == 0
    for user in ("root", "nobody-of-this-name"):
        for step in ("check", "keyring"):
            assert pam_helper(step, "193847", user).returncode == 1
    # No key: the session starts without it.
    result = pam_helper("keyring", kind="open_session")
    assert (result.returncode, result.stdout, result.stderr) == (1, "", "")
    assert pam_helper("open").returncode == 2


def test_pams_program_counts_passwords(pam_helper, tmp_path):
    """0 is "refuse": whatever goes wrong, PAM goes on to check the password."""
    said = [pam_helper("refuse", word) for word in ("a", "b", "b", "c", "d" * 600, "e")]
    assert [(r.returncode, r.stdout, r.stderr) for r in said] == [(1, "", "")] * 5 + [(0, "", "")]
    for user in ("root", "nobody-of-this-name"):
        assert pam_helper("refuse", "e", user).returncode == 1
    assert pam_helper("renew").returncode == 0
    assert pam_helper("refuse", "e").returncode == 1
    (tmp_path / "passcodes" / f"{os.getuid()}.password-tries").unlink()
    (tmp_path / "passcodes" / f"{os.getuid()}.password-tries").mkdir()
    result = pam_helper("refuse", "f")
    assert result.returncode == 1 and "password-tries" in result.stderr and "f\n" != result.stderr


def test_pams_program_opens_the_saved_passwords(pam_helper, tmp_path):
    """With the key that the right passcode or password left in memory, until
    they log out."""
    me = os.getuid()
    key = "0123456789abcdef" * 4
    memory = tmp_path / "memory" / f"{me}.key"
    memory.parent.mkdir(mode=0o700)
    memory.write_text(key)
    socket, state = tmp_path / f"run/user/{me}/keyring/control", tmp_path / "keyring"
    socket.parent.mkdir(parents=True)
    state.write_text(key)
    process = subprocess.Popen([sys.executable, str(Path(__file__).parent / "fakekeyring.py"), str(socket), str(state)])
    try:
        # It starts while it is waited for, as at a login.
        result = pam_helper("keyring", kind="open_session")
        assert (result.returncode, result.stdout, result.stderr) == (0, "", "")
        assert (tmp_path / "keyring.asked").read_text() == '["open", "done"]\n'
        state.write_text("something else")
        assert pam_helper("keyring", kind="open_session").returncode == 1
        assert memory.exists()
        assert pam_helper("keyring", kind="close_session").returncode == 0
        assert not memory.exists()
    finally:
        process.terminate()
        process.wait(10)


def test_waits_that_are_over_are_taken_away(build, tmp_path):
    """mfruitos-waits.service: turning the computer off must not start them again."""
    folder = tmp_path / "passcodes"
    folder.mkdir()
    start = Path("/proc/sys/kernel/random/boot_id").read_text().strip()
    now = int(time.clock_gettime(time.CLOCK_BOOTTIME))
    (folder / "1000.wait").write_text(f"{start} {now - 5} 60\n")
    (folder / "1000.password-wait").write_text(f"{start} {now + 2} 300\n")
    (folder / "1000.tries").write_text("4\n")
    began = time.monotonic()
    subprocess.run([str(build / "mfruitos-passcode"), "waits"], check=True, timeout=30,
                   env={"MFRUITOS_PASSCODE_FOLDER": str(folder)})
    assert 0.5 < time.monotonic() - began < 10
    assert sorted(f.name for f in folder.iterdir()) == ["1000.tries", "lock"]


def test_purging_the_package_keeps_the_keys(tmp_path):
    """Nobody opens what gnome-keyring has in people's homes without them."""
    script = (PACKAGE / "debian" / "mfruitos-system.postrm").read_text()
    folder = tmp_path / "passcodes"
    assert script.count("/var/lib/mfruitos-passcode") == 1
    script = script.replace("/var/lib/mfruitos-passcode", str(folder))

    def run(action):
        return subprocess.run(["sh", "-c", script, "postrm", action], check=True, capture_output=True, text=True,
                              timeout=30).stdout

    assert run("purge") == ""
    folder.mkdir()
    for name in ("1000", "1000.keyring", "1000.tries", "lock"):
        (folder / name).touch()
    assert run("remove") == "" and len(list(folder.iterdir())) == 4
    assert str(folder) in run("purge")
    assert [f.name for f in folder.iterdir()] == ["1000.keyring"]
    (folder / "1000.keyring").unlink()
    assert run("purge") == "" and not folder.exists()


def test_the_waits_service_runs_while_there_are_any():
    unit = (SYSTEM / "mfruitos-waits.service").read_text()
    assert "\nExecStart=/usr/libexec/mfruitos-passcode waits\n" in unit
    assert "\nReadWritePaths=-/var/lib/mfruitos-passcode\n" in unit and "\nProtectSystem=strict\n" in unit
    path = (SYSTEM / "mfruitos-waits.path").read_text()
    assert "\nPathExistsGlob=/var/lib/mfruitos-passcode/*wait\n" in path
    assert "\nWantedBy=paths.target\n" in path


def test_introspection_is_the_files(system):
    reply = system.connection.call_sync(NAME, PATH, "org.freedesktop.DBus.Introspectable", "Introspect", None,
                                        GLib.VariantType("(s)"), Gio.DBusCallFlags.NONE, -1, None)
    node = Gio.DBusNodeInfo.new_for_xml(reply.unpack()[0])
    for name, info in interfaces().items():
        served = node.lookup_interface(name)
        assert served is not None, name
        assert sorted(m.name for m in served.methods) == sorted(m.name for m in info.methods)
        assert sorted(p.name for p in served.properties) == sorted(p.name for p in info.properties)


def test_a_second_service_cannot_take_the_name(system, program):
    system.call(SETTINGS, "Get", GLib.Variant("(s)", ("ssh",)))
    assert system.has_owner(NAME)
    result = subprocess.run([str(program), "--idle=0"], env=system.env, capture_output=True, text=True, timeout=30)
    assert result.returncode == 1 and "cannot own org.mfruitos.System1 on the system bus" in result.stderr


# Ending when idle, and what outlives it ------------------------------------------------

@pytest.fixture
def idle_bus(tmp_path, program):
    if shutil.which("dbus-daemon") is None:
        pytest.skip("needs dbus-daemon")
    b = SystemBus(tmp_path, program, idle=1)
    b.polkit({PI_ACTION: "yes"})
    yield b
    b.close()


def test_ends_when_idle_and_keeps_what_needs_a_restart(idle_bus):
    b = idle_bus
    assert b.set("spi", GLib.Variant("b", True)) == (True,)
    first = b.owner(NAME)
    # No calls for a second: it ends.
    b.wait(lambda: not b.has_owner(NAME), seconds=10)
    # D-Bus starts it again for the next call, and it still knows.
    assert b.restart_needed() == ["spi"]
    assert b.owner(NAME) != first
    assert b.set("spi", GLib.Variant("b", False)) == (False,)
    assert b.restart_needed() == []


def test_does_not_end_while_changing(idle_bus):
    b = idle_bus
    write(b.state / "slow-do_vnc", "2.5")
    began = time.monotonic()
    assert b.set("vnc", GLib.Variant("b", True)) == (False,)
    assert time.monotonic() - began >= 2.5
    assert b.call(SETTINGS, "Get", GLib.Variant("(s)", ("vnc",))) == (True,)


def test_without_raspi_config(tmp_path, program):
    if shutil.which("dbus-daemon") is None:
        pytest.skip("needs dbus-daemon")
    b = SystemBus(tmp_path, program, raspi_config=False)
    try:
        b.polkit({PI_ACTION: "yes"})
        values, errors = b.call(SETTINGS, "GetAll")
        # The time zone, the clock and how it starts are not raspi-config's
        # to read.
        assert values == {"timezone": "Europe/London", "networkTime": True, "bootTo": "desktop", "autologin": "",
                          "panelRotation": "0", "keyboardLayout": "us"}
        assert set(errors) == {"hostname", "i2c", "spi", "serial", "camera", "ssh", "vnc", "wifiCountry"}
        assert errors["i2c"] == f"{b.tools / 'missing'} is not installed"
        assert b.set("i2c", GLib.Variant("b", True)) == (FAILED, f"{b.tools / 'missing'} is not installed")
    finally:
        b.close()


def test_raspi_config_that_hangs(tmp_path, program):
    if shutil.which("dbus-daemon") is None:
        pytest.skip("needs dbus-daemon")
    b = SystemBus(tmp_path, program, env={"MFRUITOS_SYSTEM_TIMEOUT": "1"})
    try:
        b.polkit({PI_ACTION: "yes"})
        write(b.state / "slow-do_vnc", "30")
        began = time.monotonic()
        assert b.set("vnc", GLib.Variant("b", True)) == (
            FAILED, "raspi-config nonint do_vnc 0 did not finish in 1 seconds")
        assert time.monotonic() - began < 5
        # Another change may run.
        assert b.set("ssh", GLib.Variant("b", False)) == (False,)
    finally:
        b.close()


def test_stops_on_sigterm(system):
    assert system.call(SETTINGS, "Get", GLib.Variant("(s)", ("ssh",))) == (True,)
    system.stop_service()
    # And D-Bus starts it again on the next call.
    assert system.call(SETTINGS, "Get", GLib.Variant("(s)", ("ssh",))) == (True,)
