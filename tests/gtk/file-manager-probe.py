"""Puts together the window of PCManFM (Raspberry Pi's 1.4.0-1+rpt9) out of
plain GTK 3 widgets with its names and nesting, and the same window without
the names, as another app might have it. Draws both off screen and prints,
for each, the colours the theme gives their parts (0 to 1), and the colours
(#rrggbb) that the Home and New Folder buttons are drawn with:

    PROBE {"pcmanfm": {"toolbar": [r, g, b, a], "home": [...], ...}, "other": {...}}

It needs a display, as any GTK program does. Run it with python3 -I;
test_desktop_theme.py runs it.
"""

import json
from collections import Counter

import gi

gi.require_version("Gtk", "3.0")
from gi.repository import GLib, Gtk  # noqa: E402


def framed(child):
    scrolled = Gtk.ScrolledWindow(shadow_type=Gtk.ShadowType.IN)
    scrolled.add(child)
    return scrolled


def tree():
    view = Gtk.TreeView(model=Gtk.ListStore(str), headers_visible=False)
    view.append_column(Gtk.TreeViewColumn("", Gtk.CellRendererText(), text=0))
    view.get_model().append(["Home Folder"])
    return view


def build(named):
    """The window, and its parts by name. named gives them PCManFM's."""
    window = Gtk.OffscreenWindow(default_width=640, default_height=400)
    column = Gtk.Box(orientation=Gtk.Orientation.VERTICAL)
    menubar, toolbar = Gtk.MenuBar(), Gtk.Toolbar()
    menubar.append(Gtk.MenuItem(label="File"))
    # New Folder comes without a picture; Home's is in colour in the theme.
    new_folder, home = Gtk.ToolButton(), Gtk.ToolButton(icon_name="user-home")
    toolbar.insert(new_folder, -1)
    toolbar.insert(home, -1)
    notebook, paned = Gtk.Notebook(show_tabs=False), Gtk.Paned()
    side = Gtk.Box(orientation=Gtk.Orientation.VERTICAL)
    places, frame = tree(), None
    frame = framed(places)
    side.pack_start(frame, True, True, 0)
    # libfm's icon view is a widget of its own that draws as a view.
    icons = Gtk.DrawingArea()
    icons.get_style_context().add_class("view")
    files = Gtk.Box()
    files.pack_start(framed(icons), True, True, 0)
    paned.add1(side)
    paned.add2(files)
    notebook.append_page(paned, None)
    statusbar = Gtk.Statusbar()
    if named:
        menubar.set_name("menubar")
        toolbar.set_name("toolbar")
        new_folder.set_name("CrNewFolder")
        icons.set_name("exo-icon-view")
    for part, fill in ((menubar, False), (toolbar, False), (notebook, True), (statusbar, False)):
        column.pack_start(part, fill, fill, 0)
    window.add(column)
    window.show_all()
    return window, {"menubar": menubar, "toolbar": toolbar, "newFolder": new_folder, "home": home,
                    "sidePane": places, "sideFrame": frame, "icons": icons, "statusbar": statusbar}


def background(widget, state=None):
    """The widget's background now, or in another state. (GTK looks another
    state up without the widget's siblings.)"""
    context = widget.get_style_context()
    if state is None:
        colour = context.get_property("background-color", context.get_state())
    else:
        context.save()
        context.set_state(state)
        colour = context.get_property("background-color", state)
        context.restore()
    return [colour.red, colour.green, colour.blue, colour.alpha]


def drawn(window, widget):
    """The colours a widget is drawn with, the commonest first."""
    picture, at = window.get_pixbuf(), widget.get_allocation()
    data, stride, step = picture.get_pixels(), picture.get_rowstride(), picture.get_n_channels()
    seen = Counter(bytes(data[y * stride + x * step:y * stride + x * step + 3]).hex()
                   for y in range(at.y, at.y + at.height) for x in range(at.x, at.x + at.width))
    return ["#" + colour for colour, _count in seen.most_common(12)]


def measure(window, parts):
    border = parts["sideFrame"].get_style_context().get_border(Gtk.StateFlags.NORMAL)
    return {
        "menubar": background(parts["menubar"]),
        "toolbar": background(parts["toolbar"]),
        "newFolder": drawn(window, parts["newFolder"]),
        "home": drawn(window, parts["home"]),
        "sidePane": background(parts["sidePane"]),
        "sidePaneSelected": background(parts["sidePane"], Gtk.StateFlags.SELECTED),
        "frame": border.left + border.right + border.top + border.bottom,
        "icons": background(parts["icons"]),
        "iconsSelected": background(parts["icons"], Gtk.StateFlags.SELECTED),
        "statusbar": background(parts["statusbar"]),
    }


windows = {"pcmanfm": build(True), "other": build(False)}


def look():
    print("PROBE", json.dumps({name: measure(window, parts) for name, (window, parts) in windows.items()}), flush=True)
    Gtk.main_quit()
    return False


GLib.timeout_add(700, look)
Gtk.main()
