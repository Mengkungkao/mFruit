#!/usr/bin/env python3
"""Stand-ins for polkit and systemd-logind on a test's system bus: as much
of each as mfruitos-system uses, so that tests/test_system.py can check whom
it asks and what it does with the answer without the real ones.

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


def main():
    bus = Gio.bus_get_sync(Gio.BusType.SYSTEM, None)
    for xml, path, call in ((POLKIT_XML, "/org/freedesktop/PolicyKit1/Authority", polkit_call),
                            (LOGIND_XML, "/org/freedesktop/login1", logind_call)):
        info = Gio.DBusNodeInfo.new_for_xml(xml).interfaces[0]
        bus.register_object(path, info, call, None, None)
    loop = GLib.MainLoop()
    for name in ("org.freedesktop.PolicyKit1", "org.freedesktop.login1"):
        Gio.bus_own_name_on_connection(bus, name, Gio.BusNameOwnerFlags.NONE, None, lambda *a: loop.quit())
    GLib.unix_signal_add(GLib.PRIORITY_DEFAULT, 15, lambda: loop.quit() or False)
    loop.run()


if __name__ == "__main__":
    main()
