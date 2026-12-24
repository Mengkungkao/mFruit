"""A window that is one text field, for the on-screen keyboard: GTK tells
the compositor when it is entered, as any app's does. Prints "FIELD shown"
once it shows, and "FIELD entered" and "FIELD left". Run it with python3 -I;
test_session_dpkg.py runs it.
"""

import gi

gi.require_version("Gtk", "3.0")
from gi.repository import Gtk  # noqa: E402


def say(text):
    print("FIELD", text, flush=True)


window = Gtk.Window(title="Text field", default_width=800, default_height=500)
view = Gtk.TextView()
view.connect("focus-in-event", lambda *_: say("entered"))
view.connect("focus-out-event", lambda *_: say("left"))
window.add(view)
window.connect("destroy", Gtk.main_quit)
window.connect("map-event", lambda *_: say("shown"))
window.show_all()
Gtk.main()
