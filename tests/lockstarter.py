#!/usr/bin/env python3
"""A stand-in for the systemd user manager on the session test's bus, for one
unit: StartUnit runs mfruitos-lock.service's ExecStart, and runs it again when
it ends as the unit's Restart= says, as systemd does.

    python3 lockstarter.py <unit file> <seconds before it runs again>

The unit's ActiveState says whether it runs, or waits to run again.

It prints a line for each: "started <pid>", "ended <status>".
"""

import subprocess
import sys
from configparser import ConfigParser

import gi

gi.require_version("Gio", "2.0")
from gi.repository import Gio, GLib  # noqa: E402

NAME = "org.freedesktop.systemd1"
XML = """
<node>
  <interface name="org.freedesktop.systemd1.Manager">
    <method name="StartUnit">
      <arg name="name" type="s" direction="in"/>
      <arg name="mode" type="s" direction="in"/>
      <arg name="job" type="o" direction="out"/>
    </method>
  </interface>
  <interface name="org.freedesktop.systemd1.Unit">
    <property name="ActiveState" type="s" access="read"/>
  </interface>
</node>
"""


class Starter:
    def __init__(self, unit, wait):
        service = ConfigParser(interpolation=None, strict=False)
        service.optionxform = str
        service.read(unit)
        self.service = service["Service"]
        self.wait = wait
        self.process = None
        self.again = False

    def start(self):
        self.again = False
        if self.process is None:
            self.process = subprocess.Popen(self.service["ExecStart"].split())
            print("started", self.process.pid, flush=True)
            GLib.child_watch_add(GLib.PRIORITY_DEFAULT, self.process.pid, self.ended)
        return GLib.SOURCE_REMOVE

    def ended(self, pid, status):
        # As Popen has it: a signal is negative.
        status = -(status & 0x7f) or status >> 8
        self.process = None
        print("ended", status, flush=True)
        if status not in (0, int(self.service["RestartPreventExitStatus"])):
            self.again = True
            GLib.timeout_add(int(self.wait * 1000), self.start)

    def state(self, connection, sender, path, interface, name):
        return GLib.Variant("s", "active" if self.process else "activating" if self.again else "inactive")

    def call(self, connection, sender, path, interface, method, parameters, invocation):
        name, _ = parameters.unpack()
        if name != "mfruitos-lock.service":
            invocation.return_dbus_error(f"{NAME}.NoSuchUnit", f"Unit {name} not found.")
            return
        self.start()
        invocation.return_value(GLib.Variant("(o)", ("/org/freedesktop/systemd1/job/1",)))


def main():
    starter = Starter(sys.argv[1], float(sys.argv[2]))
    manager, unit = Gio.DBusNodeInfo.new_for_xml(XML).interfaces

    def on_bus(connection, name):
        connection.register_object("/org/freedesktop/systemd1", manager, starter.call, None, None)
        connection.register_object("/org/freedesktop/systemd1/unit/mfruitos_2dlock_2eservice", unit, None,
                                   starter.state, None)

    Gio.bus_own_name(Gio.BusType.SESSION, NAME, Gio.BusNameOwnerFlags.NONE, on_bus,
                     lambda *_: print("ready", flush=True), lambda *_: sys.exit("no name on the bus"))
    GLib.MainLoop().run()


main()
