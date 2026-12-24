"""mfruitos-core (platform/core): org.mfruitos.Core1 on the session bus.

The service is C, on GLib and GIO. It is built here with CMake as the
package builds it, and its unit tests (platform/core/tests/: desktop files,
Exec lines, unit names, the settings store, the interfaces compiled in) run
with ctest. Then it runs on a private session bus, started by D-Bus
activation on the first call, as on a Pi, and is driven with busctl, as the
task's check says (`busctl --user call` lists and starts apps): once with no
systemd, where it starts apps itself, and once with a stand-in systemd user
manager (fakesystemd.py), where apps start as transient services.
tests/session/ runs the installed package on Raspberry Pi OS Lite, and
tests/device/core.sh on a Pi with the real systemd.

Needs CMake, a C compiler and GLib's headers (libglib2.0-dev) to build it,
Python's GObject bindings (python3-gi) and dbus-daemon; the tests that call
busctl need it too (systemd's package). $MFRUITOS_CORE_BUILD names a build
folder to test instead of building one (a build with sanitizers, say).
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
from pathlib import Path

import pytest

gi = pytest.importorskip("gi")
gi.require_version("Gio", "2.0")
from gi.repository import Gio, GLib  # noqa: E402

REPO = Path(__file__).resolve().parent.parent
CORE = REPO / "platform" / "core"
DBUS = REPO / "platform" / "dbus"
PACKAGE = REPO / "packages" / "mfruitos-core"

NAME = "org.mfruitos.Core1"
PATH = "/org/mfruitos/Core1"
APPS = "org.mfruitos.Core1.Apps"
SETTINGS = "org.mfruitos.Core1.Settings"

needs_busctl = pytest.mark.skipif(shutil.which("busctl") is None, reason="needs busctl (systemd)")


def write(path, text):
    path = Path(path)
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_text(textwrap.dedent(text).lstrip())
    return path


def app_file(folder, name, body="", app_name=None):
    return write(Path(folder) / name, f"""
        [Desktop Entry]
        Type=Application
        Name={app_name or name.split('.')[-2]}
        Exec=true
        """ + textwrap.dedent(body))


# The build ----------------------------------------------------------------------

@pytest.fixture(scope="session")
def build(tmp_path_factory):
    """A build folder of platform/core, with mfruitos-core and the unit
    tests in it."""
    given = os.environ.get("MFRUITOS_CORE_BUILD")
    if given:
        return Path(given)
    if shutil.which("cmake") is None:
        pytest.skip("needs cmake")
    folder = tmp_path_factory.mktemp("core-build")
    configure = subprocess.run(["cmake", "-S", str(CORE), "-B", str(folder), "-DCMAKE_BUILD_TYPE=RelWithDebInfo"],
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
    return build / "mfruitos-core"


def test_unit_tests_pass(build):
    result = subprocess.run(["ctest", "--test-dir", str(build), "--output-on-failure"], capture_output=True,
                            text=True, timeout=300)
    assert result.returncode == 0, result.stdout + result.stderr
    assert "100% tests passed" in result.stdout
    for name in ("desktop", "units", "settings", "service"):
        assert f" {name} " in result.stdout, name


def test_every_source_file_is_built():
    cmake = (CORE / "CMakeLists.txt").read_text()
    listed = set(re.findall(r"\bsrc/(\w+\.[ch])\b", cmake))
    assert listed | {"main.c"} == {p.name for p in (CORE / "src").glob("*.[ch]")}
    tests = re.search(r"foreach\(name ([^)]*)\)", cmake).group(1).split()
    assert sorted(f"test-{t}.c" for t in tests) == sorted(p.name for p in (CORE / "tests").glob("test-*.c"))


def test_version_is_the_packages(program):
    cmake = (CORE / "CMakeLists.txt").read_text()
    version = re.search(r"project\(mfruitos-core VERSION (\S+) ", cmake).group(1)
    changelog = (PACKAGE / "debian" / "changelog").read_text().splitlines()[0]
    assert changelog.startswith(f"mfruitos-core ({version}) "), changelog
    result = subprocess.run([str(program), "--version"], capture_output=True, text=True, timeout=10)
    assert result.stdout == f"mfruitos-core {version}\n"


# The interface and service files ----------------------------------------------------

def interfaces():
    """Each interface file's Gio.DBusInterfaceInfo."""
    infos = {}
    for name in (APPS, SETTINGS):
        node = Gio.DBusNodeInfo.new_for_xml((DBUS / f"{name}.xml").read_text())
        infos[name] = node.lookup_interface(name)
        assert infos[name] is not None, name
    return infos


def test_interface_files_name_their_interfaces():
    infos = interfaces()
    assert sorted(m.name for m in infos[APPS].methods) == ["Get", "Launch", "LaunchUris", "List"]
    assert sorted(p.name for p in infos[APPS].properties) == ["Running"]
    assert sorted(s.name for s in infos[APPS].signals) == ["AppsChanged"]
    assert sorted(m.name for m in infos[SETTINGS].methods) == ["Get", "List", "Reset", "Set"]
    assert sorted(s.name for s in infos[SETTINGS].signals) == ["Changed"]


def test_activation_and_unit_files():
    activation = GLib.KeyFile()
    activation.load_from_file(str(CORE / "org.mfruitos.Core1.service"), GLib.KeyFileFlags.NONE)
    assert activation.get_string("D-BUS Service", "Name") == NAME
    assert activation.get_string("D-BUS Service", "Exec") == "/usr/libexec/mfruitos-core"
    assert activation.get_string("D-BUS Service", "SystemdService") == "mfruitos-core.service"
    unit = (CORE / "mfruitos-core.service").read_text()
    for line in ("Type=dbus", f"BusName={NAME}", "ExecStart=/usr/libexec/mfruitos-core",
                 "PartOf=graphical-session.target", "Slice=session.slice"):
        assert f"\n{line}\n" in unit, line
    assert "\n[Install]" not in unit  # D-Bus starts it


# The service on a private session bus ---------------------------------------------

BUS_CONFIG = """<!DOCTYPE busconfig PUBLIC "-//freedesktop//DTD D-BUS Bus Configuration 1.0//EN"
 "http://www.freedesktop.org/standards/dbus/1.0/busconfig.dtd">
<busconfig>
  <type>session</type>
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
# An app that notes how it was started (its arguments, environment, parent
# and folder) in runs/<PID>.*, and with WAIT set runs until release exists.
APP_SCRIPT = """#!/bin/sh
runs=$(dirname "$0")/runs
mkdir -p "$runs"
printf '%s\\n' "$@" > "$runs/$$.args"
env > "$runs/$$.env"
echo "$PPID" > "$runs/$$.ppid"
pwd > "$runs/$$.pwd"
while [ -n "${WAIT:-}" ] && [ ! -e "$(dirname "$0")/release" ]; do sleep 0.05; done
"""


class Session:
    """A private session bus whose activatable services include
    mfruitos-core from the source tree, a person's folders with apps, and a
    client that keeps the signals it hears."""

    def __init__(self, root, program, systemd=False):
        self.root = root
        self.program = program
        self.home = root / "home"
        self.apps = self.home / ".local" / "share" / "applications"
        self.tools = root / "tools"
        self.config = self.home / ".config" / "mfruitos" / "settings.conf"
        self.defaults = root / "defaults"
        self.socket = root / "bus"
        self.address = f"unix:path={self.socket}"
        self.processes = []
        script = write(self.tools / "app.sh", APP_SCRIPT)
        script.chmod(0o755)
        self.runs = self.tools / "runs"
        app_file(self.apps, "org.example.Notes.desktop", f"""
            Name[fr]=Carnet
            GenericName=Notes
            Icon=org.example.Notes
            Keywords=write;
            Categories=Office;
            Path={self.tools}
            Exec={script} --open %F
            """, app_name="Notes")
        app_file(self.apps, "org.example.Waiter.desktop", f"Exec=/usr/bin/env WAIT=1 {script} %u\n",
                 app_name="Waiter")
        app_file(self.apps, "org.example.Hidden.desktop", "NoDisplay=true\n", app_name="Hidden Helper")
        app_file(self.apps, "org.example.Missing.desktop", "Exec=no-such-program-anywhere\n",
                 app_name="Missing")
        app_file(self.apps, "org.example.NotRunnable.desktop", "Exec=/etc/hostname\n", app_name="Not Runnable")
        write(self.defaults / "10-test.conf", "[appearance]\naccent='orange'\n[dock]\nsize=uint32 40\n")
        services = root / "services"
        write(services / f"{NAME}.service", f"""
            [D-BUS Service]
            Name={NAME}
            Exec={program} --debug
            """)
        (root / "bus.conf").write_text(BUS_CONFIG.format(socket=self.socket, services=services))
        # What D-Bus hands mfruitos-core when it starts it.
        self.env = {
            "PATH": os.environ.get("PATH", "/usr/bin:/bin"),
            "HOME": str(self.home),
            "XDG_DATA_DIRS": str(root / "no-system-apps"),
            "MFRUIT_OS_APPLICATIONS": str(root / "no-os-apps"),
            "MFRUITOS_SETTINGS_DEFAULTS": str(self.defaults),
            "XDG_CURRENT_DESKTOP": "mFruit:wlroots",
            "LANG": "C.UTF-8",
            "LANGUAGE": "fr",
            "STARTED_BY": "mfruitos-core",
            "DBUS_SESSION_BUS_ADDRESS": self.address,
        }
        # For a build with sanitizers.
        self.env.update({k: v for k, v in os.environ.items() if k in ("ASAN_OPTIONS", "UBSAN_OPTIONS")})
        self.log = root / "bus.log"
        self.spawn(["dbus-daemon", f"--config-file={root / 'bus.conf'}", "--nofork", "--nopidfile"])
        self.wait(self.socket.exists)
        self.connection = Gio.DBusConnection.new_for_address_sync(
            self.address, Gio.DBusConnectionFlags.AUTHENTICATION_CLIENT
            | Gio.DBusConnectionFlags.MESSAGE_BUS_CONNECTION, None, None)
        self.signals = []
        self.connection.signal_subscribe(None, None, None, PATH, None, Gio.DBusSignalFlags.NONE, self.heard)
        self.systemd_log = root / "systemd.jsonl"
        if systemd:
            self.spawn([sys.executable, str(Path(__file__).parent / "fakesystemd.py"), str(self.systemd_log)],
                       STARTED_BY="systemd")
            self.wait(lambda: self.has_owner("org.freedesktop.systemd1"))

    def spawn(self, argv, **extra):
        log = open(self.log, "a")
        self.processes.append(subprocess.Popen(argv, env={**self.env, **extra}, stdout=log, stderr=log))
        log.close()

    def heard(self, connection, sender, path, interface, name, parameters):
        self.signals.append((interface, name, parameters.unpack()))

    def wait(self, predicate, seconds=10):
        deadline = time.monotonic() + seconds
        while time.monotonic() < deadline:
            while GLib.MainContext.default().iteration(False):
                pass
            if predicate():
                return True
            time.sleep(0.02)
        raise AssertionError(f"timed out; the bus's log:\n{self.log.read_text()[-4000:]}")

    def has_owner(self, name):
        reply = self.connection.call_sync("org.freedesktop.DBus", "/org/freedesktop/DBus", "org.freedesktop.DBus",
                                          "NameHasOwner", GLib.Variant("(s)", (name,)), None,
                                          Gio.DBusCallFlags.NONE, -1, None)
        return reply.unpack()[0]

    def busctl(self, *args, check=True):
        """busctl --user call on the private bus, its reply as JSON."""
        result = subprocess.run(["busctl", "--user", "--json=short", "call", NAME, PATH, *args],
                                env={"PATH": self.env["PATH"], "DBUS_SESSION_BUS_ADDRESS": self.address},
                                capture_output=True, text=True, timeout=30)
        if check:
            assert result.returncode == 0, (args, result.stderr, self.log.read_text()[-3000:])
            return json.loads(result.stdout)["data"] if result.stdout.strip() else []
        return result

    def call(self, interface, method, parameters=None):
        """The method's reply, unpacked, or the D-Bus error's name."""
        try:
            reply = self.connection.call_sync(NAME, PATH, interface, method, parameters, None,
                                              Gio.DBusCallFlags.NONE, 30000, None)
        except GLib.Error as error:
            name = Gio.DBusError.get_remote_error(error)
            return name, error.message.removeprefix(f"GDBus.Error:{name}: ")
        return reply.unpack()

    def running(self):
        reply = self.connection.call_sync(NAME, PATH, "org.freedesktop.DBus.Properties", "Get",
                                          GLib.Variant("(ss)", (APPS, "Running")), None, Gio.DBusCallFlags.NONE,
                                          -1, None)
        return reply.unpack()[0]

    def run_of(self, pid):
        """What the test app noted when it ran as pid."""
        self.wait(lambda: (self.runs / f"{pid}.pwd").exists() and (self.runs / f"{pid}.pwd").read_text())
        notes = {kind: (self.runs / f"{pid}.{kind}").read_text() for kind in ("args", "env", "ppid", "pwd")}
        notes["args"] = notes["args"].splitlines()
        notes["env"] = dict(line.split("=", 1) for line in notes["env"].splitlines() if "=" in line)
        notes["ppid"] = int(notes["ppid"])
        notes["pwd"] = notes["pwd"].strip()
        return notes

    def core_pid(self):
        reply = self.connection.call_sync("org.freedesktop.DBus", "/org/freedesktop/DBus", "org.freedesktop.DBus",
                                          "GetConnectionUnixProcessID", GLib.Variant("(s)", (NAME,)), None,
                                          Gio.DBusCallFlags.NONE, -1, None)
        return reply.unpack()[0]

    def close(self):
        (self.tools / "release").touch()
        for process in reversed(self.processes):
            process.terminate()
            try:
                process.wait(10)
            except subprocess.TimeoutExpired:
                process.kill()
        # D-Bus started mfruitos-core; it ends when its bus does.
        time.sleep(0.2)


@pytest.fixture(scope="module")
def session(tmp_path_factory, program):
    if shutil.which("dbus-daemon") is None:
        pytest.skip("needs dbus-daemon")
    s = Session(tmp_path_factory.mktemp("core"), program)
    yield s
    s.close()


@pytest.fixture(scope="module")
def systemd_session(tmp_path_factory, program):
    if shutil.which("dbus-daemon") is None:
        pytest.skip("needs dbus-daemon")
    s = Session(tmp_path_factory.mktemp("core-systemd"), program, systemd=True)
    yield s
    s.close()


def unpack_apps(data):
    return [{k: v["data"] for k, v in app.items()} for app in data[0]]


@needs_busctl
def test_busctl_lists_the_apps(session):
    began = time.monotonic()
    apps = unpack_apps(session.busctl(APPS, "List"))
    # D-Bus started the service for the call.
    assert session.has_owner(NAME)
    print(f"first List, with D-Bus starting the service: {(time.monotonic() - began) * 1000:.0f} ms")
    # In the person's language (French here), by name; not the NoDisplay app.
    assert [a["name"] for a in apps] == ["Carnet", "Missing", "Not Runnable", "Waiter"]
    notes = apps[0]
    assert notes == {"id": "org.example.Notes.desktop", "name": "Carnet", "genericName": "Notes",
                     "comment": "", "icon": "org.example.Notes", "keywords": ["write"], "categories": ["Office"],
                     "terminal": False, "noDisplay": False, "running": False}
    hidden = session.busctl(APPS, "Get", "s", "org.example.Hidden")[0]
    assert hidden["noDisplay"]["data"] is True and hidden["id"]["data"] == "org.example.Hidden.desktop"


@needs_busctl
def test_busctl_launches_an_app(session):
    began = time.monotonic()
    [pid] = session.busctl(APPS, "Launch", "s", "org.example.Notes")
    print(f"Launch: {(time.monotonic() - began) * 1000:.0f} ms")
    run = session.run_of(pid)
    assert run["args"] == ["--open"]
    # With no systemd, mfruitos-core starts it, in its Path, with its own
    # environment.
    assert run["ppid"] == session.core_pid()
    assert run["pwd"] == str(session.tools)
    assert run["env"]["STARTED_BY"] == "mfruitos-core" and "XDG_ACTIVATION_TOKEN" not in run["env"]

    [pid] = session.busctl(APPS, "LaunchUris", "sasa{sv}", "org.example.Notes.desktop", "2", "/tmp/a b",
                           "file:///tmp/c%20d", "1", "activation-token", "s", "token-1")
    run = session.run_of(pid)
    assert run["args"] == ["--open", "/tmp/a b", "/tmp/c d"]
    assert run["env"]["XDG_ACTIVATION_TOKEN"] == "token-1" and run["env"]["DESKTOP_STARTUP_ID"] == "token-1"


def test_errors_have_names(session):
    error = "org.mfruitos.Core1.Error."
    assert session.call(APPS, "Get", GLib.Variant("(s)", ("nope",)))[0] == error + "NoSuchApp"
    assert session.call(APPS, "Launch", GLib.Variant("(s)", ("nope.desktop",)))[0] == error + "NoSuchApp"
    name, message = session.call(APPS, "Launch", GLib.Variant("(s)", ("org.example.Missing",)))
    assert name == error + "LaunchFailed" and message.startswith("Missing: "), message
    invalid = "org.freedesktop.DBus.Error.InvalidArgs"
    for uris, options in ((["https://example.com/"], {}), (["relative"], {}),
                          ([], {"activation-token": GLib.Variant("u", 1)})):
        reply = session.call(APPS, "LaunchUris", GLib.Variant("(sasa{sv})", ("org.example.Notes", uris, options)))
        assert reply[0] == invalid, reply
    # D-Bus checks the arguments against the interface file.
    assert session.call(APPS, "Launch", GLib.Variant("(i)", (1,)))[0] == invalid
    assert session.call(APPS, "Launch")[0] == invalid
    # Unknown options are ignored.
    options = {"later": GLib.Variant("b", True)}
    reply = session.call(APPS, "LaunchUris", GLib.Variant("(sasa{sv})", ("org.example.Notes", [], options)))
    assert isinstance(reply[0], int) and reply[0] > 0, reply


def test_running_follows_the_apps(session):
    # The apps the tests before started have ended.
    session.wait(lambda: session.running() == [])
    session.signals.clear()
    [pid] = session.call(APPS, "Launch", GLib.Variant("(s)", ("org.example.Waiter",)))
    assert session.running() == ["org.example.Waiter.desktop"]
    changed = (APPS, {"Running": ["org.example.Waiter.desktop"]}, [])
    session.wait(lambda: ("org.freedesktop.DBus.Properties", "PropertiesChanged", changed) in session.signals)
    [waiter] = [a for a in session.call(APPS, "List")[0] if a["id"] == "org.example.Waiter.desktop"]
    assert waiter["running"] is True
    (session.tools / "release").touch()
    try:
        session.wait(lambda: session.running() == [])
        session.wait(lambda: ("org.freedesktop.DBus.Properties", "PropertiesChanged", (APPS, {"Running": []}, []))
                     in session.signals)
    finally:
        (session.tools / "release").unlink()


def test_apps_changed_when_desktop_files_change(session):
    session.call(APPS, "List")
    session.signals.clear()
    app_file(session.apps / "more", "new.desktop", app_name="Brand New")
    session.wait(lambda: (APPS, "AppsChanged", ()) in session.signals)
    names = [a["name"] for a in session.call(APPS, "List")[0]]
    assert "Brand New" in names
    assert session.call(APPS, "Get", GLib.Variant("(s)", ("more-new",)))[0]["name"] == "Brand New"
    session.signals.clear()
    shutil.rmtree(session.apps / "more")
    session.wait(lambda: (APPS, "AppsChanged", ()) in session.signals)
    assert "Brand New" not in [a["name"] for a in session.call(APPS, "List")[0]]


def test_introspection_is_the_interface_files(session):
    session.call(APPS, "List")
    reply = session.connection.call_sync(NAME, PATH, "org.freedesktop.DBus.Introspectable", "Introspect", None,
                                         None, Gio.DBusCallFlags.NONE, -1, None)
    served = Gio.DBusNodeInfo.new_for_xml(reply.unpack()[0])

    def args(list_):
        return [(a.name, a.signature) for a in list_]

    def shape(info):
        return ({m.name: (args(m.in_args), args(m.out_args)) for m in info.methods},
                {s.name: args(s.args) for s in info.signals},
                {p.name: (p.signature, int(p.flags)) for p in info.properties})

    for name, info in interfaces().items():
        assert shape(served.lookup_interface(name)) == shape(info), name


@needs_busctl
def test_busctl_settings(session):
    session.signals.clear()
    assert session.busctl(SETTINGS, "Get", "s", "appearance.accent") == [{"type": "s", "data": "orange"}]
    assert session.busctl(SETTINGS, "Set", "sv", "appearance.accent", "s", "blue") == []
    assert session.busctl(SETTINGS, "Get", "s", "appearance.accent") == [{"type": "s", "data": "blue"}]
    assert session.busctl(SETTINGS, "Set", "sv", "dock.size", "u", "48") == []
    assert session.busctl(SETTINGS, "Set", "sv", "shell.recent", "as", "2", "a.desktop", "b.desktop") == []
    listed = session.busctl(SETTINGS, "List")[0]
    assert listed == {"appearance.accent": {"type": "s", "data": "blue"}, "dock.size": {"type": "u", "data": 48},
                      "shell.recent": {"type": "as", "data": ["a.desktop", "b.desktop"]}}
    assert session.config.read_text() == ("[appearance]\naccent='blue'\n\n[dock]\nsize=uint32 48\n\n"
                                          "[shell]\nrecent=['a.desktop', 'b.desktop']\n")
    assert session.busctl(SETTINGS, "Reset", "s", "appearance.accent") == []
    assert session.busctl(SETTINGS, "Reset", "s", "shell.recent") == []
    changed = "org.mfruitos.Core1.Settings", "Changed"
    session.wait(lambda: [s[2] for s in session.signals if s[:2] == changed] == [
        ({"appearance.accent": "blue"}, []), ({"dock.size": 48}, []),
        ({"shell.recent": ["a.desktop", "b.desktop"]}, []), ({"appearance.accent": "orange"}, []),
        ({}, ["shell.recent"])])

    for args, error in ((("Get", "s", "dock.missing"), "has no value and no default"),
                        (("Set", "sv", "dock.size", "i", "48"), "takes a value of type u, not i"),
                        (("Set", "sv", "NotAKey", "b", "true"), "is not a settings key")):
        result = session.busctl(SETTINGS, *args, check=False)
        assert result.returncode != 0 and error in result.stderr, (args, result.stderr)
    assert session.call(SETTINGS, "Get", GLib.Variant("(s)", ("dock.missing",)))[0] == \
        "org.mfruitos.Core1.Error.NotSet"
    assert session.call(SETTINGS, "Set", GLib.Variant("(sv)", ("dock.size", GLib.Variant("i", 1))))[0] == \
        "org.mfruitos.Core1.Error.WrongType"

    # A change made by hand is read and announced.
    session.signals.clear()
    session.config.write_text("[dock]\nsize=uint32 48\n[appearance]\nreduce-motion=true\n")
    session.wait(lambda: (SETTINGS, "Changed", ({"appearance.reduce-motion": True}, [])) in session.signals)


def test_a_second_service_does_not_start(session):
    session.call(APPS, "List")
    result = subprocess.run([str(session.program)], env=session.env, capture_output=True, text=True, timeout=30)
    assert result.returncode == 1 and "is another mfruitos-core running?" in result.stderr


# With a systemd user manager (the stand-in) ---------------------------------------

def transient_units(session):
    if not session.systemd_log.exists():
        return []
    return [json.loads(line) for line in session.systemd_log.read_text().splitlines()]


@needs_busctl
def test_systemd_starts_the_app_as_a_service(systemd_session):
    s = systemd_session
    [pid] = s.busctl(APPS, "LaunchUris", "sasa{sv}", "org.example.Notes", "1", "/tmp/x", "1", "activation-token",
                     "s", "token-2")
    run = s.run_of(pid)
    [unit] = transient_units(s)
    name = unit.pop("name")
    assert name.startswith("app-mfruit-org.example.Notes@") and name.endswith(".service"), name
    assert len(name) == len("app-mfruit-org.example.Notes@12345678.service"), name
    assert unit == {"mode": "fail", "properties": {
        "Description": "Carnet", "ExecStart": [[str(s.tools / "app.sh"), [str(s.tools / "app.sh"), "--open",
                                                                          "/tmp/x"], False]],
        "Type": "exec", "ExitType": "cgroup", "Slice": "app.slice", "CollectMode": "inactive-or-failed",
        "WorkingDirectory": str(s.tools), "AddRef": True,
        "Environment": ["XDG_ACTIVATION_TOKEN=token-2", "DESKTOP_STARTUP_ID=token-2"]}}
    # systemd, not mfruitos-core, started it, with its own environment.
    assert run["ppid"] != s.core_pid()
    assert run["env"]["STARTED_BY"] == "systemd" and run["env"]["XDG_ACTIVATION_TOKEN"] == "token-2"
    assert run["args"] == ["--open", "/tmp/x"]


def test_systemd_units_say_which_apps_run(systemd_session):
    s = systemd_session
    s.call(APPS, "List")
    s.wait(lambda: s.running() == [])
    s.signals.clear()
    [pid] = s.call(APPS, "Launch", GLib.Variant("(s)", ("org.example.Waiter",)))
    s.wait(lambda: s.running() == ["org.example.Waiter.desktop"])
    # Units of apps that other launchers started count too: the shell's
    # scopes, GNOME's; a unit of no installed app does not.
    fake = "org.mfruitos.Test.Systemd"

    def unit(method, name):
        s.connection.call_sync("org.freedesktop.systemd1", "/org/freedesktop/systemd1", fake, method,
                               GLib.Variant("(s)", (name,)), None, Gio.DBusCallFlags.NONE, -1, None)

    unit("AddUnit", "app-mfruit-org.example.Notes-1a2b3c.scope")
    unit("AddUnit", "app-gnome-org.example.Hidden-4242.scope")
    unit("AddUnit", "app-gnome-org.example.Unknown-4243.scope")
    s.wait(lambda: s.running() == ["org.example.Hidden.desktop", "org.example.Notes.desktop",
                                   "org.example.Waiter.desktop"])
    unit("RemoveUnit", "app-mfruit-org.example.Notes-1a2b3c.scope")
    s.wait(lambda: s.running() == ["org.example.Hidden.desktop", "org.example.Waiter.desktop"])
    (s.tools / "release").touch()
    try:
        s.wait(lambda: s.running() == ["org.example.Hidden.desktop"])
    finally:
        (s.tools / "release").unlink()
    unit("RemoveUnit", "app-gnome-org.example.Hidden-4242.scope")
    s.wait(lambda: s.running() == [])

    def announced():
        return [sig[2][1]["Running"] for sig in s.signals if sig[1] == "PropertiesChanged"]

    # The property can read [] before its signal has been heard here.
    s.wait(lambda: announced()[-1:] == [[]])
    # Each change was announced (some together: the units come quicker than
    # mfruitos-core reads them).
    states = announced()
    assert states[0] == ["org.example.Waiter.desktop"] and states[-1] == [], states
    for state in (["org.example.Hidden.desktop", "org.example.Notes.desktop", "org.example.Waiter.desktop"],
                  ["org.example.Hidden.desktop", "org.example.Waiter.desktop"], ["org.example.Hidden.desktop"]):
        assert state in states, states
    # Nothing is left loaded: the started units were let go once read.
    assert s.call(APPS, "Get", GLib.Variant("(s)", ("org.example.Waiter",)))[0]["running"] is False


def test_systemd_a_new_service_knows_what_runs(systemd_session):
    s = systemd_session
    s.call(APPS, "List")
    s.connection.call_sync("org.freedesktop.systemd1", "/org/freedesktop/systemd1", "org.mfruitos.Test.Systemd",
                           "AddUnit", GLib.Variant("(s)", ("app-gnome-org.example.Notes-77.scope",)), None,
                           Gio.DBusCallFlags.NONE, -1, None)
    try:
        s.wait(lambda: s.running() == ["org.example.Notes.desktop"])
        os.kill(s.core_pid(), signal.SIGTERM)
        s.wait(lambda: not s.has_owner(NAME))
        # Its first answer, as D-Bus starts it again.
        assert s.running() == ["org.example.Notes.desktop"]
    finally:
        s.connection.call_sync("org.freedesktop.systemd1", "/org/freedesktop/systemd1",
                               "org.mfruitos.Test.Systemd", "RemoveUnit",
                               GLib.Variant("(s)", ("app-gnome-org.example.Notes-77.scope",)), None,
                               Gio.DBusCallFlags.NONE, -1, None)
    s.wait(lambda: s.running() == [])


def test_systemd_start_failures(systemd_session):
    s = systemd_session
    error = "org.mfruitos.Core1.Error.LaunchFailed"
    name, message = s.call(APPS, "Launch", GLib.Variant("(s)", ("org.example.Missing",)))
    assert (name, message) == (error, "Missing: no-such-program-anywhere is not installed")
    name, message = s.call(APPS, "Launch", GLib.Variant("(s)", ("org.example.NotRunnable",)))
    assert name == error and "systemd could not start app-mfruit-org.example.NotRunnable@" in message, message
    assert "journalctl --user -u" in message
    # Every unit it started has been let go: none is left loaded.
    s.wait(lambda: s.running() == [])
    reply = s.connection.call_sync("org.freedesktop.systemd1", "/org/freedesktop/systemd1",
                                   "org.freedesktop.systemd1.Manager", "ListUnitsByPatterns",
                                   GLib.Variant("(asas)", ([], ["app-mfruit-*"])), None, Gio.DBusCallFlags.NONE, -1,
                                   None)
    assert reply.unpack()[0] == []
