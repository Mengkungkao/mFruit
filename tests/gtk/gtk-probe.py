"""Draw a few GTK 3 widgets with the theme GTK_THEME names, off screen, and
print what they look like as `PROBE {json}`: the colour at the middle of the
default button, the on switch, the ticked check box, the filled part of a
slider and the selected list row, and the window's background. Saves the
picture to the path given as the first argument.

It needs a display (Wayland or X11), as any GTK program does. Run it with
python3 -I; test_desktop_theme.py and test_session_dpkg.py run it."""

import json
import sys

import gi

gi.require_version("Gtk", "3.0")
gi.require_version("Gdk", "3.0")
from gi.repository import GLib, Gtk  # noqa: E402

out = sys.argv[1]

window = Gtk.OffscreenWindow()
box = Gtk.Box(orientation=Gtk.Orientation.VERTICAL, spacing=12, margin=16)
window.add(box)

button = Gtk.Button(label="Install")
button.get_style_context().add_class("suggested-action")
button.set_size_request(160, 40)

switch = Gtk.Switch(active=True, halign=Gtk.Align.START)

check = Gtk.CheckButton(label="Remember me", active=True)

scale = Gtk.Scale.new_with_range(Gtk.Orientation.HORIZONTAL, 0, 100, 1)
scale.set_value(80)
scale.set_draw_value(False)
scale.set_size_request(300, -1)

listbox = Gtk.ListBox()
for text in ("Wi-Fi", "Bluetooth"):
    row = Gtk.ListBoxRow()
    row.add(Gtk.Label(label=text, xalign=0, margin=8))
    listbox.add(row)
listbox.select_row(listbox.get_row_at_index(0))

link = Gtk.LinkButton(uri="https://example.invalid/", label="A link")

for widget in (button, switch, check, scale, listbox, link):
    box.pack_start(widget, False, False, 0)
window.set_default_size(360, 0)
window.show_all()


def centre(pixbuf, widget, dx=0.5, dy=0.5):
    allocation = widget.get_allocation()
    x = int(allocation.x + allocation.width * dx)
    y = int(allocation.y + allocation.height * dy)
    return pixel(pixbuf, x, y)


def pixel(pixbuf, x, y):
    data = pixbuf.get_pixels()
    offset = y * pixbuf.get_rowstride() + x * pixbuf.get_n_channels()
    return "#%02x%02x%02x" % tuple(data[offset:offset + 3])


def shoot():
    pixbuf = window.get_pixbuf()
    if pixbuf is None:
        return True
    pixbuf.savev(out, "png", [], [])
    # The box GTK draws for the tick is at the start of the check button;
    # its top left stays clear of the tick.
    check_alloc = check.get_allocation()
    indicator = pixel(pixbuf, check_alloc.x + 6, check_alloc.y + check_alloc.height // 2 - 4)
    switch_alloc = switch.get_allocation()
    background = pixel(pixbuf, box.get_allocation().width - 24, switch_alloc.y + switch_alloc.height // 2)
    scale_alloc = scale.get_allocation()
    settings = Gtk.Settings.get_default()
    probe = {
        "theme": settings.get_property("gtk-theme-name"),
        "background": background,
        "button": centre(pixbuf, button, 0.12, 0.5),
        "switch": centre(pixbuf, switch, 0.25, 0.5),
        "check": indicator,
        "scale": pixel(pixbuf, scale_alloc.x + scale_alloc.width // 4, scale_alloc.y + scale_alloc.height // 2),
        "row": centre(pixbuf, listbox.get_row_at_index(0), 0.9, 0.5),
    }
    print("PROBE " + json.dumps(probe), flush=True)
    Gtk.main_quit()
    return False


GLib.timeout_add(300, shoot)
GLib.timeout_add_seconds(20, lambda: sys.exit("gtk-probe: nothing drawn in 20 s"))
Gtk.main()
