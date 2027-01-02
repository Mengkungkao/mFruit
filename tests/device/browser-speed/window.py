#!/usr/bin/env python3
"""A window with a page in WebKitGTK and nothing else, for measure.py and for
trying a website by hand: window.py <address> [full]. It keeps nothing.
"""
import signal
import sys

import gi

gi.require_version("Gtk", "4.0")
gi.require_version("WebKit", "6.0")
from gi.repository import GLib, Gtk, WebKit  # noqa: E402


def activate(app, address, full):
    view = WebKit.WebView(network_session=WebKit.NetworkSession.new_ephemeral())
    view.load_uri(address)
    window = Gtk.ApplicationWindow(application=app, title="WebKit", child=view, default_width=800, default_height=600)
    if full:
        window.fullscreen()
    window.present()


if __name__ == "__main__":
    if len(sys.argv) not in (2, 3):
        sys.exit(__doc__)
    program = Gtk.Application(application_id="org.mfruit.BrowserSpeed")
    program.connect("activate", activate, sys.argv[1], sys.argv[2:] == ["full"])
    GLib.unix_signal_add(GLib.PRIORITY_DEFAULT, signal.SIGTERM, program.quit)
    program.run()
