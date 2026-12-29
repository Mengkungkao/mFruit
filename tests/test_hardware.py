"""mfruitos-hardware (platform/hardware): org.mfruitos.Hardware1 on the
session bus.

The service is C, on GLib and libgudev. It is built here with CMake as the
package builds it, and its unit tests (platform/hardware/tests/) run with
ctest. Then it runs on a private session bus, started by D-Bus on the first
call, on a computer made of files: $MFRUITOS_HARDWARE_ROOT is put before the
/proc files and the buses' nodes it looks for, and the facts about boards are
the repository's own, from hardware/. Its USB devices are umockdev's: the
service sees a /sys, a /dev and udev events of the test's making. A stand-in
for the shell keeps the notifications.

Needs CMake, a C compiler, libgudev's headers (libgudev-1.0-dev), PyGObject,
dbus-daemon and umockdev (umockdev, gir1.2-umockdev-1.0). $MFRUITOS_HARDWARE_BUILD names a build folder to test instead
of building one (a build with sanitizers, say).
"""

import configparser
import json
import os
import re
import shutil
import subprocess
import sys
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
SERIAL = "org.mfruitos.Hardware1.Serial"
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
        self.connection = self.wait(self.connect)
        self.connection.set_exit_on_close(False)

    def connect(self):
        """A connection, or None: the socket is there a moment before
        dbus-daemon listens on it."""
        try:
            return Gio.DBusConnection.new_for_address_sync(
                self.address, Gio.DBusConnectionFlags.AUTHENTICATION_CLIENT
                | Gio.DBusConnectionFlags.MESSAGE_BUS_CONNECTION, None, None)
        except GLib.Error:
            return None

    @staticmethod
    def iterate():
        while GLib.MainContext.default().iteration(False):
            pass

    def wait(self, predicate, seconds=10):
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


# USB serial devices -----------------------------------------------------------------

NOTIFICATIONS = "org.freedesktop.Notifications"
NOTIFICATIONS_XML = f"""<node><interface name="{NOTIFICATIONS}">
  <method name="Notify">
    <arg type="s" direction="in"/><arg type="u" direction="in"/><arg type="s" direction="in"/>
    <arg type="s" direction="in"/><arg type="s" direction="in"/><arg type="as" direction="in"/>
    <arg type="a{{sv}}" direction="in"/><arg type="i" direction="in"/><arg type="u" direction="out"/>
  </method>
</interface></node>"""
# What the owner's ESP32-C3 gives, plugged into the Pi 4B on 2026-12-29.
ESP32_C3 = {"vendor": "303a", "product": "1001", "manufacturer": "Espressif", "name": "USB JTAG/serial debug unit",
            "serial": "84:C7:BB:F5:16:34"}
# A board with a USB chip of Silicon Labs; the database's name is udev's.
CP2102 = {"vendor": "10c4", "product": "ea60", "manufacturer": "Silicon Labs",
          "name": "CP2102 USB to UART Bridge Controller", "serial": "0001", "database": "CP210x UART Bridge"}
# A clone with a chip that says nothing at all.
NAMELESS = {"vendor": "1234", "product": "5678"}


class Usb:
    """USB devices made with umockdev, by fakeusb.py."""

    def __init__(self, env):
        self.process = subprocess.Popen([sys.executable, str(Path(__file__).parent / "fakeusb.py")],
                                        env={**os.environ, **env}, stdin=subprocess.PIPE, stdout=subprocess.PIPE,
                                        stderr=subprocess.PIPE, text=True)
        self.root = self.answer()

    def answer(self):
        line = self.process.stdout.readline()
        assert line, self.process.communicate()[1]
        return json.loads(line)

    def ask(self, method, *arguments):
        self.process.stdin.write(json.dumps([method, *arguments]) + "\n")
        self.process.stdin.flush()
        return self.answer()

    def add(self, *arguments):
        return self.ask("add_device", *arguments)

    def close(self):
        self.process.communicate(timeout=10)

    def node(self, port):
        return Path(self.root) / "dev" / port

    def plug(self, what, ports, place="1-1.2", mode=0o600):
        """The device what in the USB socket place, with these ports, whose
        nodes have mode."""
        attributes = ["idVendor", what["vendor"], "idProduct", what["product"], "busnum", "1", "devnum", "6"]
        for attribute, key in (("manufacturer", "manufacturer"), ("product", "name"), ("serial", "serial")):
            if key in what:
                attributes += [attribute, what[key]]
        device = self.add("usb", place, None, attributes,
                                      ["DEVTYPE", "usb_device", "PRODUCT", f"{what['vendor']}/{what['product']}/101"])
        paths = [device]
        for number, port in enumerate(ports):
            # As the kernel and udev do before anyone hears of it.
            self.node(port).parent.mkdir(exist_ok=True)
            self.node(port).touch()
            self.node(port).chmod(mode)
            interface = self.add("usb", f"{place}:1.{number}", device, ["bInterfaceNumber", f"0{number}"],
                                             ["DEVTYPE", "usb_interface"])
            properties = ["DEVNAME", f"/dev/{port}", "ID_BUS", "usb", "ID_VENDOR_ID", what["vendor"],
                          "ID_MODEL_ID", what["product"], "ID_USB_INTERFACE_NUM", f"0{number}",
                          "DEVLINKS", f"/dev/serial/by-path/{place}-{number} /dev/serial/by-id/usb-{port}-if0{number}"]
            if "database" in what:
                properties += ["ID_MODEL_FROM_DATABASE", what["database"]]
            paths += [interface, self.add("tty", port, interface, ["dev", f"166:{number}"], properties)]
        return paths

    def unplug(self, paths):
        for path in reversed(paths):
            self.ask("uevent", path, "remove")
            self.ask("remove_device", path)
            if "/tty/" in path:
                self.node(Path(path).name).unlink()


UMOCKDEV = {"LD_PRELOAD": "libumockdev-preload.so.0"}


@pytest.fixture(scope="session")
def umockdev():
    probe = subprocess.run([sys.executable, "-c", "import gi; gi.require_version('UMockdev', '1.0'); "
                            "from gi.repository import UMockdev; bed = UMockdev.Testbed.new(); "
                            "assert UMockdev.in_mock_environment()"],
                           env={**os.environ, **UMOCKDEV}, capture_output=True, text=True)
    if probe.returncode != 0:
        pytest.skip("needs umockdev")


@pytest.fixture
def usb(computer, umockdev):
    sockets = Usb(UMOCKDEV)
    computer.env["UMOCKDEV_DIR"] = sockets.root
    if "LD_LIBRARY_PATH" in os.environ:
        computer.env["LD_LIBRARY_PATH"] = os.environ["LD_LIBRARY_PATH"]
    # The service sees them, and dbus-daemon, which starts it, does not.
    computer.program = write(computer.folder / "service", f"#!/bin/sh\nLD_PRELOAD={UMOCKDEV['LD_PRELOAD']} "
                                                          f"exec {computer.program}\n")
    computer.program.chmod(0o755)
    yield sockets
    sockets.close()


class Shell:
    """The shell's notifications: what it was asked to show, as (summary,
    body, the ID of the one it is to replace)."""

    def __init__(self, bus):
        self.shown = []
        self.raw = []
        info = Gio.DBusNodeInfo.new_for_xml(NOTIFICATIONS_XML).lookup_interface(NOTIFICATIONS)
        bus.connection.register_object("/org/freedesktop/Notifications", info, self.called, None, None)
        bus.own(NOTIFICATIONS)

    def called(self, connection, sender, path, interface, method, parameters, invocation):
        app, replaces, icon, summary, body, actions, hints, timeout = parameters.unpack()
        self.shown.append((summary, body, replaces))
        self.raw.append((app, icon, actions, hints, timeout))
        invocation.return_value(GLib.Variant("(u)", (replaces or len(self.shown) + 40,)))


@pytest.fixture
def desk(computer, usb):
    """A computer with USB sockets, someone logged in and the service
    running: what a test plugs in now is announced."""
    computer.signals = []
    return computer


def log_in(computer, shell=True):
    computer.start()
    bus = computer.session
    bus.connection.signal_subscribe(NAME, None, None, PATH, None, Gio.DBusSignalFlags.NONE,
                                    lambda c, s, p, interface, name, parameters:
                                    computer.signals.append((interface, name, parameters.unpack())))
    result = Shell(bus) if shell else None
    computer.properties(BOARD)  # it runs
    return result


def devices(computer):
    return computer.properties(SERIAL)["Devices"]


def quiet(computer, seconds=1.0):
    """Long enough for a notification that should not come."""
    deadline = time.monotonic() + seconds
    while time.monotonic() < deadline:
        computer.session.iterate()
        time.sleep(0.01)


def test_an_esp32_plugged_in_is_announced_with_its_port(desk, usb):
    shell = log_in(desk)
    usb.plug(ESP32_C3, ["ttyACM0"])
    desk.session.wait(lambda: shell.shown)
    assert shell.shown == [("ESP32 board connected", "Port: /dev/ttyACM0", 0)]
    [(app, icon, actions, hints, timeout)] = shell.raw
    assert app == "USB" and actions == [] and timeout == -1
    # A picture of its own, a file that is installed with it.
    assert icon == str(FACTS / "board.svg") and Path(icon).is_file()
    quiet(desk)
    assert len(shell.shown) == 1


def test_the_device_over_dbus(desk, usb):
    log_in(desk)
    assert devices(desk) == []
    usb.plug(ESP32_C3, ["ttyACM0"])
    [device] = desk.session.wait(lambda: devices(desk))
    assert device == {"port": "/dev/ttyACM0", "name": "ESP32 board", "manufacturer": "Espressif",
                      "product": "USB JTAG/serial debug unit", "serialNumber": "84:C7:BB:F5:16:34",
                      "vendorId": "303a", "productId": "1001", "link": "/dev/serial/by-id/usb-ttyACM0-if00",
                      "usable": True}
    assert (SERIAL, "DeviceAdded", (device,)) in desk.signals
    assert (PROPERTIES, "PropertiesChanged", (SERIAL, {"Devices": [device]}, [])) in desk.signals


def test_unplugging_takes_it_away(desk, usb):
    shell = log_in(desk)
    paths = usb.plug(ESP32_C3, ["ttyACM0"])
    desk.session.wait(lambda: shell.shown)
    desk.signals.clear()
    usb.unplug(paths)
    desk.session.wait(lambda: (SERIAL, "DeviceRemoved", ("/dev/ttyACM0",)) in desk.signals)
    assert (PROPERTIES, "PropertiesChanged", (SERIAL, {"Devices": []}, [])) in desk.signals
    assert devices(desk) == []


def test_what_is_there_at_login_is_listed_and_not_announced(desk, usb):
    usb.plug(CP2102, ["ttyUSB1"], "1-1.3")
    usb.plug(ESP32_C3, ["ttyACM0"])
    shell = log_in(desk)
    assert [d["port"] for d in devices(desk)] == ["/dev/ttyACM0", "/dev/ttyUSB1"]
    quiet(desk)
    assert shell.shown == []


@pytest.mark.parametrize("what, name", [
    (CP2102, "CP210x UART Bridge"),
    ({k: v for k, v in CP2102.items() if k != "database"}, "CP2102 USB to UART Bridge Controller"),
    (NAMELESS, "USB serial device"),
], ids=["udev's name", "its own name", "no name"])
def test_the_name(desk, usb, what, name):
    shell = log_in(desk)
    usb.plug(what, ["ttyUSB0"])
    desk.session.wait(lambda: shell.shown)
    assert shell.shown == [(f"{name} connected", "Port: /dev/ttyUSB0", 0)]


def test_a_name_that_is_no_name(desk, usb):
    """A device says what it likes: one line comes of it, not too long."""
    shell = log_in(desk)
    usb.plug({**NAMELESS, "name": "Evil\n\x1b[31m  board \t" + "x" * 200}, ["ttyUSB0"])
    desk.session.wait(lambda: shell.shown)
    [(summary, body, _)] = shell.shown
    assert summary.startswith("Evil [31m board xxx") and summary.endswith("x… connected")
    assert len(summary) <= 64 + len("… connected")


def test_an_esp32_that_restarts_is_announced_once(desk, usb):
    """With its own USB it leaves and comes back each time."""
    shell = log_in(desk)
    paths = usb.plug(ESP32_C3, ["ttyACM0"])
    desk.session.wait(lambda: shell.shown)
    for _ in range(3):
        desk.signals.clear()
        usb.unplug(paths)
        paths = usb.plug(ESP32_C3, ["ttyACM0"])
        # The apps hear of it each time.
        desk.session.wait(lambda: any(name == "DeviceAdded" for _, name, _ in desk.signals))
        assert (SERIAL, "DeviceRemoved", ("/dev/ttyACM0",)) in desk.signals
        quiet(desk, 0.6)
    assert len(shell.shown) == 1


def test_one_there_at_login_that_restarts_is_not_announced(desk, usb):
    paths = usb.plug(ESP32_C3, ["ttyACM0"])
    shell = log_in(desk)
    usb.unplug(paths)
    usb.plug(ESP32_C3, ["ttyACM0"])
    desk.session.wait(lambda: any(name == "DeviceAdded" for _, name, _ in desk.signals))
    quiet(desk)
    assert shell.shown == []


def test_back_on_another_port_is_announced_again(desk, usb):
    """A program held the old port open, so it got the next one: the port
    named before is wrong now."""
    shell = log_in(desk)
    paths = usb.plug(ESP32_C3, ["ttyACM0"])
    desk.session.wait(lambda: shell.shown)
    usb.unplug(paths)
    usb.plug(ESP32_C3, ["ttyACM1"])
    desk.session.wait(lambda: len(shell.shown) == 2)
    # In place of the first.
    assert shell.shown[1] == ("ESP32 board connected", "Port: /dev/ttyACM1", 41)


def test_plugged_in_again_later_is_announced_again(desk, usb):
    desk.env["MFRUITOS_HARDWARE_RETURN_MS"] = "300"
    shell = log_in(desk)
    paths = usb.plug(ESP32_C3, ["ttyACM0"])
    desk.session.wait(lambda: shell.shown)
    usb.unplug(paths)
    quiet(desk, 0.6)
    usb.plug(ESP32_C3, ["ttyACM0"])
    desk.session.wait(lambda: len(shell.shown) == 2)
    assert shell.shown[1] == ("ESP32 board connected", "Port: /dev/ttyACM0", 41)


def test_a_shell_that_restarted_counts_from_the_start(desk, usb):
    """The ID of a notification from before may be another app's now."""
    desk.env["MFRUITOS_HARDWARE_RETURN_MS"] = "0"
    shell = log_in(desk)
    paths = usb.plug(ESP32_C3, ["ttyACM0"])
    desk.session.wait(lambda: shell.shown)
    quiet(desk, 0.1)
    bus = desk.session
    for method, arguments in (("ReleaseName", GLib.Variant("(s)", (NOTIFICATIONS,))),
                              ("RequestName", GLib.Variant("(su)", (NOTIFICATIONS, 0)))):
        assert bus.call("org.freedesktop.DBus", "/org/freedesktop/DBus", "org.freedesktop.DBus", method,
                        arguments) == (1,)
    usb.unplug(paths)
    usb.plug(ESP32_C3, ["ttyACM0"])
    desk.session.wait(lambda: len(shell.shown) == 2)
    assert shell.shown[1] == ("ESP32 board connected", "Port: /dev/ttyACM0", 0)


def test_unplugged_at_once_is_not_announced(desk, usb):
    shell = log_in(desk)
    usb.unplug(usb.plug(ESP32_C3, ["ttyACM0"]))
    quiet(desk)
    assert shell.shown == [] and devices(desk) == []


def test_a_device_with_two_ports_is_announced_once(desk, usb):
    shell = log_in(desk)
    usb.plug(CP2102, ["ttyUSB0", "ttyUSB1"])
    desk.session.wait(lambda: shell.shown)
    quiet(desk)
    assert shell.shown == [("CP210x UART Bridge connected", "Ports: /dev/ttyUSB0, /dev/ttyUSB1", 0)]


def test_two_devices_of_a_kind_are_two(desk, usb):
    shell = log_in(desk)
    usb.plug(CP2102, ["ttyUSB0"], "1-1.2")
    usb.plug(CP2102, ["ttyUSB1"], "1-1.3")
    desk.session.wait(lambda: len(shell.shown) == 2)
    assert sorted(shell.shown) == [("CP210x UART Bridge connected", "Port: /dev/ttyUSB0", 0),
                                   ("CP210x UART Bridge connected", "Port: /dev/ttyUSB1", 0)]


def test_a_port_the_person_may_not_use(desk, usb):
    if os.geteuid() == 0:
        pytest.skip("root may use every port")
    shell = log_in(desk)
    usb.plug(ESP32_C3, ["ttyACM0"], mode=0)
    desk.session.wait(lambda: shell.shown)
    [(summary, body, _)] = shell.shown
    assert summary == "ESP32 board connected"
    group = subprocess.run(["id", "-gn"], capture_output=True, text=True).stdout.strip()
    assert body == f"Port: /dev/ttyACM0\nYou cannot use it yet: you are not in the group {group}."
    assert devices(desk)[0]["usable"] is False


def test_other_serial_ports_are_none_of_these(desk, usb):
    usb.add("tty", "ttyS0", None, [], ["DEVNAME", "/dev/ttyS0"])
    shell = log_in(desk)
    usb.add("tty", "ttyAMA0", None, [], ["DEVNAME", "/dev/ttyAMA0"])
    quiet(desk)
    assert devices(desk) == [] and shell.shown == []


def test_without_the_shell_it_goes_on(desk, usb):
    log_in(desk, shell=False)
    paths = usb.plug(ESP32_C3, ["ttyACM0"])
    desk.session.wait(lambda: devices(desk))
    quiet(desk)
    usb.unplug(paths)
    # The same service: one that had ended would not have sent this.
    desk.session.wait(lambda: (SERIAL, "DeviceRemoved", ("/dev/ttyACM0",)) in desk.signals)


def test_names_for_usb_devices():
    conf = configparser.ConfigParser(delimiters="=", interpolation=None)
    conf.read_string((FACTS / "usb-serial.conf").read_text())
    for ids in conf.sections():
        assert re.fullmatch(r"[0-9a-f]{4}:[0-9a-f]{4}", ids), ids
        assert conf[ids]["Name"], ids
