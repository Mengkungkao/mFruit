#!/usr/bin/env python3
"""A stand-in for the systemd user manager on a test's session bus: as much
of org.freedesktop.systemd1 as mfruitos-core uses, so that tests/test_core.py
can check how it starts apps and follows them without a real systemd.

    python3 fakesystemd.py <log file>

It owns org.freedesktop.systemd1 and serves the Manager at
/org/freedesktop/systemd1: Subscribe, StartTransientUnit (for services, whose
ExecStart it runs as its own child with its own environment plus the unit's
Environment, as systemd does), ListUnitsByPatterns and GetUnit; and the
signals UnitNew, UnitRemoved and JobRemoved, and PropertiesChanged on the
units (ActiveState), sent only after Subscribe, as systemd does. Each unit is
an object with Id, ActiveState and Unref (org.freedesktop.systemd1.Unit) and
MainPID and ExecMainPID (org.freedesktop.systemd1.Service). A unit goes once
its process ends, or with AddRef once it has also been let go with Unref.

Each StartTransientUnit is appended to the log file as a line of JSON: the
name, the mode and the properties. org.mfruitos.Test.Systemd adds and
removes units that another launcher started: AddUnit(s name), RemoveUnit(s
name).
"""

import fnmatch
import json
import os
import re
import sys

import gi

gi.require_version("Gio", "2.0")
from gi.repository import Gio, GLib  # noqa: E402

NAME = "org.freedesktop.systemd1"
PATH = "/org/freedesktop/systemd1"
XML = """
<node>
  <interface name="org.freedesktop.systemd1.Manager">
    <method name="Subscribe"/>
    <method name="StartTransientUnit">
      <arg name="name" type="s" direction="in"/>
      <arg name="mode" type="s" direction="in"/>
      <arg name="properties" type="a(sv)" direction="in"/>
      <arg name="aux" type="a(sa(sv))" direction="in"/>
      <arg name="job" type="o" direction="out"/>
    </method>
    <method name="ListUnitsByPatterns">
      <arg name="states" type="as" direction="in"/>
      <arg name="patterns" type="as" direction="in"/>
      <arg name="units" type="a(ssssssouso)" direction="out"/>
    </method>
    <method name="GetUnit">
      <arg name="name" type="s" direction="in"/>
      <arg name="unit" type="o" direction="out"/>
    </method>
    <signal name="UnitNew"><arg type="s"/><arg type="o"/></signal>
    <signal name="UnitRemoved"><arg type="s"/><arg type="o"/></signal>
    <signal name="JobRemoved"><arg type="u"/><arg type="o"/><arg type="s"/><arg type="s"/></signal>
  </interface>
  <interface name="org.mfruitos.Test.Systemd">
    <method name="AddUnit"><arg name="name" type="s" direction="in"/></method>
    <method name="RemoveUnit"><arg name="name" type="s" direction="in"/></method>
  </interface>
</node>
"""
UNIT_XML = """
<node>
  <interface name="org.freedesktop.systemd1.Unit">
    <method name="Unref"/>
    <property name="Id" type="s" access="read"/>
    <property name="ActiveState" type="s" access="read"/>
  </interface>
  <interface name="org.freedesktop.systemd1.Service">
    <property name="MainPID" type="u" access="read"/>
    <property name="ExecMainPID" type="u" access="read"/>
  </interface>
</node>
"""


def label(name):
    """systemd's object path label: every byte but a letter or a digit as
    _xx."""
    return "".join(c if c.isascii() and c.isalnum() else "".join(f"_{b:02x}" for b in c.encode())
                   for c in name)


class Unit:
    def __init__(self, name, pid=0, referenced=False):
        self.name = name
        self.path = f"{PATH}/unit/{label(name)}"
        self.state = "active"
        self.pid = self.exec_pid = pid
        # AddRef: kept loaded after it ends, until Unref.
        self.referenced = referenced
        self.registrations = []


class FakeSystemd:
    def __init__(self, bus, log_path):
        self.bus = bus
        self.log_path = log_path
        self.subscribed = False
        self.units = {}
        self.jobs = 0
        node = Gio.DBusNodeInfo.new_for_xml(XML)
        self.unit_node = Gio.DBusNodeInfo.new_for_xml(UNIT_XML)
        for interface in node.interfaces:
            bus.register_object(PATH, interface, self.call, None, None)

    def signal(self, path, interface, name, parameters):
        if self.subscribed:
            self.bus.emit_signal(None, path, interface, name, parameters)

    def call(self, connection, sender, path, interface, method, parameters, invocation):
        if method == "Subscribe":
            self.subscribed = True
            invocation.return_value(None)
        elif method == "StartTransientUnit":
            self.start(parameters, invocation)
        elif method == "ListUnitsByPatterns":
            states, patterns = parameters.unpack()
            rows = [(u.name, u.name, "loaded", u.state, "running", "", u.path, 0, "", "/")
                    for u in self.units.values()
                    if (not states or u.state in states) and any(fnmatch.fnmatch(u.name, p) for p in patterns)]
            invocation.return_value(GLib.Variant("(a(ssssssouso))", (rows,)))
        elif method == "GetUnit":
            (name,) = parameters.unpack()
            unit = self.units.get(name)
            if unit is None:
                invocation.return_dbus_error("org.freedesktop.systemd1.NoSuchUnit", f"Unit {name} not loaded.")
            else:
                invocation.return_value(GLib.Variant("(o)", (unit.path,)))
        elif method == "AddUnit":
            self.add(parameters.unpack()[0])
            invocation.return_value(None)
        elif method == "RemoveUnit":
            unit = self.units.get(parameters.unpack()[0])
            if unit:
                self.stopped(unit)
            invocation.return_value(None)

    def add(self, name, pid=0, referenced=False):
        unit = Unit(name, pid, referenced)
        self.units[name] = unit

        def get(connection, sender, path, interface, prop):
            return {"Id": GLib.Variant("s", unit.name), "ActiveState": GLib.Variant("s", unit.state),
                    "MainPID": GLib.Variant("u", unit.pid), "ExecMainPID": GLib.Variant("u", unit.exec_pid)}[prop]

        def unref(connection, sender, path, interface, method, parameters, invocation):
            unit.referenced = False
            if unit.state == "inactive":
                self.remove(unit)
            invocation.return_value(None)

        unit.registrations = [self.bus.register_object(unit.path, i, unref, get, None)
                              for i in self.unit_node.interfaces]
        self.signal(PATH, "org.freedesktop.systemd1.Manager", "UnitNew", GLib.Variant("(so)", (name, unit.path)))
        return unit

    def stopped(self, unit):
        unit.state = "inactive"
        unit.pid = 0
        self.signal(unit.path, "org.freedesktop.DBus.Properties", "PropertiesChanged",
                    GLib.Variant("(sa{sv}as)", ("org.freedesktop.systemd1.Unit",
                                                {"ActiveState": GLib.Variant("s", "inactive")}, [])))
        if not unit.referenced:
            self.remove(unit)

    def remove(self, unit):
        if self.units.get(unit.name) is not unit:
            return
        unit.state = "inactive"
        self.units.pop(unit.name, None)
        for registration in unit.registrations:
            self.bus.unregister_object(registration)
        self.signal(PATH, "org.freedesktop.systemd1.Manager", "UnitRemoved",
                    GLib.Variant("(so)", (unit.name, unit.path)))

    def start(self, parameters, invocation):
        name = parameters.get_child_value(0).get_string()
        mode = parameters.get_child_value(1).get_string()
        properties = dict(parameters.get_child_value(2).unpack())
        with open(self.log_path, "a") as log:
            log.write(json.dumps({"name": name, "mode": mode, "properties": properties}) + "\n")
        if not re.fullmatch(r"[A-Za-z0-9:_.\\@-]+\.service", name) or name in self.units:
            invocation.return_dbus_error("org.freedesktop.systemd1.UnitExists" if name in self.units
                                         else "org.freedesktop.DBus.Error.InvalidArgs", f"bad unit {name}")
            return
        self.jobs += 1
        number = self.jobs
        job = f"{PATH}/job/{number}"
        [(program, argv, _)] = properties["ExecStart"]
        env = dict(os.environ)
        env.update(e.split("=", 1) for e in properties.get("Environment", []))
        try:
            pid, _, _, _ = GLib.spawn_async([program, *argv[1:]], envp=[f"{k}={v}" for k, v in env.items()],
                                            working_directory=properties.get("WorkingDirectory"),
                                            flags=GLib.SpawnFlags.DO_NOT_REAP_CHILD
                                            | GLib.SpawnFlags.STDIN_FROM_DEV_NULL)
        except GLib.Error:
            result = "failed"
        else:
            result = "done"
            unit = self.add(name, int(pid), properties.get("AddRef", False))
            GLib.child_watch_add(GLib.PRIORITY_DEFAULT, pid, lambda pid, status: self.stopped(unit))
        invocation.return_value(GLib.Variant("(o)", (job,)))
        # The job ends after the reply, as systemd's do.
        GLib.idle_add(lambda: self.signal(PATH, "org.freedesktop.systemd1.Manager", "JobRemoved",
                                          GLib.Variant("(uoss)", (number, job, name, result))) or False)


def main():
    bus = Gio.bus_get_sync(Gio.BusType.SESSION, None)
    FakeSystemd(bus, sys.argv[1])
    loop = GLib.MainLoop()
    Gio.bus_own_name_on_connection(bus, NAME, Gio.BusNameOwnerFlags.NONE, None, lambda *a: loop.quit())
    GLib.unix_signal_add(GLib.PRIORITY_DEFAULT, 15, lambda: loop.quit() or False)
    loop.run()


if __name__ == "__main__":
    main()
