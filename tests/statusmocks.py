"""Stand-ins for what the shell's status bar reads: NetworkManager, UPower
and BlueZ on a private bus that plays the system bus (python-dbusmock's
templates), and a made-up hardware monitor with a low-voltage alarm.

The test sets the values, the shell logs what it shows (the debug messages
of mfruit.shell.status), and the test changes the values to see the shell
follow the signals. A plain file plays /dev/rfkill, to see what Control
Centre writes to it. A folder plays udev, with a file for each keyboard
connected: one at first.
"""

import os
import subprocess
import time
from pathlib import Path

# A bus anyone may use, for the root test and the shell's user alike.
BUS_CONFIG = """<!DOCTYPE busconfig PUBLIC "-//freedesktop//DTD D-BUS Bus Configuration 1.0//EN"
 "http://www.freedesktop.org/standards/dbus/1.0/busconfig.dtd">
<busconfig>
  <listen>unix:path={socket}</listen>
  <auth>EXTERNAL</auth>
  <policy context="default">
    <allow user="*"/>
    <allow own="*"/>
    <allow send_destination="*" eavesdrop="true"/>
    <allow eavesdrop="true"/>
  </policy>
</busconfig>
"""

NM = "org.freedesktop.NetworkManager"
NM_PATH = "/org/freedesktop/NetworkManager"
UPOWER = "org.freedesktop.UPower"
DISPLAY_DEVICE = "/org/freedesktop/UPower/devices/DisplayDevice"
BLUEZ = "org.bluez"
MOCK = "org.freedesktop.DBus.Mock"


class StatusMocks:
    def __init__(self, folder):
        self.folder = Path(folder)
        self.folder.mkdir(parents=True, exist_ok=True)
        self.socket = self.folder / "system_bus_socket"
        self.address = f"unix:path={self.socket}"
        self.processes = []
        self.hwmon = self.folder / "hwmon"
        self.rfkill = self.folder / "rfkill"
        self.keyboards = self.folder / "keyboards"

    # The bus and the services ----------------------------------------------

    def start(self):
        import dbus  # python3-dbus, which python3-dbusmock needs too

        config = self.folder / "bus.conf"
        config.write_text(BUS_CONFIG.format(socket=self.socket))
        self._spawn(["dbus-daemon", "--nofork", "--nopidfile", f"--config-file={config}"])
        self._wait(lambda: self.socket.exists())
        os.chmod(self.socket, 0o777)
        self.bus = dbus.bus.BusConnection(self.address)
        for template in ("networkmanager", "upower", "bluez5"):
            self._spawn(["python3", "-m", "dbusmock", "--system", "--template", template],
                        log=self.folder / f"{template}.log")
        for name in (NM, UPOWER, BLUEZ):
            self._wait(lambda name=name: self.bus.name_has_owner(name))
        self._setup_hwmon()
        # The shell writes to it as the person.
        self.rfkill.write_bytes(b"")
        os.chmod(self.rfkill, 0o666)
        self.keyboards.mkdir(exist_ok=True)
        self.plug_in_keyboard()
        return self

    def stop(self):
        for process in reversed(self.processes):
            process.terminate()
            try:
                process.wait(5)
            except subprocess.TimeoutExpired:
                process.kill()

    def environment(self):
        """What the shell needs to see the stand-ins."""
        return {"DBUS_SYSTEM_BUS_ADDRESS": self.address, "MFRUIT_SHELL_HWMON": str(self.hwmon),
                "MFRUIT_RFKILL_DEVICE": str(self.rfkill), "MFRUIT_KEYBOARDS": str(self.keyboards)}

    def plug_in_keyboard(self):
        (self.keyboards / "usb").touch()

    def unplug_keyboard(self):
        (self.keyboards / "usb").unlink(missing_ok=True)

    def _spawn(self, argv, log=None):
        env = dict(os.environ, DBUS_SYSTEM_BUS_ADDRESS=self.address)
        out = open(log, "w") if log else subprocess.DEVNULL
        self.processes.append(subprocess.Popen(argv, env=env, stdout=out, stderr=subprocess.STDOUT))

    @staticmethod
    def _wait(predicate, seconds=20):
        deadline = time.monotonic() + seconds
        while time.monotonic() < deadline:
            try:
                if predicate():
                    return
            except Exception:  # the bus is not up yet
                pass
            time.sleep(0.1)
        raise AssertionError("the stand-in did not start")

    def _mock(self, service, path):
        import dbus
        return dbus.Interface(self.bus.get_object(service, path), MOCK)

    def _put(self, service, path, interface, name, value):
        """Set a property, with the signal, or add it if it is missing."""
        import dbus
        mock = self._mock(service, path)
        try:
            mock.UpdateProperties(interface, {name: value})
        except dbus.exceptions.DBusException as error:
            if not error.get_dbus_name().endswith(".NoSuchProperty"):
                raise
            mock.AddProperty(interface, name, value)

    # Values ------------------------------------------------------------------

    def wifi(self, ssid, strength):
        """A Wi-Fi device connected to an access point, as the primary
        connection."""
        import dbus
        nm = self._mock(NM, "/org/freedesktop")
        device = nm.AddWiFiDevice("mock_wlan0", "wlan0", 100)  # 100: activated
        # Security 0x100: WPA with a pre-shared key.
        self.access_point = nm.AddAccessPoint(device, "Mock_AP1", ssid, "00:23:F8:7E:12:BB", 2, 2437, 5400,
                                              dbus.Byte(strength), 0x100)
        connection = nm.AddWiFiConnection(device, "Mock_Con1", ssid, "wpa-psk")
        active = nm.AddActiveConnection([device], connection, self.access_point, "Mock_Active1", 2)
        # Some versions of the template give the device no ActiveAccessPoint
        # and the manager no PrimaryConnection, which NetworkManager has.
        self._put(NM, device, f"{NM}.Device.Wireless", "ActiveAccessPoint",
                  dbus.ObjectPath(self.access_point, variant_level=1))
        self._put(NM, NM_PATH, NM, "PrimaryConnection", dbus.ObjectPath(active, variant_level=1))
        # Its address, as the router gave it.
        def maps(*addresses):
            return dbus.Array([dbus.Dictionary({"address": a}, signature="sv") for a in addresses],
                              signature="a{sv}", variant_level=1)

        config = f"{NM_PATH}/IP4Config/1"
        nm.AddObject(config, f"{NM}.IP4Config", dbus.Dictionary({
            "AddressData": maps("192.168.1.20"), "Gateway": "192.168.1.1", "NameserverData": maps("192.168.1.1"),
        }, signature="sv"), dbus.Array([], signature="(ssss)"))
        self._mock(NM, device).AddProperty(f"{NM}.Device", "Ip4Config", dbus.ObjectPath(config, variant_level=1))

    def wifi_strength(self, strength):
        import dbus
        self._mock(NM, "/org/freedesktop").SetProperty(self.access_point, f"{NM}.AccessPoint", "Strength",
                                                       dbus.Byte(strength, variant_level=1))

    def battery(self, percentage, warning_level, charging=False):
        import dbus
        upower = self._mock(UPOWER, "/org/freedesktop/UPower")
        upower.SetupDisplayDevice(dbus.UInt32(2), dbus.UInt32(1 if charging else 2), dbus.Double(percentage),
                                  dbus.Double(percentage), dbus.Double(100), dbus.Double(5), dbus.Int64(600),
                                  dbus.Int64(0), dbus.Boolean(True), "battery-symbolic", dbus.UInt32(warning_level))

    def battery_change(self, percentage, warning_level):
        import dbus
        self._mock(UPOWER, "/org/freedesktop/UPower").SetDeviceProperties(DISPLAY_DEVICE, {
            "Percentage": dbus.Double(percentage, variant_level=1),
            "WarningLevel": dbus.UInt32(warning_level, variant_level=1),
        })

    def bluetooth(self, connected):
        """An adapter that is on, and a keyboard that is connected or not."""
        import dbus
        bluez = dbus.Interface(self.bus.get_object(BLUEZ, "/"), "org.bluez.Mock")
        bluez.AddAdapter("hci0", "mfruit")
        self.keyboard = bluez.AddDevice("hci0", "11:22:33:44:55:66", "Keyboard")
        # BlueZ's PowerState, which says when rfkill blocks the adapter.
        self.bluetooth_power("on", True)
        if connected:
            self.bluetooth_connect(True)

    def bluetooth_power(self, state, powered):
        """The adapter's Powered, then its PowerState ("on", "off",
        "off-blocked"), with their signals. PowerState last: the shell turns
        the adapter on when it changes from "off-blocked", and that must not
        be undone by Powered coming after."""
        import dbus
        self._put(BLUEZ, "/org/bluez/hci0", "org.bluez.Adapter1", "Powered", dbus.Boolean(powered, variant_level=1))
        self._put(BLUEZ, "/org/bluez/hci0", "org.bluez.Adapter1", "PowerState", dbus.String(state, variant_level=1))

    def bluetooth_connect(self, connected):
        # The template's Connect() sends the signal but keeps the property
        # as it was: set both.
        import dbus
        self._mock(BLUEZ, self.keyboard).UpdateProperties("org.bluez.Device1", {
            "Connected": dbus.Boolean(connected, variant_level=1)})

    def speaker(self):
        """A speaker that is paired, and not linked."""
        import dbus
        bluez = dbus.Interface(self.bus.get_object(BLUEZ, "/"), "org.bluez.Mock")
        self.speaker_path = bluez.AddDevice("hci0", "AA:BB:CC:DD:EE:FF", "Speaker")
        self._mock(BLUEZ, self.speaker_path).UpdateProperties("org.bluez.Device1", {
            "Paired": dbus.Boolean(True, variant_level=1), "Trusted": dbus.Boolean(True, variant_level=1),
            "UUIDs": dbus.Array(["0000110b-0000-1000-8000-00805f9b34fb", "0000110e-0000-1000-8000-00805f9b34fb"],
                                signature="s", variant_level=1)})

    def speaker_link(self, linked):
        """The link comes or goes: BlueZ's Connected, without the sound."""
        import dbus
        self._mock(BLUEZ, self.speaker_path).UpdateProperties("org.bluez.Device1", {
            "Connected": dbus.Boolean(linked, variant_level=1)})

    def speaker_sound(self, on):
        """Its sound comes or goes: a media transport of BlueZ's."""
        import dbus
        path = f"{self.speaker_path}/sep1/fd0"
        interface = "org.bluez.MediaTransport1"
        root = self._mock(BLUEZ, "/")
        if on:
            device = {"Device": dbus.ObjectPath(self.speaker_path, variant_level=1)}
            root.AddObject(path, interface, device, dbus.Array([], signature="(ssss)"))
            root.EmitSignal("org.freedesktop.DBus.ObjectManager", "InterfacesAdded", "oa{sa{sv}}", [
                dbus.ObjectPath(path), dbus.Dictionary({interface: dbus.Dictionary(device, signature="sv")},
                                                       signature="sa{sv}")])
        else:
            root.RemoveObject(path)
            root.EmitSignal("org.freedesktop.DBus.ObjectManager", "InterfacesRemoved", "oas", [
                dbus.ObjectPath(path), dbus.Array([interface], signature="s")])

    def speaker_asked(self):
        """The profiles that BlueZ was asked to connect on the speaker."""
        calls = self._mock(BLUEZ, self.speaker_path).GetMethodCalls("ConnectProfile")
        return [str(arguments[0]) for _, arguments in calls]

    def speaker_gone(self):
        """BlueZ forgets it."""
        import dbus
        self.bus.get_object(BLUEZ, "/org/bluez/hci0").RemoveDevice(
            dbus.ObjectPath(self.speaker_path), dbus_interface="org.bluez.Adapter1")

    def _setup_hwmon(self):
        monitor = self.hwmon / "hwmon0"
        monitor.mkdir(parents=True, exist_ok=True)
        (monitor / "name").write_text("rpi_volt\n")
        self.under_voltage(False)
        for path in (self.hwmon, monitor, *monitor.iterdir()):
            os.chmod(path, 0o755 if path.is_dir() else 0o644)

    def under_voltage(self, on):
        (self.hwmon / "hwmon0" / "in0_lcrit_alarm").write_text("1\n" if on else "0\n")
