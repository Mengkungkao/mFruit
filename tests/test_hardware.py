"""mfruitos-hardware (platform/hardware): org.mfruitos.Hardware1 on the
session bus.

The service is C, on GLib and libgudev. It is built here with CMake as the
package builds it, and its unit tests (platform/hardware/tests/) run with
ctest. Then it runs on a private session bus, started by D-Bus on the first
call, on a computer made of files: $MFRUITOS_HARDWARE_ROOT is put before the
/proc files and the buses' nodes it looks for, and the facts about boards are
the repository's own, from hardware/.

Needs CMake, a C compiler, libgudev's headers (libgudev-1.0-dev), PyGObject
and dbus-daemon. $MFRUITOS_HARDWARE_BUILD names a build folder to test instead
of building one (a build with sanitizers, say).
"""

import configparser
import os
import re
import shutil
import subprocess
import time
from pathlib import Path

import pytest

gi = pytest.importorskip("gi")
gi.require_version("Gio", "2.0")
from gi.repository import Gio, GLib  # noqa: E402

REPO = Path(__file__).resolve().parent.parent
HARDWARE = REPO / "platform" / "hardware"
FACTS = REPO / "hardware"
PI4 = FACTS / "profiles" / "raspberry-pi-4"
DBUS = REPO / "platform" / "dbus"

NAME = "org.mfruitos.Hardware1"
PATH = "/org/mfruitos/Hardware1"
BOARD = "org.mfruitos.Hardware1.Board"
PROPERTIES = "org.freedesktop.DBus.Properties"
SYSTEM_NAME = "org.mfruitos.System1"
SYSTEM_PATH = "/org/mfruitos/System1"
SYSTEM_SETTINGS = "org.mfruitos.System1.Settings"


def write(path, text):
    path = Path(path)
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_text(text)
    return path


# The build ----------------------------------------------------------------------

@pytest.fixture(scope="session")
def build(tmp_path_factory):
    """A build folder of platform/hardware, with mfruitos-hardware and the
    unit tests in it."""
    given = os.environ.get("MFRUITOS_HARDWARE_BUILD")
    if given:
        return Path(given)
    if shutil.which("cmake") is None:
        pytest.skip("needs cmake")
    folder = tmp_path_factory.mktemp("hardware-build")
    configure = subprocess.run(["cmake", "-S", str(HARDWARE), "-B", str(folder), "-DCMAKE_BUILD_TYPE=RelWithDebInfo"],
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
    return build / "mfruitos-hardware"


def test_unit_tests_pass(build):
    result = subprocess.run(["ctest", "--test-dir", str(build), "--output-on-failure"], capture_output=True,
                            text=True, timeout=300)
    assert result.returncode == 0, result.stdout + result.stderr
    assert "100% tests passed" in result.stdout
    for path in (HARDWARE / "tests").glob("test-*.c"):
        assert f" {path.stem.removeprefix('test-')} " in result.stdout, path.name


def test_version(program):
    cmake = (HARDWARE / "CMakeLists.txt").read_text()
    version = re.search(r"project\(mfruitos-hardware VERSION (\S+) ", cmake).group(1)
    result = subprocess.run([str(program), "--version"], capture_output=True, text=True, timeout=10)
    assert result.stdout == f"mfruitos-hardware {version}\n"


# The files --------------------------------------------------------------------------

def test_activation_and_unit_files():
    activation = GLib.KeyFile()
    activation.load_from_file(str(HARDWARE / "org.mfruitos.Hardware1.service"), GLib.KeyFileFlags.NONE)
    assert activation.get_string("D-BUS Service", "Name") == NAME
    assert activation.get_string("D-BUS Service", "Exec") == "/usr/libexec/mfruitos-hardware"
    assert activation.get_string("D-BUS Service", "SystemdService") == "mfruitos-hardware.service"
    unit = (HARDWARE / "mfruitos-hardware.service").read_text()
    # It has to run before anything is plugged in, so the desktop session
    # wants it, and it goes with the session.
    for line in ("Type=dbus", f"BusName={NAME}", "ExecStart=/usr/libexec/mfruitos-hardware",
                 "PartOf=graphical-session.target", "Slice=session.slice", "WantedBy=mfruitos-session.target"):
        assert f"\n{line}\n" in unit, line


def board_conf(folder):
    conf = configparser.ConfigParser(delimiters="=", interpolation=None)
    conf.optionxform = str
    conf.read_string((folder / "board.conf").read_text())
    return conf


def test_the_pi_4_profile():
    conf = board_conf(PI4)
    # The 40 pins, each GPIO once.
    assert list(conf["Header"]) == [str(n) for n in range(1, 41)]
    names = [value.split(";")[0] for value in conf["Header"].values()]
    assert sorted(int(n[4:]) for n in names if n.startswith("GPIO")) == list(range(28))
    assert [names.count(n) for n in ("3V3", "5V", "GND")] == [2, 2, 8]
    # The nodes are those that the shell scripts read.
    nodes = dict(re.findall(r'^(\w+)="?([^"\n]+)"?$', (PI4 / "interfaces.env").read_text(), re.M))
    buses = {name: value.strip(";").split(";") for name, value in conf["Buses"].items()}
    assert buses == {"i2c": nodes["i2c_node"].split(), "spi": nodes["spi_nodes"].split(),
                     "serial": nodes["serial_node"].split()}


# The service on a private session bus -----------------------------------------------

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


class Bus:
    """A private bus, and a client on it."""

    def __init__(self, folder, services=None, wrapper=(), env=None):
        folder.mkdir()
        self.log = folder / "log"
        self.socket = folder / "bus"
        self.address = f"unix:path={self.socket}"
        for name, program in (services or {}).items():
            write(folder / "services" / f"{name}.service", f"[D-BUS Service]\nName={name}\nExec={program}\n")
        (folder / "services").mkdir(exist_ok=True)
        (folder / "bus.conf").write_text(BUS_CONFIG.format(socket=self.socket, services=folder / "services"))
        with open(self.log, "w") as log:
            self.daemon = subprocess.Popen(
                [*wrapper, "dbus-daemon", f"--config-file={folder / 'bus.conf'}", "--nofork", "--nopidfile"],
                env={**(env or os.environ), "DBUS_SESSION_BUS_ADDRESS": self.address}, stdout=log, stderr=log)
        self.wait(self.socket.exists)
        self.connection = Gio.DBusConnection.new_for_address_sync(
            self.address, Gio.DBusConnectionFlags.AUTHENTICATION_CLIENT
            | Gio.DBusConnectionFlags.MESSAGE_BUS_CONNECTION, None, None)
        self.connection.set_exit_on_close(False)

    @staticmethod
    def iterate():
        while GLib.MainContext.default().iteration(False):
            pass

    def wait(self, predicate, seconds=15):
        deadline = time.monotonic() + seconds
        while time.monotonic() < deadline:
            self.iterate()
            result = predicate()
            if result:
                return result
            time.sleep(0.01)
        raise AssertionError(f"timed out; the bus's log:\n{self.log.read_text()[-4000:]}")

    def call(self, name, path, interface, method, parameters=None):
        """The method's reply, unpacked; stand-ins in this process answer
        meanwhile. A D-Bus error is raised."""
        replies = []
        self.connection.call(name, path, interface, method, parameters, None, Gio.DBusCallFlags.NONE, 20000, None,
                             lambda source, result: replies.append(result))
        [result] = self.wait(lambda: replies, 25)
        return self.connection.call_finish(result).unpack()

    def own(self, name):
        reply = self.call("org.freedesktop.DBus", "/org/freedesktop/DBus", "org.freedesktop.DBus", "RequestName",
                          GLib.Variant("(su)", (name, 0)))
        assert reply == (1,)

    def close(self):
        self.connection.close_sync(None)
        self.daemon.terminate()
        self.daemon.wait(10)


class Computer:
    """A computer made of files, with mfruitos-hardware on its session bus."""

    def __init__(self, folder, program):
        self.folder = folder
        self.root = folder / "root"
        self.set_board("Raspberry Pi 4 Model B Rev 1.5", ("raspberrypi,4-model-b", "brcm,bcm2711"))
        write(self.root / "proc/meminfo", "MemTotal:        3886772 kB\nMemFree:          200000 kB\n")
        self.system = Bus(folder / "system")
        self.env = {
            "PATH": os.environ.get("PATH", "/usr/bin:/bin"),
            "HOME": str(folder),
            "LANG": "C.UTF-8",
            "MFRUITOS_HARDWARE_ROOT": str(self.root),
            "MFRUITOS_HARDWARE_DATA": str(FACTS),
            "MFRUITOS_HARDWARE_DEBUG": "1",
            "DBUS_SYSTEM_BUS_ADDRESS": self.system.address,
        }
        # For a build with sanitizers.
        self.env.update({k: v for k, v in os.environ.items() if k in ("ASAN_OPTIONS", "UBSAN_OPTIONS")})
        self.program = program
        self.session = None

    def set_board(self, model, compatible):
        write(self.root / "proc/device-tree/model", model + "\0")
        write(self.root / "proc/device-tree/compatible", "\0".join(compatible) + "\0")

    def start(self):
        """The person logs in: a session bus. D-Bus starts the service when
        it is called."""
        self.session = Bus(self.folder / "session", {NAME: self.program}, env=self.env)

    def call(self, interface, method, parameters=None):
        return self.session.call(NAME, PATH, interface, method, parameters)

    def properties(self, interface):
        return self.call(PROPERTIES, "GetAll", GLib.Variant("(s)", (interface,)))[0]

    def close(self):
        if self.session is not None:
            self.session.close()
        self.system.close()


@pytest.fixture
def computer(tmp_path, program):
    if shutil.which("dbus-daemon") is None:
        pytest.skip("needs dbus-daemon")
    c = Computer(tmp_path, program)
    yield c
    c.close()


def test_it_serves_the_interface_files(computer):
    computer.start()
    [xml] = computer.call("org.freedesktop.DBus.Introspectable", "Introspect")
    served = Gio.DBusNodeInfo.new_for_xml(xml)
    files = sorted(DBUS.glob(f"{NAME}.*.xml"))
    assert files
    for path in files:
        wanted = Gio.DBusNodeInfo.new_for_xml(path.read_text()).lookup_interface(path.stem)
        got = served.lookup_interface(path.stem)
        assert got is not None, path.stem
        for kind in ("methods", "signals", "properties"):
            def members(info):
                return sorted((m.name, m.signature if kind == "properties" else "") for m in getattr(info, kind) or [])
            assert members(got) == members(wanted), (path.stem, kind)
        # Each property has a value of its type.
        assert set(computer.properties(path.stem)) == {p.name for p in wanted.properties or []}


def test_the_board(computer):
    computer.start()
    assert computer.properties(BOARD) == {"Model": "Raspberry Pi 4 Model B Rev 1.5", "Profile": "raspberry-pi-4",
                                          "Memory": 4 * 1024 ** 3}


def test_the_header(computer):
    computer.start()
    [pins] = computer.call(BOARD, "GetHeader")
    assert [p["pin"] for p in pins] == list(range(1, 41))
    assert pins[0] == {"pin": 1, "name": "3V3", "gpio": -1, "functions": []}
    assert pins[2] == {"pin": 3, "name": "GPIO2", "gpio": 2, "functions": ["SDA"]}
    assert pins[11] == {"pin": 12, "name": "GPIO18", "gpio": 18, "functions": ["PCM_CLK", "PWM0"]}


def test_a_board_it_does_not_know(computer):
    computer.set_board("Some Other Board", ("someone,other-board",))
    computer.start()
    values = computer.properties(BOARD)
    assert (values["Model"], values["Profile"]) == ("Some Other Board", "")
    assert computer.call(BOARD, "GetHeader") == ([],)
    # It cannot say which buses are the header's.
    assert computer.call(BOARD, "GetInterfaces") == ({},)


def nodes_of(bus):
    return board_conf(PI4)["Buses"][bus].strip(";").split(";")


def test_the_interfaces_that_are_on(computer):
    [i2c] = nodes_of("i2c")
    first, second = nodes_of("spi")
    write(computer.root / i2c.lstrip("/"), "")
    # A HAT's driver has taken the first of SPI's two.
    write(computer.root / second.lstrip("/"), "")
    computer.start()
    off = {"on": False, "devices": []}
    assert computer.call(BOARD, "GetInterfaces") == (
        {"i2c": {"on": True, "devices": [i2c]}, "spi": {"on": True, "devices": [second]}, "serial": off},)
    # Turned off, and another one on: it looks each time it is asked.
    (computer.root / i2c.lstrip("/")).unlink()
    [serial] = nodes_of("serial")
    write(computer.root / serial.lstrip("/"), "")
    [interfaces] = computer.call(BOARD, "GetInterfaces")
    assert interfaces["i2c"] == off
    assert interfaces["serial"] == {"on": True, "devices": [serial]}


SYSTEM_XML = f"""<node><interface name="{SYSTEM_SETTINGS}">
  <method name="Get"><arg name="name" type="s" direction="in"/><arg name="value" type="v" direction="out"/></method>
</interface></node>"""


def fake_system(bus, answer):
    """mfruitos-system, whose camera setting is answer; an exception is a
    D-Bus error, None no answer at all."""
    asked = []

    def called(connection, sender, path, interface, method, parameters, invocation):
        asked.append(parameters.unpack())
        if isinstance(answer, Exception):
            invocation.return_dbus_error("org.freedesktop.DBus.Error.Failed", str(answer))
        elif answer is not None:
            invocation.return_value(GLib.Variant("(v)", (answer,)))

    info = Gio.DBusNodeInfo.new_for_xml(SYSTEM_XML).lookup_interface(SYSTEM_SETTINGS)
    bus.connection.register_object(SYSTEM_PATH, info, called, None, None)
    bus.own(SYSTEM_NAME)
    return asked


@pytest.mark.parametrize("on", [True, False])
def test_the_camera_is_as_settings_has_it(computer, on):
    asked = fake_system(computer.system, GLib.Variant("b", on))
    computer.start()
    [interfaces] = computer.call(BOARD, "GetInterfaces")
    assert interfaces["camera"] == {"on": on}
    assert asked == [("camera",)]


@pytest.mark.parametrize("answer", [RuntimeError("raspi-config failed"), GLib.Variant("s", "yes")],
                         ids=["error", "not a boolean"])
def test_without_a_camera_setting_the_rest_is_there(computer, answer):
    fake_system(computer.system, answer)
    computer.start()
    [interfaces] = computer.call(BOARD, "GetInterfaces")
    assert sorted(interfaces) == ["i2c", "serial", "spi"]


def test_a_call_that_is_not_in_the_interface(computer):
    computer.start()
    with pytest.raises(GLib.Error) as error:
        computer.call(BOARD, "GetHeader", GLib.Variant("(s)", ("extra",)))
    assert "InvalidArgs" in error.value.message
