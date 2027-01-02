#!/usr/bin/env python3
"""A window with a page in WebKitGTK and nothing else, for measure.py and for
trying a website by hand: window.py <address> [full]. It keeps nothing.
"""
import ctypes
import signal
import sys

import gi

gi.require_version("Gtk", "4.0")
gi.require_version("WebKit", "6.0")
from gi.repository import GLib, Gtk, WebKit  # noqa: E402

RENDERABLE_TYPE, OPENGL_ES2, NONE = 0x3040, 4, 0x3038
Choose = ctypes.CFUNCTYPE(ctypes.c_uint, ctypes.c_void_p, ctypes.POINTER(ctypes.c_int), ctypes.c_void_p,
                          ctypes.c_int, ctypes.POINTER(ctypes.c_int))


def use_the_graphics_chip():
    """GTK 4.18 asks for a graphics mode without a word on which OpenGL it is
    for, and EGL takes that as OpenGL ES 1. Raspberry Pi OS's Mesa 26.2 has no
    such modes any more, so GTK, and WebKit with it, would draw everything
    with the processor. This fills in OpenGL ES 2 where nothing is said. GTK
    calls EGL through a variable of libepoxy. What it returns has to be kept.
    """
    try:
        slot = ctypes.c_void_p.in_dll(ctypes.CDLL("libepoxy.so.0"), "epoxy_eglChooseConfig")
        choose = Choose(("eglChooseConfig", ctypes.CDLL("libEGL.so.1")))
    except (OSError, ValueError, AttributeError):
        return None

    def filled_in(display, asked, modes, size, count):
        wanted = []
        while asked[len(wanted)] != NONE:
            wanted += [asked[len(wanted)], asked[len(wanted) + 1]]
        if RENDERABLE_TYPE not in wanted[::2]:
            wanted += [RENDERABLE_TYPE, OPENGL_ES2]
        return choose(display, (ctypes.c_int * (len(wanted) + 1))(*wanted, NONE), modes, size, count)

    kept = Choose(filled_in)
    slot.value = ctypes.cast(kept, ctypes.c_void_p).value
    return kept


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
    hook = use_the_graphics_chip()
    program = Gtk.Application(application_id="org.mfruit.BrowserSpeed")
    program.connect("activate", activate, sys.argv[1], sys.argv[2:] == ["full"])
    GLib.unix_signal_add(GLib.PRIORITY_DEFAULT, signal.SIGTERM, program.quit)
    program.run()
