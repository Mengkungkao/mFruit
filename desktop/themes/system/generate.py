#!/usr/bin/python3
"""Make the mFruit OS themes for programs that are not written with the
MFruit QML module: labwc's window decorations and menus, GTK 3 (and through
it Qt's GTK platform theme), and the mFruit icon theme.

The colours come from the design tokens in ../MFruit/Theme.qml, so windows,
menus and other people's apps match the shell. Run it with a directory to
write into; it writes share/themes/ and share/icons/ there:

    generate.py OUT [--tokens path/to/Theme.qml]

Python's standard library only: it runs in the package build.
"""

import argparse
import re
import shutil
from pathlib import Path

HERE = Path(__file__).resolve().parent
TOKENS = HERE.parent / "MFruit" / "Theme.qml"

# The accent whose themes have the plain names, mFruit and mFruit-Dark. Every
# other accent has its own: mFruit-Blue and mFruit-Blue-Dark. Those with more
# contrast say so too: mFruit-Contrast, mFruit-Blue-Contrast-Dark. The shell
# puts the same names together (Appearance::themeName).
DEFAULT_ACCENT = "orange"

# As Theme.qml calls its sets of colours: whether each is dark, and has more
# contrast.
SCHEMES = {"light": (False, False), "dark": (True, False),
           "lightContrast": (False, True), "darkContrast": (True, True)}


def theme_name(accent, scheme):
    dark, contrast = SCHEMES[scheme]
    return ("mFruit" + ("" if accent == DEFAULT_ACCENT else f"-{accent.capitalize()}")
            + ("-Contrast" if contrast else "") + ("-Dark" if dark else ""))


def look(scheme):
    """The scheme in words, for the files' first lines."""
    dark, contrast = SCHEMES[scheme]
    return ("dark" if dark else "light") + (", more contrast" if contrast else "")


# Tokens ---------------------------------------------------------------------

def read_tokens(path):
    """{'light': {accent: {name: (r, g, b, a)}}, 'dark': {...}, ...} from
    Theme.qml: the four Colors blocks, each with the colours of every accent in its
    scheme's list. Qt writes colours as #rrggbb or #aarrggbb."""
    text = Path(path).read_text()
    tokens = {}
    for scheme in SCHEMES:
        start = re.search(r"readonly property Colors %sColors: Colors \{" % scheme, text)
        if not start:
            raise SystemExit(f"generate.py: no {scheme}Colors block in {path}")
        depth, end = 1, start.end()
        while depth:
            depth += {"{": 1, "}": -1}.get(text[end], 0)
            end += 1
        block = text[start.end():end - 1]
        colours = {}
        for name, value in re.findall(r'^\s*(\w+):\s*"(#[0-9a-fA-F]{6}(?:[0-9a-fA-F]{2})?)"', block, re.M):
            colours[name] = parse(value)
        tokens[scheme] = {name: {**colours, **accent, "link": accent["accent"]}
                          for name, accent in read_accents(text, scheme, path).items()}
    if DEFAULT_ACCENT not in tokens["light"] or any(list(t) != list(tokens["light"]) for t in tokens.values()):
        raise SystemExit(f"generate.py: not every scheme has the same accents in {path}")
    return tokens


def read_accents(text, scheme, path):
    """{accent: {name: (r, g, b, a)}} from the list of AccentColors of one
    scheme."""
    listed = re.search(r"readonly property list<AccentColors> %sAccents: \[(.*?)\]" % scheme, text, re.S)
    if not listed:
        raise SystemExit(f"generate.py: no {scheme}Accents list in {path}")
    accents = {}
    for item in re.findall(r"AccentColors \{(.*?)\}", listed.group(1), re.S):
        name = re.search(r'\bname: "(\w+)"', item).group(1)
        accents[name] = {key: parse(value) for key, value in re.findall(r'(\w+): "(#[0-9a-fA-F]+)"', item)}
    return accents


def parse(value):
    value = value.lstrip("#")
    if len(value) == 6:
        return (int(value[0:2], 16), int(value[2:4], 16), int(value[4:6], 16), 255)
    return (int(value[2:4], 16), int(value[4:6], 16), int(value[6:8], 16), int(value[0:2], 16))


def over(fg, bg):
    """fg composited over an opaque bg."""
    a = fg[3] / 255
    return tuple(round(f * a + b * (1 - a)) for f, b in zip(fg[:3], bg[:3])) + (255,)


def mix(a, b, amount):
    """a moved amount (0..1) of the way to b; opaque."""
    return tuple(round(x + (y - x) * amount) for x, y in zip(a[:3], b[:3])) + (255,)


def rgb(c):
    return "#%02x%02x%02x" % c[:3]


def rgba_hex(c):
    """labwc's #rrggbbaa."""
    return "#%02x%02x%02x%02x" % (c[0], c[1], c[2], c[3])


def css_rgba(c):
    if c[3] == 255:
        return rgb(c)
    return "rgba(%d, %d, %d, %.3g)" % (c[0], c[1], c[2], c[3] / 255)


def palette(tokens, accent, scheme):
    """The colours the themes use, opaque where the programs need them so."""
    colours = tokens[scheme][accent]
    buttons = tokens["darkContrast" if SCHEMES[scheme][1] else "dark"][accent]
    c = dict(colours)
    dark, _ = SCHEMES[scheme]
    page = c["background"]
    bar = c["secondaryBackground"]
    menu = c["tertiaryBackground"] if dark else c["background"]
    return {
        "dark": dark,
        "look": look(scheme),
        "page": page,
        "bar": bar,
        "barInactive": mix(page, bar, 0.5) if dark else page,
        "menu": menu,
        "label": c["label"],
        "secondaryLabel": over(c["secondaryLabel"], bar),
        "tertiaryLabel": over(c["tertiaryLabel"], bar),
        "menuSecondary": over(c["secondaryLabel"], menu),
        "separator": c["opaqueSeparator"],
        "hover": over(c["fill"], bar),
        "accent": c["accent"],
        "accentLabel": c["accentLabel"],
        "accentDeep": mix(c["accent"], (0, 0, 0, 255), 0.15),
        "accentBright": mix(c["accent"], (255, 255, 255, 255), 0.12),
        "link": c["link"],
        "selection": c["selection"],
        "focus": c["focusRing"],
        "danger": c["danger"],
        "warning": c["warning"],
        "success": c["success"],
        "shadow": c["shadow"],
        # The window buttons: the dark look's colours, which show on a light
        # title bar too.
        "idleButton": mix(page if not dark else bar, c["label"], 0.24),
        "close": buttons["danger"],
        "minimise": buttons["warning"],
        "fullScreen": buttons["success"],
    }


# labwc ----------------------------------------------------------------------

def themerc(p, name):
    shadow = p["shadow"]
    inactive_shadow = shadow[:3] + (shadow[3] // 2,)
    snap = p["accent"][:3] + (0x40,)
    lines = [
        f"# {name}: labwc's window decorations, menus and on-screen displays for",
        f"# mFruit OS ({p['look']}). Made by mfruitos-desktop-theme's generate.py",
        "# from the MFruit design tokens: change those, not this file.",
        "# Corners, shadows and fonts are in /etc/xdg/labwc/rc.xml.",
        "",
        "border.width: 1",
        "window.titlebar.padding.width: 8",
        "window.titlebar.padding.height: 8",
        f"window.active.border.color: {rgb(p['separator'])}",
        f"window.inactive.border.color: {rgb(p['separator'])}",
        f"window.active.indicator.toggled-keybind.color: {rgb(p['danger'])}",
        f"window.active.title.bg.color: {rgb(p['bar'])}",
        f"window.inactive.title.bg.color: {rgb(p['barInactive'])}",
        f"window.active.label.text.color: {rgb(p['label'])}",
        f"window.inactive.label.text.color: {rgb(p['tertiaryLabel'])}",
        "window.label.text.justify: center",
        "window.button.width: 24",
        "window.button.height: 24",
        "window.button.spacing: 0",
        f"window.button.hover.bg.color: {rgb(p['hover'])}",
        "window.button.hover.bg.corner-radius: 12",
        f"window.active.button.unpressed.image.color: {rgb(p['secondaryLabel'])}",
        f"window.inactive.button.unpressed.image.color: {rgb(p['tertiaryLabel'])}",
        "window.active.shadow.size: 40",
        "window.inactive.shadow.size: 24",
        f"window.active.shadow.color: {rgba_hex(shadow)}",
        f"window.inactive.shadow.color: {rgba_hex(inactive_shadow)}",
        "magnifier.border.width: 2",
        f"magnifier.border.color: {rgb(p['accent'])}",
        "",
        "menu.overlap.x: 0",
        "menu.overlap.y: 0",
        "menu.width.min: 180",
        "menu.width.max: 360",
        "menu.border.width: 1",
        f"menu.border.color: {rgb(p['separator'])}",
        "menu.items.padding.x: 12",
        "menu.items.padding.y: 6",
        f"menu.items.bg.color: {rgb(p['menu'])}",
        f"menu.items.text.color: {rgb(p['label'])}",
        f"menu.items.active.bg.color: {rgb(p['accent'])}",
        f"menu.items.active.text.color: {rgb(p['accentLabel'])}",
        "menu.separator.width: 1",
        "menu.separator.padding.width: 8",
        "menu.separator.padding.height: 4",
        f"menu.separator.color: {rgb(p['separator'])}",
        f"menu.title.bg.color: {rgb(p['menu'])}",
        "menu.title.text.justify: center",
        f"menu.title.text.color: {rgb(p['menuSecondary'])}",
        "",
        f"osd.bg.color: {rgb(p['menu'])}",
        f"osd.border.color: {rgb(p['separator'])}",
        "osd.border.width: 1",
        f"osd.label.text.color: {rgb(p['label'])}",
        f"osd.window-switcher.style-classic.item.active.border.color: {rgb(p['accent'])}",
        f"osd.window-switcher.style-classic.item.active.bg.color: {rgba_hex(snap)}",
        f"osd.window-switcher.style-thumbnail.item.active.border.color: {rgb(p['accent'])}",
        f"osd.window-switcher.style-thumbnail.item.active.bg.color: {rgba_hex(snap)}",
        f"osd.window-switcher.preview.border.color: {rgb(p['accent'])}",
        "",
        f"snapping.overlay.region.bg.color: {rgba_hex(snap)}",
        f"snapping.overlay.edge.bg.color: {rgba_hex(snap)}",
        f"snapping.overlay.region.border.color: {rgb(p['accent'])}",
        f"snapping.overlay.edge.border.color: {rgb(p['accent'])}",
        "",
    ]
    return "\n".join(lines)


# The title bar's buttons, round and 14 across on a 24-pixel square: close,
# minimise and full screen (labwc's iconify and max; max_toggled is max in a
# maximised window). Each has its colour and its symbol, original drawings:
# a cross, a line, and the corners of a screen, outwards or inwards.
WINDOW_BUTTONS = {
    "close": ("close", "M9.6 9.6 L14.4 14.4 M14.4 9.6 L9.6 14.4"),
    "iconify": ("minimise", "M9 12 H15"),
    "max": ("fullScreen", "M9.2 11 V9.2 H11 M13 14.8 H14.8 V13"),
    "max_toggled": ("fullScreen", "M11.2 9 V11.2 H9 M15 12.8 H12.8 V15"),
}


def window_buttons(folder, p, contrast):
    """The buttons of one theme. A window that is not in front has grey ones, until
    the pointer is on them. The symbols show under the pointer, and always
    with more contrast."""
    for button, (colour, symbol) in WINDOW_BUTTONS.items():
        for hover in (False, True):
            for state in ("active", "inactive"):
                fill = p[colour] if state == "active" or hover else p["idleButton"]
                edge = mix(fill, (0, 0, 0, 255), 0.55 if contrast else 0.14)
                lines = [f'  <circle cx="12" cy="12" r="6.5" fill="{rgb(fill)}" stroke="{rgb(edge)}" stroke-width="1"/>']
                if hover or contrast:
                    ink = mix(fill, (0, 0, 0, 255), 0.72)
                    lines.append(f'  <path d="{symbol}" fill="none" stroke="{rgb(ink)}" stroke-width="1.5" '
                                 'stroke-linecap="round" stroke-linejoin="round"/>')
                (folder / f"{button}{'_hover' if hover else ''}-{state}.svg").write_text(
                    '<svg xmlns="http://www.w3.org/2000/svg" width="24" height="24" viewBox="0 0 24 24">\n'
                    + "\n".join(lines) + "\n</svg>\n")


# GTK 3 ----------------------------------------------------------------------

ADWAITA = "resource:///org/gtk/libgtk/theme/Adwaita/gtk-contained.css"
ADWAITA_DARK = "resource:///org/gtk/libgtk/theme/Adwaita/gtk-contained-dark.css"


def gtk_css(p, name):
    # The rules are the same for every accent: they are in mFruit's folder.
    rules = "" if name == theme_name(DEFAULT_ACCENT, "light") else "../../mFruit/gtk-3.0/"
    defines = {
        "mfruit_accent": p["accent"],
        "mfruit_accent_label": p["accentLabel"],
        "mfruit_accent_deep": p["accentDeep"],
        "mfruit_accent_bright": p["accentBright"],
        "mfruit_link": p["link"],
        "mfruit_focus": p["focus"],
        "mfruit_selection": p["selection"],
        "mfruit_page": p["page"],
        "mfruit_bar": p["bar"],
        "mfruit_label": p["label"],
        "mfruit_secondary_label": p["secondaryLabel"],
        "mfruit_separator": p["separator"],
        "mfruit_hover": p["hover"],
        "mfruit_close": p["close"],
        "mfruit_idle_button": p["idleButton"],
        "mfruit_minimise": p["minimise"],
        "mfruit_full_screen": p["fullScreen"],
        # Adwaita's own names, which some apps look up.
        "theme_selected_bg_color": p["accent"],
        "theme_selected_fg_color": p["accentLabel"],
        "theme_unfocused_selected_bg_color": p["accent"],
        "theme_unfocused_selected_fg_color": p["accentLabel"],
        "warning_color": p["warning"],
        "error_color": p["danger"],
        "success_color": p["success"],
    }
    lines = [
        f"/* {name}: GTK 3 for mFruit OS ({p['look']}). Adwaita, with the mFruit",
        "   accent, selection and links. Made by mfruitos-desktop-theme's",
        "   generate.py from the MFruit design tokens: change those, not this",
        "   file. The rules are in mfruit.css, and those for the file manager in",
        "   pcmanfm.css. */",
        "",
        f'@import url("{ADWAITA_DARK if p["dark"] else ADWAITA}");',
        "",
    ]
    lines += [f"@define-color {key} {css_rgba(value)};" for key, value in defines.items()]
    lines += ["", f'@import url("{rules}mfruit.css");', f'@import url("{rules}pcmanfm.css");', ""]
    return "\n".join(lines)


# Icons ----------------------------------------------------------------------

# Original drawings on a 64-unit grid: a folder with a glyph for the special
# folders, a page with a glyph for kinds of file, a few devices, and app
# icons for the apps mFruit OS brings that Adwaita has no picture for.
FOLDER_GLYPHS = {
    "folder": "",
    "folder-open": "",
    "user-home": "M32 26 L20 36 V48 H28 V40 H36 V48 H44 V36 Z",
    "user-desktop": "M20 30 H44 V44 H20 Z M28 47 H36 V49 H28 Z",
    "folder-documents": "M22 30 H42 V33 H22 Z M22 37 H42 V40 H22 Z M22 44 H36 V47 H22 Z",
    "folder-download": "M30 27 H34 V39 L39 34 L42 37 L32 47 L22 37 L25 34 L30 39 Z",
    "folder-music": "M28 28 L42 25 V43 A4 4 0 1 1 39 39.2 V30 L31 31.8 V45 A4 4 0 1 1 28 41.2 Z",
    "folder-pictures": "M20 30 H44 V48 H20 Z M23 45 L30 37 L35 42 L38 39 L41 45 Z",
    "folder-videos": "M27 28 L43 38 L27 48 Z",
    "folder-templates": "M22 28 H38 L42 32 V48 H22 Z",
    "folder-publicshare": "M24 40 A4 4 0 1 0 24.01 40 Z M40 30 A4 4 0 1 0 40.01 30 Z M40 46 A4 4 0 1 0 40.01 46 Z "
                          "M26 38 L38 31 L39 33 L27 40 Z M26 42 L38 47 L39 45 L27 40 Z",
    "folder-remote": "M32 27 A11 11 0 1 0 32.01 27 Z M32 29.5 A8.5 8.5 0 1 1 31.99 29.5 Z "
                     "M22 37 H42 V39 H22 Z M31 28 H33 V48 H31 Z",
    "user-trash": "M24 30 H40 L38 48 H26 Z M22 27 H42 V30 H22 Z M29 24 H35 V27 H29 Z",
}

MIME_GLYPHS = {
    "text-x-generic": ("#7a7670", "M20 30 H44 V33 H20 Z M20 37 H44 V40 H20 Z M20 44 H38 V47 H20 Z"),
    "text-x-script": ("#4f6b3a", "M24 34 L18 40 L24 46 L26 44 L22 40 L26 36 Z M40 34 L46 40 L40 46 L38 44 L42 40 L38 36 Z"),
    "text-x-python": ("#2f5d8a", "M24 34 L18 40 L24 46 L26 44 L22 40 L26 36 Z M40 34 L46 40 L40 46 L38 44 L42 40 L38 36 Z"),
    "application-x-executable": ("#5a4a8a", "M24 34 L32 40 L24 46 Z M34 44 H42 V47 H34 Z"),
    "application-x-generic": ("#7a7670", "M22 32 H42 V48 H22 Z M26 28 H38 V32 H26 Z"),
    "package-x-generic": ("#8a5a2b", "M20 32 L32 26 L44 32 V46 L32 52 L20 46 Z"),
    "image-x-generic": ("#2f7d6b", "M20 32 H44 V48 H20 Z M23 45 L30 38 L35 42 L38 39 L41 45 Z"),
    "audio-x-generic": ("#a23c5a", "M28 30 L42 27 V43 A4 4 0 1 1 39 39.2 V32 L31 33.8 V45 A4 4 0 1 1 28 41.2 Z"),
    "video-x-generic": ("#3c4fa2", "M26 31 L42 40 L26 49 Z"),
    "x-office-document": ("#2f5d8a", "M20 30 H44 V33 H20 Z M20 37 H44 V40 H20 Z M20 44 H38 V47 H20 Z"),
}

DEVICES = {
    "drive-harddisk": "M10 22 H54 A4 4 0 0 1 58 26 V42 A4 4 0 0 1 54 46 H10 A4 4 0 0 1 6 42 V26 A4 4 0 0 1 10 22 Z",
    "drive-removable-media": "M18 12 H46 A4 4 0 0 1 50 16 V48 A4 4 0 0 1 46 52 H18 A4 4 0 0 1 14 48 V16 A4 4 0 0 1 18 12 Z",
    "media-flash": "M22 8 H42 V20 H22 Z M16 20 H48 A4 4 0 0 1 52 24 V52 A4 4 0 0 1 48 56 H16 A4 4 0 0 1 12 52 V24 A4 4 0 0 1 16 20 Z",
}

# App icons fill the whole square: the shell clips them to its squircle,
# and elsewhere their own rounded corners show. The file manager (PCManFM's
# Icon=system-file-manager, which Adwaita no longer draws): a white folder
# on the theme's blue (light #2f74e8, dark #4d93ff).
APPS = {
    "system-file-manager": ("#4d93ff", "#2f74e8",
                            "M15 21 A3 3 0 0 1 18 18 H27 A3 3 0 0 1 29.2 19 L31.5 21.5 A3 3 0 0 0 33.7 22.5 "
                            "H46 A3 3 0 0 1 49 25.5 V45 A3 3 0 0 1 46 48 H18 A3 3 0 0 1 15 45 Z",
                            "M13.5 29 A3 3 0 0 1 16.5 26 H47.5 A3 3 0 0 1 50.5 29 L49.3 45.2 A3 3 0 0 1 46.3 48 "
                            "H17.7 A3 3 0 0 1 14.7 45.2 Z"),
}

# Icons drawn whole, for apps mFruit OS shows under its own names: htop as
# Processing (a line of activity over a faint grid, on graphite) and Zutty
# as Command (a prompt and a cursor, on graphite). Original drawings.
GRAPHITE = ('  <defs><linearGradient id="fill" x1="0" y1="0" x2="0" y2="1">'
            '<stop offset="0" stop-color="#3a4150"/><stop offset="1" stop-color="#161a21"/></linearGradient>'
            '{defs}</defs>\n'
            '  <rect width="64" height="64" rx="14" fill="url(#fill)"/>\n'
            '  <rect x="0.75" y="0.75" width="62.5" height="62.5" rx="13.25" fill="none" stroke="#ffffff" '
            'stroke-opacity="0.1" stroke-width="1.5"/>\n')
MINT = "#5ff0b8"
DRAWN_APPS = {
    "htop": GRAPHITE.format(defs='<linearGradient id="area" x1="0" y1="0" x2="0" y2="1">'
                                 f'<stop offset="0" stop-color="{MINT}" stop-opacity="0.5"/>'
                                 f'<stop offset="1" stop-color="{MINT}" stop-opacity="0"/></linearGradient>')
    + '  <path d="M12 21 H52 M12 31 H52 M12 41 H52" stroke="#ffffff" stroke-opacity="0.09" stroke-width="1"/>\n'
    + '  <path fill="url(#area)" d="M12 44 L19 37 L25 40 L32 26 L38 33 L44 19 L52 24 V51 H12 Z"/>\n'
    + f'  <path fill="none" stroke="{MINT}" stroke-width="2.6" stroke-linecap="round" stroke-linejoin="round" '
    + 'd="M12 44 L19 37 L25 40 L32 26 L38 33 L44 19 L52 24"/>\n'
    + '  <circle cx="44" cy="19" r="3" fill="#ffffff"/>\n',
    "zutty": GRAPHITE.format(defs="")
    + '  <path fill="none" stroke="#ffffff" stroke-width="4.2" stroke-linecap="round" stroke-linejoin="round" '
    + 'd="M18 21 L29.5 32 L18 43"/>\n'
    + f'  <rect x="33" y="39.5" width="14" height="4.2" rx="2.1" fill="{MINT}"/>\n',
}

FOLDER_BACK = "#d9772b"
FOLDER_FRONT = "#f08a24"
FOLDER_FRONT_TOP = "#f5a04a"
GLYPH_ON_FOLDER = "#ffffff"


def svg(body):
    return ('<?xml version="1.0" encoding="UTF-8"?>\n'
            '<svg xmlns="http://www.w3.org/2000/svg" width="64" height="64" viewBox="0 0 64 64">\n'
            f"{body}</svg>\n")


def symbolic_svg(shape):
    return ('<?xml version="1.0" encoding="UTF-8"?>\n'
            '<svg xmlns="http://www.w3.org/2000/svg" width="16" height="16" viewBox="0 0 16 16">\n'
            f'  <path fill="#000000" d="{shape}"/>\n</svg>\n')


def folder_svg(name, glyph):
    open_folder = name == "folder-open"
    front_top = 24 if open_folder else 20
    body = (
        '  <defs><linearGradient id="front" x1="0" y1="0" x2="0" y2="1">'
        f'<stop offset="0" stop-color="{FOLDER_FRONT_TOP}"/><stop offset="1" stop-color="{FOLDER_FRONT}"/>'
        "</linearGradient></defs>\n"
        f'  <path fill="{FOLDER_BACK}" d="M8 12 A4 4 0 0 1 12 8 H25 A4 4 0 0 1 28 9.4 L31.5 13.5 '
        'A4 4 0 0 0 34.6 15 H52 A4 4 0 0 1 56 19 V50 A4 4 0 0 1 52 54 H12 A4 4 0 0 1 8 50 Z"/>\n'
        f'  <path fill="url(#front)" d="M6 {front_top + 4} A4 4 0 0 1 10 {front_top} H54 A4 4 0 0 1 58 {front_top + 4} '
        'L56.5 52 A4 4 0 0 1 52.5 56 H11.5 A4 4 0 0 1 7.5 52 Z"/>\n'
    )
    if glyph:
        body += f'  <path fill="{GLYPH_ON_FOLDER}" fill-opacity="0.9" fill-rule="evenodd" d="{glyph}"/>\n'
    return svg(body)


def trash_svg(glyph):
    body = (
        '  <rect x="10" y="10" width="44" height="48" rx="10" fill="#8f8b85"/>\n'
        f'  <path fill="#ffffff" fill-opacity="0.92" d="{glyph}"/>\n'
    )
    return svg(body)


def page_svg(colour, glyph):
    body = (
        '  <path fill="#ffffff" stroke="#cac8c4" stroke-width="1.5" '
        'd="M14 6.75 H38 L50.25 19 V54 A3.25 3.25 0 0 1 47 57.25 H17 A3.25 3.25 0 0 1 13.75 54 V10 '
        'A3.25 3.25 0 0 1 17 6.75 Z"/>\n'
        '  <path fill="#e4e1dc" d="M38 7.5 V16 A3 3 0 0 0 41 19 H49.5 Z"/>\n'
        f'  <path fill="{colour}" fill-rule="evenodd" d="{glyph}"/>\n'
    )
    return svg(body)


def app_svg(top, bottom, back, front):
    body = (
        '  <defs><linearGradient id="fill" x1="0" y1="0" x2="0" y2="1">'
        f'<stop offset="0" stop-color="{top}"/><stop offset="1" stop-color="{bottom}"/>'
        "</linearGradient></defs>\n"
        '  <rect width="64" height="64" rx="14" fill="url(#fill)"/>\n'
        f'  <path fill="#ffffff" fill-opacity="0.7" d="{back}"/>\n'
        f'  <path fill="#ffffff" d="{front}"/>\n'
    )
    return svg(body)


def device_svg(shape):
    body = (
        f'  <path fill="#6f6b66" d="{shape}"/>\n'
        '  <circle cx="32" cy="38" r="4" fill="#f08a24"/>\n'
    )
    return svg(body)


# The file manager's toolbar, in one colour on a 16-unit grid: GTK fills them
# with the text's colour (so no strokes). PCManFM names them fm-new (a new
# window), fm-icons and fm-details (how the files are shown) and brings small
# coloured pictures of its own. The rest of its toolbar is Adwaita's.
SYMBOLIC_ACTIONS = {
    "fm-new": (
        "M3 2 H13 A2 2 0 0 1 15 4 V7 H13.5 V6 H2.5 V12 A0.5 0.5 0 0 0 3 12.5 H7 V14 H3 A2 2 0 0 1 1 12 V4 A2 2 0 0 1 3 2 Z "
        "M11.25 8.5 H12.75 V10.75 H15 V12.25 H12.75 V14.5 H11.25 V12.25 H9 V10.75 H11.25 Z"),
    "fm-icons": (
        "M3 2 H6 A1 1 0 0 1 7 3 V6 A1 1 0 0 1 6 7 H3 A1 1 0 0 1 2 6 V3 A1 1 0 0 1 3 2 Z "
        "M10 2 H13 A1 1 0 0 1 14 3 V6 A1 1 0 0 1 13 7 H10 A1 1 0 0 1 9 6 V3 A1 1 0 0 1 10 2 Z "
        "M3 9 H6 A1 1 0 0 1 7 10 V13 A1 1 0 0 1 6 14 H3 A1 1 0 0 1 2 13 V10 A1 1 0 0 1 3 9 Z "
        "M10 9 H13 A1 1 0 0 1 14 10 V13 A1 1 0 0 1 13 14 H10 A1 1 0 0 1 9 13 V10 A1 1 0 0 1 10 9 Z"),
    "fm-details": (
        "M2 3 H4 V5 H2 Z "
        "M6 3.25 H14 V4.75 H6 Z "
        "M2 7 H4 V9 H2 Z "
        "M6 7.25 H14 V8.75 H6 Z "
        "M2 11 H4 V13 H2 Z "
        "M6 11.25 H14 V12.75 H6 Z"),
}


INDEX_THEME = """\
[Icon Theme]
Name=mFruit
Comment=mFruit OS icons: folders, kinds of file, drives and apps, over Adwaita
Inherits=Adwaita,hicolor
Example=folder
Directories=scalable/places,scalable/mimetypes,scalable/devices,scalable/apps,symbolic/actions

[scalable/places]
Context=Places
Size=64
MinSize=16
MaxSize=512
Type=Scalable

[scalable/mimetypes]
Context=MimeTypes
Size=64
MinSize=16
MaxSize=512
Type=Scalable

[scalable/devices]
Context=Devices
Size=64
MinSize=16
MaxSize=512
Type=Scalable

[scalable/apps]
Context=Applications
Size=64
MinSize=16
MaxSize=512
Type=Scalable

[symbolic/actions]
Context=Actions
Size=16
MinSize=8
MaxSize=512
Type=Scalable
"""


def icons(out):
    root = out / "share" / "icons" / "mFruit"
    places = root / "scalable" / "places"
    mimetypes = root / "scalable" / "mimetypes"
    devices = root / "scalable" / "devices"
    apps = root / "scalable" / "apps"
    actions = root / "symbolic" / "actions"
    for d in (places, mimetypes, devices, apps, actions):
        d.mkdir(parents=True, exist_ok=True)
    (root / "index.theme").write_text(INDEX_THEME)
    for name, glyph in FOLDER_GLYPHS.items():
        drawing = trash_svg(glyph) if name == "user-trash" else folder_svg(name, glyph)
        (places / f"{name}.svg").write_text(drawing)
    for name, (colour, glyph) in MIME_GLYPHS.items():
        (mimetypes / f"{name}.svg").write_text(page_svg(colour, glyph))
    for name, shape in DEVICES.items():
        (devices / f"{name}.svg").write_text(device_svg(shape))
    for name, (top, bottom, back, front) in APPS.items():
        (apps / f"{name}.svg").write_text(app_svg(top, bottom, back, front))
    for name, body in DRAWN_APPS.items():
        (apps / f"{name}.svg").write_text(svg(body))
    for name, shape in SYMBOLIC_ACTIONS.items():
        (actions / f"{name}-symbolic.svg").write_text(symbolic_svg(shape))


# ----------------------------------------------------------------------------

INDEX = """\
[Desktop Entry]
Type=X-GNOME-Metatheme
Name={name}
Comment=mFruit OS ({scheme})
Encoding=UTF-8

[X-GNOME-Metatheme]
GtkTheme={name}
IconTheme=mFruit
CursorTheme=Adwaita
"""


def generate(out, tokens_path=TOKENS):
    out = Path(out)
    tokens = read_tokens(tokens_path)
    for scheme, accents in tokens.items():
        for accent in accents:
            name = theme_name(accent, scheme)
            p = palette(tokens, accent, scheme)
            theme = out / "share" / "themes" / name
            (theme / "labwc").mkdir(parents=True, exist_ok=True)
            (theme / "gtk-3.0").mkdir(parents=True, exist_ok=True)
            (theme / "index.theme").write_text(INDEX.format(name=name, scheme=f"{look(scheme)}, {accent}"))
            (theme / "labwc" / "themerc").write_text(themerc(p, name))
            window_buttons(theme / "labwc", p, SCHEMES[scheme][1])
            (theme / "gtk-3.0" / "gtk.css").write_text(gtk_css(p, name))
            if not p["dark"]:
                # GTK asks a light theme for gtk-dark.css when an app prefers dark.
                other = scheme.replace("light", "dark")
                dark = palette(tokens, accent, other)
                (theme / "gtk-3.0" / "gtk-dark.css").write_text(gtk_css(dark, name))
    for sheet in ("mfruit.css", "pcmanfm.css"):
        shutil.copyfile(HERE / "gtk-3.0" / sheet,
                        out / "share" / "themes" / theme_name(DEFAULT_ACCENT, "light") / "gtk-3.0" / sheet)
    icons(out)


def main():
    parser = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    parser.add_argument("out", help="directory to write share/themes/ and share/icons/ into")
    parser.add_argument("--tokens", default=TOKENS, help="Theme.qml with the colour tokens")
    args = parser.parse_args()
    generate(args.out, args.tokens)


if __name__ == "__main__":
    main()
