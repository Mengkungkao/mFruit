#!/usr/bin/env python3
"""Stand-ins for polkit, systemd, systemd-logind and systemd-timedated on a test's
system bus: as much of each as mfruitos-system uses, so that
tests/test_system.py can check whom it asks and what it does with the answer
without the real ones. No clock is ever set.

    python3 fakepolkit.py <folder> [<bus name> ...]

With bus names, only those of the services below are there.

It owns org.freedesktop.PolicyKit1, whose Authority's CheckAuthorization
answers from <folder>/polkit.json, read on each call:

    {"org.mfruitos.system1.raspberry-pi": "yes", ...}

"yes" and "no" are polkit's answers. "password" is an action that needs an
administrator's password (auth_admin): without AllowUserInteraction the
answer is a challenge; with it, the password in <folder>/password ("right",
"wrong" or "cancelled", "right" if there is none) is what an authentication
agent got from the person; one that put the prompt away gives the answer the
detail polkit.dismissed. An action not in the file is "no". Each call is appended
to <folder>/polkit.jsonl as a line of JSON: the subject's kind and details,
the action, the flags, and whether a password was asked for.

With <folder>/administrators.json, the user IDs whose password will do, a real
authentication agent asks instead: the one that registered last, with the
message of the action's policy file. As in polkit, the agent has polkit's
helper check the password, and it is the helper, as root, that says so here
(AuthenticationAgentResponse2). An agent that goes is forgotten.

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

And org.freedesktop.Accounts (AccountsService), for the people in
<folder>/sysroot/etc/passwd and group, which it changes as adduser, usermod and
userdel would; a password's hash goes to <folder>/hashes.json. Each call is
appended to <folder>/accounts.jsonl; the method named in
<folder>/accounts-refuses fails.
As the real one, it goes on having a deleted person for a while, as many
seconds as <folder>/accounts-slow says: what is meant for the next one of that
number is then done to nobody.

logind's ListUsers gives the user IDs in <folder>/logged-in.json.
"""

import json
import shutil
import sys
import time
import xml.etree.ElementTree as ElementTree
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
    <method name="RegisterAuthenticationAgent">
      <arg name="subject" type="(sa{sv})" direction="in"/>
      <arg name="locale" type="s" direction="in"/>
      <arg name="object_path" type="s" direction="in"/>
    </method>
    <method name="UnregisterAuthenticationAgent">
      <arg name="subject" type="(sa{sv})" direction="in"/>
      <arg name="object_path" type="s" direction="in"/>
    </method>
    <method name="AuthenticationAgentResponse2">
      <arg name="uid" type="u" direction="in"/>
      <arg name="cookie" type="s" direction="in"/>
      <arg name="identity" type="(sa{sv})" direction="in"/>
    </method>
  </interface>
</node>
"""
LOGIND_XML = """
<node>
  <interface name="org.freedesktop.login1.Manager">
    <method name="Reboot"><arg name="interactive" type="b" direction="in"/></method>
    <method name="PowerOff"><arg name="interactive" type="b" direction="in"/></method>
    <method name="ListUsers"><arg name="users" type="a(uso)" direction="out"/></method>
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
ACCOUNTS_XML = """
<node>
  <interface name="org.freedesktop.Accounts">
    <method name="CreateUser">
      <arg name="name" type="s" direction="in"/>
      <arg name="fullname" type="s" direction="in"/>
      <arg name="accountType" type="i" direction="in"/>
      <arg name="user" type="o" direction="out"/>
    </method>
    <method name="DeleteUser">
      <arg name="id" type="x" direction="in"/>
      <arg name="removeFiles" type="b" direction="in"/>
    </method>
    <method name="FindUserById">
      <arg name="id" type="x" direction="in"/>
      <arg name="user" type="o" direction="out"/>
    </method>
  </interface>
</node>
"""
ACCOUNT_XML = """
<node>
  <interface name="org.freedesktop.Accounts.User">
    <method name="SetRealName"><arg name="name" type="s" direction="in"/></method>
    <method name="SetAccountType"><arg name="accountType" type="i" direction="in"/></method>
    <method name="SetPassword">
      <arg name="password" type="s" direction="in"/>
      <arg name="hint" type="s" direction="in"/>
    </method>
    <property name="UserName" type="s" access="read"/>
  </interface>
</node>
"""
ALLOW_USER_INTERACTION = 1
POLICIES = Path("/usr/share/polkit-1/actions")

folder = Path(sys.argv[1])
# The authentication agent, as (bus name, object path), and the questions it
# was asked: cookie -> whether the helper said that the password was right.
agent = None
questions = {}
# Deleted people AccountsService still has: number -> (name, until when).
stale = {}


def append(name, record):
    with open(folder / name, "a") as log:
        log.write(json.dumps(record) + "\n")


def answers():
    try:
        return json.loads((folder / "polkit.json").read_text())
    except FileNotFoundError:
        return {}


def message_of(action):
    for path in sorted(POLICIES.glob("*.policy")):
        for found in ElementTree.parse(path).getroot().iter("action"):
            if found.get("id") == action:
                return next(m.text for m in found.iter("message") if not m.attrib)
    return f"{action} needs a password"


def ask_agent(connection, action, administrators, invocation):
    """Asks the agent, and answers the call when it has: allowed if the helper
    said so meanwhile, dismissed if the agent said it was cancelled."""
    cookie = f"{len(questions) + 1}-mfruit-test"
    questions[cookie] = False
    identities = [("unix-user", {"uid": GLib.Variant("u", uid)}) for uid in administrators]

    def answered(connection, result):
        said = {}
        try:
            connection.call_finish(result)
        except GLib.Error as error:
            name = Gio.DBusError.get_remote_error(error)
            print(f"the agent: {name}: {error.message}", flush=True)
            if name == "org.freedesktop.PolicyKit1.Error.Cancelled":
                said["polkit.dismissed"] = "true"
        invocation.return_value(GLib.Variant("((bba{ss}))", ((questions[cookie], False, said),)))

    name, path = agent
    connection.call(name, path, "org.freedesktop.PolicyKit1.AuthenticationAgent", "BeginAuthentication",
                    GLib.Variant("(sssa{ss}sa(sa{sv}))", (action, message_of(action), "", {}, cookie, identities)),
                    None, Gio.DBusCallFlags.NONE, GLib.MAXINT, None, answered)


def check(connection, parameters, invocation):
    (kind, details), action, _, flags, _ = parameters.unpack()
    answer = answers().get(action, "no")
    asked = False
    said = {}
    if answer == "password":
        administrators = folder / "administrators.json"
        if flags & ALLOW_USER_INTERACTION and administrators.exists() and agent:
            append("polkit.jsonl", {"subject": [kind, details], "action": action, "flags": flags, "asked": True})
            ask_agent(connection, action, json.loads(administrators.read_text()), invocation)
            return
        if flags & ALLOW_USER_INTERACTION:
            asked = True
            password = folder / "password"
            typed = password.read_text().strip() if password.exists() else "right"
            answer = "yes" if typed == "right" else "no"
            if typed == "cancelled":
                said["polkit.dismissed"] = "true"
        else:
            answer = "challenge"
    append("polkit.jsonl", {"subject": [kind, details], "action": action, "flags": flags, "asked": asked})
    invocation.return_value(GLib.Variant("((bba{ss}))", ((answer == "yes", answer == "challenge", said),)))


def uid_of(connection, sender):
    return connection.call_sync("org.freedesktop.DBus", "/org/freedesktop/DBus", "org.freedesktop.DBus",
                                "GetConnectionUnixUser", GLib.Variant("(s)", (sender,)), None,
                                Gio.DBusCallFlags.NONE, -1, None).unpack()[0]


def polkit_call(connection, sender, path, interface, method, parameters, invocation):
    global agent
    if method == "CheckAuthorization":
        check(connection, parameters, invocation)
        return
    if method == "RegisterAuthenticationAgent":
        subject, _, agent_path = parameters.unpack()
        if agent:
            invocation.return_dbus_error("org.freedesktop.PolicyKit1.Error.Failed",
                                         "An authentication agent already exists for the given subject")
            return
        agent = (sender, agent_path)
        append("agents.jsonl", {"subject": list(subject), "uid": uid_of(connection, sender)})

        def gone(*_):
            global agent
            if agent == (sender, agent_path):
                agent = None

        Gio.bus_watch_name_on_connection(connection, sender, Gio.BusNameWatcherFlags.NONE, None, gone)
    elif method == "UnregisterAuthenticationAgent":
        agent = None
    elif method == "AuthenticationAgentResponse2":
        # Only polkit's helper, which is setuid root.
        _, cookie, (_, details) = parameters.unpack()
        if uid_of(connection, sender) != 0 or cookie not in questions:
            invocation.return_dbus_error("org.freedesktop.PolicyKit1.Error.Failed", "not the helper, or no such cookie")
            return
        questions[cookie] = details["uid"] in json.loads((folder / "administrators.json").read_text())
    invocation.return_value(None)


def logind_call(connection, sender, path, interface, method, parameters, invocation):
    if method == "ListUsers":
        users = folder / "logged-in.json"
        listed = json.loads(users.read_text()) if users.exists() else []
        if listed is None:
            invocation.return_dbus_error("org.freedesktop.DBus.Error.Failed", "no list today")
            return
        invocation.return_value(GLib.Variant("(a(uso))", (
            [(uid, "someone", f"/org/freedesktop/login1/user/_{uid}") for uid in listed],)))
        return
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


class Etc:
    """A file of /etc, as lists of its lines' fields."""

    def __init__(self, name):
        self.path = folder / "sysroot" / "etc" / name
        self.lines = [line.split(":") for line in self.path.read_text().splitlines()]

    def save(self):
        self.path.write_text("".join(":".join(line) + "\n" for line in self.lines))


def set_administrator(name, on):
    groups = Etc("group")
    for group in groups.lines:
        if group[0] == "sudo":
            members = [m for m in group[3].split(",") if m and m != name]
            group[3] = ",".join(members + [name] * on)
    groups.save()


def account_path(uid):
    return f"/org/freedesktop/Accounts/User{uid}"


def account_name(uid):
    """Whom AccountsService has at this number, "" for nobody."""
    name, until = stale.get(uid, ("", 0))
    if time.monotonic() < until:
        return name
    return next((p[0] for p in Etc("passwd").lines if p[2] == str(uid)), "")


def account_property(connection, sender, path, interface, name):
    return GLib.Variant("s", account_name(int(path.rsplit("User", 1)[1])))


def accounts_call(connection, sender, path, interface, method, parameters, invocation):
    given = parameters.unpack()
    append("accounts.jsonl", [method, *given] if "Password" not in method else [method])
    refuses = folder / "accounts-refuses"
    if refuses.exists() and refuses.read_text().strip() == method:
        invocation.return_dbus_error("org.freedesktop.Accounts.Error.Failed", f"{method} did not work")
        return
    passwd = Etc("passwd")
    if method == "CreateUser":
        name, full, kind = given
        uid = max(int(p[2]) for p in passwd.lines if int(p[2]) < 60000) + 1
        home = folder / "sysroot" / "home" / name
        home.mkdir(parents=True)
        (home / "file").write_text("theirs")
        passwd.lines.append([name, "x", str(uid), str(uid), full, f"/home/{name}", "/bin/bash"])
        passwd.save()
        groups = Etc("group")
        groups.lines.append([name, "x", str(uid), ""])
        groups.save()
        set_administrator(name, kind == 1)
        invocation.return_value(GLib.Variant("(o)", (account_path(uid),)))
        return
    if method == "FindUserById":
        invocation.return_value(GLib.Variant("(o)", (account_path(given[0]),)))
        return
    uid = given[0] if method == "DeleteUser" else int(path.rsplit("User", 1)[1])
    person = next(p for p in passwd.lines if p[2] == str(uid))
    if method != "DeleteUser" and account_name(uid) != person[0]:
        invocation.return_dbus_error("org.freedesktop.Accounts.Error.Failed", "running 'chpasswd' failed")
        return
    if method == "DeleteUser":
        slow = folder / "accounts-slow"
        stale[uid] = (person[0], time.monotonic() + (float(slow.read_text()) if slow.exists() else 0))
        passwd.lines.remove(person)
        set_administrator(person[0], False)
        groups = Etc("group")
        groups.lines = [[*g[:3], ",".join(m for m in g[3].split(",") if m != person[0])]
                        for g in groups.lines if g[0] != person[0]]
        groups.save()
        if given[1]:
            shutil.rmtree(folder / "sysroot" / person[5].lstrip("/"), ignore_errors=True)
    elif method == "SetRealName":
        person[4] = given[0]
    elif method == "SetAccountType":
        set_administrator(person[0], given[0] == 1)
    elif method == "SetPassword":
        hashes = folder / "hashes.json"
        known = json.loads(hashes.read_text()) if hashes.exists() else {}
        hashes.write_text(json.dumps({**known, person[0]: given[0]}))
    passwd.save()
    invocation.return_value(None)


def main():
    bus = Gio.bus_get_sync(Gio.BusType.SYSTEM, None)
    services = {
        "org.freedesktop.PolicyKit1": (POLKIT_XML, "/org/freedesktop/PolicyKit1/Authority", polkit_call, None),
        "org.freedesktop.login1": (LOGIND_XML, "/org/freedesktop/login1", logind_call, None),
        "org.freedesktop.timedate1": (TIMEDATE_XML, "/org/freedesktop/timedate1", timedate_call, timedate_property),
        "org.freedesktop.systemd1": (SYSTEMD_XML, "/org/freedesktop/systemd1", systemd_call, None),
        "org.freedesktop.Accounts": (ACCOUNTS_XML, "/org/freedesktop/Accounts", accounts_call, None),
    }
    loop = GLib.MainLoop()
    for name in sys.argv[2:] or services:
        xml, path, call, get = services[name]
        info = Gio.DBusNodeInfo.new_for_xml(xml).interfaces[0]
        bus.register_object(path, info, call, get, None)
        if name == "org.freedesktop.Accounts":
            person = Gio.DBusNodeInfo.new_for_xml(ACCOUNT_XML).interfaces[0]
            for uid in range(1000, 1010):
                bus.register_object(account_path(uid), person, call, account_property, None)
        Gio.bus_own_name_on_connection(bus, name, Gio.BusNameOwnerFlags.NONE, None, lambda *a: loop.quit())
    GLib.unix_signal_add(GLib.PRIORITY_DEFAULT, 15, lambda: loop.quit() or False)
    loop.run()


if __name__ == "__main__":
    main()
