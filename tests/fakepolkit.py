#!/usr/bin/env python3
"""Stand-ins for polkit, systemd, systemd-logind and systemd-timedated on a test's
system bus: as much of each as mfruitos-system uses, so that
tests/test_system.py can check whom it asks and what it does with the answer
without the real ones. No clock is ever set.

    python3 fakepolkit.py <folder>

It owns org.freedesktop.PolicyKit1, whose Authority's CheckAuthorization
answers from <folder>/polkit.json, read on each call:

    {"org.mfruitos.system1.raspberry-pi": "yes", ...}

"yes" and "no" are polkit's answers. "password" is an action that needs an
administrator's password (auth_admin): without AllowUserInteraction the
answer is a challenge; with it, the password in <folder>/password ("right"
or "wrong", "right" if there is none) is what an authentication agent got
from the person. An action not in the file is "no". Each call is appended
to <folder>/polkit.jsonl as a line of JSON: the subject's kind and details,
the action, the flags, and whether a password was asked for.

It also owns org.freedesktop.login1, whose Manager's Reboot and PowerOff
are appended to <folder>/logind.jsonl, with the caller's unique name; with
<folder>/logind-refuses, they fail with its text, as logind does when an
inhibitor blocks them.

And it owns org.freedesktop.timedate1, whose NTP and CanNTP are in
<folder>/timedate.json ({"NTP": true, "CanNTP": true} if there is none).
SetNTP changes it, but not with <folder>/timedate-ignores; SetTime is
refused while NTP is on, as systemd-timedated does. Each call is appended to
<folder>/timedate.jsonl; with <folder>/timedate-refuses, they fail with its
text.

And org.freedesktop.systemd1, whose Manager's default target is in
<folder>/default-target (graphical.target if there is none).
SetDefaultTarget changes it and is appended to <folder>/systemd.jsonl; with
<folder>/systemd-refuses, it fails with its text.
"""

import json
import sys
from pathlib import Path

import gi

gi.require_version("Gio", "2.0")
from gi.repository import Gio, GLib  # noqa: E402

POLKIT_XML = """
<node>
  <interface name="org.freedesktop.PolicyKit1.Authority">
    <method name="CheckAuthorization">
      <arg name="subject" type="(sa{sv})" direction="in"/>
      <arg name="action_id" type="s" direction="in"/>
      <arg name="details" type="a{ss}" direction="in"/>
      <arg name="flags" type="u" direction="in"/>
      <arg name="cancellation_id" type="s" direction="in"/>
      <arg name="result" type="(bba{ss})" direction="out"/>
    </method>
  </interface>
</node>
"""
LOGIND_XML = """
<node>
  <interface name="org.freedesktop.login1.Manager">
    <method name="Reboot"><arg name="interactive" type="b" direction="in"/></method>
    <method name="PowerOff"><arg name="interactive" type="b" direction="in"/></method>
  </interface>
</node>
"""
TIMEDATE_XML = """
<node>
  <interface name="org.freedesktop.timedate1">
    <method name="SetNTP">
      <arg name="use_ntp" type="b" direction="in"/>
      <arg name="interactive" type="b" direction="in"/>
    </method>
    <method name="SetTime">
      <arg name="usec_utc" type="x" direction="in"/>
      <arg name="relative" type="b" direction="in"/>
      <arg name="interactive" type="b" direction="in"/>
    </method>
    <property name="NTP" type="b" access="read"/>
    <property name="CanNTP" type="b" access="read"/>
  </interface>
</node>
"""
SYSTEMD_XML = """
<node>
  <interface name="org.freedesktop.systemd1.Manager">
    <method name="GetDefaultTarget"><arg name="name" type="s" direction="out"/></method>
    <method name="SetDefaultTarget">
      <arg name="name" type="s" direction="in"/>
      <arg name="force" type="b" direction="in"/>
      <arg name="changes" type="a(sss)" direction="out"/>
    </method>
  </interface>
</node>
"""
ALLOW_USER_INTERACTION = 1

folder = Path(sys.argv[1])


def append(name, record):
    with open(folder / name, "a") as log:
        log.write(json.dumps(record) + "\n")


def answers():
    try:
        return json.loads((folder / "polkit.json").read_text())
    except FileNotFoundError:
        return {}


def check(parameters):
    (kind, details), action, _, flags, _ = parameters.unpack()
    answer = answers().get(action, "no")
    asked = False
    if answer == "password":
        if flags & ALLOW_USER_INTERACTION:
            asked = True
            password = folder / "password"
            answer = "yes" if not password.exists() or password.read_text().strip() == "right" else "no"
        else:
            answer = "challenge"
    append("polkit.jsonl", {"subject": [kind, details], "action": action, "flags": flags, "asked": asked})
    return GLib.Variant("((bba{ss}))", ((answer == "yes", answer == "challenge", {}),))


def polkit_call(connection, sender, path, interface, method, parameters, invocation):
    invocation.return_value(check(parameters))


def logind_call(connection, sender, path, interface, method, parameters, invocation):
    append("logind.jsonl", {"method": method, "interactive": parameters.unpack()[0], "sender": sender})
    refuses = folder / "logind-refuses"
    if refuses.exists():
        invocation.return_dbus_error("org.freedesktop.login1.OperationInhibited", refuses.read_text().strip())
    else:
        invocation.return_value(None)


def timedate():
    try:
        return json.loads((folder / "timedate.json").read_text())
    except FileNotFoundError:
        return {"NTP": True, "CanNTP": True}


def timedate_property(connection, sender, path, interface, name):
    return GLib.Variant("b", timedate()[name])


def timedate_call(connection, sender, path, interface, method, parameters, invocation):
    append("timedate.jsonl", {"method": method, "arguments": parameters.unpack(), "sender": sender})
    refuses = folder / "timedate-refuses"
    if refuses.exists():
        invocation.return_dbus_error("org.freedesktop.DBus.Error.Failed", refuses.read_text().strip())
        return
    state = timedate()
    if method == "SetNTP":
        if not (folder / "timedate-ignores").exists():
            state["NTP"] = parameters.unpack()[0]
            (folder / "timedate.json").write_text(json.dumps(state))
    elif state["NTP"]:
        invocation.return_dbus_error("org.freedesktop.timedate1.AutomaticTimeSyncEnabled",
                                     "Automatic time synchronization is enabled")
        return
    invocation.return_value(None)


def systemd_call(connection, sender, path, interface, method, parameters, invocation):
    target = folder / "default-target"
    if method == "GetDefaultTarget":
        name = target.read_text().strip() if target.exists() else "graphical.target"
        invocation.return_value(GLib.Variant("(s)", (name,)))
        return
    append("systemd.jsonl", {"method": method, "arguments": parameters.unpack(), "sender": sender})
    refuses = folder / "systemd-refuses"
    if refuses.exists():
        invocation.return_dbus_error("org.freedesktop.DBus.Error.AccessDenied", refuses.read_text().strip())
        return
    name = parameters.unpack()[0]
    target.write_text(name + "\n")
    invocation.return_value(GLib.Variant("(a(sss))", ([("symlink", "/etc/systemd/system/default.target",
                                                        f"/usr/lib/systemd/system/{name}")],)))


def main():
    bus = Gio.bus_get_sync(Gio.BusType.SYSTEM, None)
    for xml, path, call, get in (
            (POLKIT_XML, "/org/freedesktop/PolicyKit1/Authority", polkit_call, None),
            (LOGIND_XML, "/org/freedesktop/login1", logind_call, None),
            (TIMEDATE_XML, "/org/freedesktop/timedate1", timedate_call, timedate_property),
            (SYSTEMD_XML, "/org/freedesktop/systemd1", systemd_call, None)):
        info = Gio.DBusNodeInfo.new_for_xml(xml).interfaces[0]
        bus.register_object(path, info, call, get, None)
    loop = GLib.MainLoop()
    for name in ("org.freedesktop.PolicyKit1", "org.freedesktop.login1", "org.freedesktop.timedate1",
                 "org.freedesktop.systemd1"):
        Gio.bus_own_name_on_connection(bus, name, Gio.BusNameOwnerFlags.NONE, None, lambda *a: loop.quit())
    GLib.unix_signal_add(GLib.PRIORITY_DEFAULT, 15, lambda: loop.quit() or False)
    loop.run()


if __name__ == "__main__":
    main()
