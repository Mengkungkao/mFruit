#!/usr/bin/env python3
"""Asks gnome-keyring to unlock its login keyring, as an app does that wants a
saved password after a login with the passcode.

It starts gnome-keyring on the session bus as the login does, with the
password in KEYRING_PASSWORD, locks the keyring again and asks. It prints
"asking", then "dismissed" or "unlocked", as often as its argument says, and
whether the keyring is locked. For tests, in a home of their own only."""

import os
import subprocess
import sys

import gi

gi.require_version("Gio", "2.0")
from gi.repository import Gio, GLib  # noqa: E402

NAME = "org.freedesktop.secrets"
SERVICE = "org.freedesktop.Secret.Service"
LOGIN = "/org/freedesktop/secrets/collection/login"


def call(bus, path, interface, method, arguments):
    return bus.call_sync(NAME, path, interface, method, arguments, None, Gio.DBusCallFlags.NO_AUTO_START, 10000, None)


def locked(bus):
    reply = call(bus, LOGIN, "org.freedesktop.DBus.Properties", "Get",
                 GLib.Variant("(ss)", ("org.freedesktop.Secret.Collection", "Locked")))
    return reply.unpack()[0]


def wait_until_open(bus):
    """The daemon makes the keyring as it starts."""
    for _ in range(100):
        try:
            if not locked(bus):
                return
        except GLib.Error:
            pass
        GLib.usleep(100000)
    sys.exit("gnome-keyring did not start")


def ask(bus):
    call(bus, "/org/freedesktop/secrets", SERVICE, "Lock", GLib.Variant("(ao)", ([LOGIN],)))
    _, prompt = call(bus, "/org/freedesktop/secrets", SERVICE, "Unlock", GLib.Variant("(ao)", ([LOGIN],))).unpack()
    loop = GLib.MainLoop()
    answers = []

    def completed(_bus, _sender, _path, _interface, _signal, arguments):
        answers.append("dismissed" if arguments.unpack()[0] else "unlocked")
        loop.quit()

    watch = bus.signal_subscribe(NAME, "org.freedesktop.Secret.Prompt", "Completed", prompt, None,
                                 Gio.DBusSignalFlags.NONE, completed)
    print("asking", flush=True)
    call(bus, prompt, "org.freedesktop.Secret.Prompt", "Prompt", GLib.Variant("(s)", ("",)))
    GLib.timeout_add_seconds(60, loop.quit)
    loop.run()
    bus.signal_unsubscribe(watch)
    print(answers[0] if answers else "no answer", "locked" if locked(bus) else "open", flush=True)


def main():
    daemon = subprocess.Popen(["gnome-keyring-daemon", "--foreground", "--unlock", "--components=secrets"],
                              stdin=subprocess.PIPE, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    try:
        daemon.stdin.write(os.environ["KEYRING_PASSWORD"].encode())
        daemon.stdin.close()
        bus = Gio.bus_get_sync(Gio.BusType.SESSION, None)
        wait_until_open(bus)
        for _ in range(int(sys.argv[1])):
            ask(bus)
    finally:
        daemon.terminate()
        daemon.wait(10)


if __name__ == "__main__":
    main()
