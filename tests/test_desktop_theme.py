"""mfruitos-desktop-theme: the labwc, GTK 3 and icon themes that
desktop/themes/system/generate.py makes from the MFruit colour tokens, the
GSettings defaults and the fontconfig preference.

The GTK and Qt tests draw on Wayland: they run when the tests run inside a
Wayland compositor (WAYLAND_DISPLAY set) with GTK 3 for Python, and, for Qt,
Qt's qml tool ($MFRUITOS_QML) with Qt's GTK platform theme. Otherwise they
are skipped; tests/session/run.sh runs the same checks against the installed
package in labwc.
"""

import os
import re
import shutil
import subprocess
import xml.etree.ElementTree as ET
from configparser import ConfigParser
from pathlib import Path

import pytest

from desktoptools import (SYSTEM_THEMES, css_errors, file_manager_probe, generate, gtk_probe, have_gtk3,
                          palette_probe, running_wayland)
from qmltools import MODULE, qml_runtime

OUT = os.environ.get("MFRUITOS_TEST_OUT")
SCHEMES = {"mFruit": "light", "mFruit-Dark": "dark"}


def tokens():
    """The colour tokens of Theme.qml, {'light': {name: '#rrggbb' or
    '#aarrggbb'}, 'dark': {...}}, read here without generate.py."""
    text = (MODULE / "Theme.qml").read_text()
    found = {}
    for scheme in ("light", "dark"):
        block = text.split(f"readonly property Colors {scheme}Colors: Colors {{", 1)[1].split("\n    }", 1)[0]
        found[scheme] = dict(re.findall(r'^\s*(\w+): "(#[0-9a-fA-F]+)"', block, re.M))
    return found


TOKENS = tokens()


def opaque(value):
    """An opaque token as #rrggbb."""
    assert len(value) == 7, value
    return value.lower()


@pytest.fixture(scope="module")
def built(tmp_path_factory):
    return generate(tmp_path_factory.mktemp("system-theme")) / "share"


def read_themerc(path):
    values = {}
    for line in path.read_text().splitlines():
        if not line.strip() or line.startswith("#"):
            continue
        key, sep, value = line.partition(":")
        assert sep, f"not key: value: {line!r}"
        assert key not in values, f"{key} twice"
        values[key.strip()] = value.strip()
    return values


def test_writes_every_theme_file(built):
    for name in SCHEMES:
        theme = built / "themes" / name
        for file in ("index.theme", "labwc/themerc", "gtk-3.0/gtk.css", "gtk-3.0/mfruit.css",
                     "gtk-3.0/pcmanfm.css"):
            assert (theme / file).is_file(), theme / file
    assert (built / "themes/mFruit/gtk-3.0/gtk-dark.css").is_file()
    assert (built / "icons/mFruit/index.theme").is_file()


@pytest.mark.parametrize("name", SCHEMES)
def test_labwc_theme_has_the_token_colours(built, name):
    colours = TOKENS[SCHEMES[name]]
    rc = read_themerc(built / "themes" / name / "labwc" / "themerc")
    assert rc["window.active.title.bg.color"] == opaque(colours["secondaryBackground"])
    assert rc["window.active.label.text.color"] == opaque(colours["label"])
    assert rc["window.active.border.color"] == opaque(colours["opaqueSeparator"])
    assert rc["menu.items.active.bg.color"] == opaque(colours["accent"])
    assert rc["menu.items.active.text.color"] == opaque(colours["accentLabel"])
    assert rc["window.label.text.justify"] == "center"
    # labwc reads #rrggbb or #rrggbbaa.
    for key, value in rc.items():
        if key.endswith(".color"):
            assert re.fullmatch(r"#[0-9a-f]{6}([0-9a-f]{2})?", value), (key, value)


def test_light_and_dark_title_bars_differ(built):
    light = read_themerc(built / "themes/mFruit/labwc/themerc")
    dark = read_themerc(built / "themes/mFruit-Dark/labwc/themerc")
    assert light.keys() == dark.keys()
    assert light["window.active.title.bg.color"] != dark["window.active.title.bg.color"]


def defined_colours(css):
    return dict(re.findall(r"@define-color (\w+) ([^;]+);", css))


@pytest.mark.parametrize("name", SCHEMES)
def test_gtk_theme_puts_the_accent_over_adwaita(built, name):
    scheme = SCHEMES[name]
    css = (built / "themes" / name / "gtk-3.0" / "gtk.css").read_text()
    adwaita = "gtk-contained-dark.css" if scheme == "dark" else "gtk-contained.css"
    imports = re.findall(r'@import url\("([^"]+)"\);', css)
    assert imports == [f"resource:///org/gtk/libgtk/theme/Adwaita/{adwaita}", "mfruit.css", "pcmanfm.css"]
    defined = defined_colours(css)
    assert defined["mfruit_accent"] == opaque(TOKENS[scheme]["accent"])
    assert defined["mfruit_accent_label"] == opaque(TOKENS[scheme]["accentLabel"])
    assert defined["theme_selected_bg_color"] == opaque(TOKENS[scheme]["accent"])
    assert defined["mfruit_page"] == opaque(TOKENS[scheme]["background"])
    assert defined["mfruit_bar"] == opaque(TOKENS[scheme]["secondaryBackground"])


def test_gtk_dark_variant_of_the_light_theme_is_the_dark_theme(built):
    dark_variant = defined_colours((built / "themes/mFruit/gtk-3.0/gtk-dark.css").read_text())
    dark = defined_colours((built / "themes/mFruit-Dark/gtk-3.0/gtk.css").read_text())
    assert dark_variant == dark


@pytest.mark.parametrize("sheet", ["mfruit.css", "pcmanfm.css"])
def test_rules_use_only_colours_the_theme_defines(built, sheet):
    rules = re.sub(r"/\*.*?\*/", "", (SYSTEM_THEMES / "gtk-3.0" / sheet).read_text(), flags=re.S)
    used = set(re.findall(r"@(\w+)", rules)) - {"import", "define"}
    assert used, f"{sheet} uses no colours"
    for name in SCHEMES:
        defined = defined_colours((built / "themes" / name / "gtk-3.0" / "gtk.css").read_text())
        assert used <= defined.keys(), used - defined.keys()
    # Balanced braces, so one bad rule cannot swallow the rest.
    assert rules.count("{") == rules.count("}")


def test_icon_theme(built):
    root = built / "icons" / "mFruit"
    index = ConfigParser()
    index.read(root / "index.theme")
    assert index["Icon Theme"]["Inherits"] == "Adwaita,hicolor"
    directories = index["Icon Theme"]["Directories"].split(",")
    for directory in directories:
        assert index[directory]["Type"] == "Scalable"
        assert (root / directory).is_dir(), directory
    svgs = sorted(root.glob("*/*/*.svg"))
    assert {p.parent.relative_to(root).as_posix() for p in svgs} == set(directories)
    names = {p.stem for p in svgs}
    for name in ("folder", "user-home", "user-desktop", "folder-documents", "folder-download",
                 "folder-music", "folder-pictures", "folder-videos", "user-trash",
                 "text-x-generic", "image-x-generic", "drive-removable-media",
                 # PCManFM's icon, which Adwaita no longer draws.
                 "system-file-manager",
                 # htop's and Zutty's, shown as Processing and Command.
                 "htop", "zutty"):
        assert name in names, name
    # PCManFM's own toolbar pictures, which are small coloured bitmaps: the
    # ones it has a button for in Raspberry Pi's layout.
    for name in ("fm-new-symbolic", "fm-icons-symbolic", "fm-details-symbolic"):
        assert name in names, name
    for svg in svgs:
        root_element = ET.parse(svg).getroot()
        assert root_element.tag == "{http://www.w3.org/2000/svg}svg", svg
        if svg.parent.parent.name == "symbolic":
            # GTK gives these the text's colour by their fill: no strokes.
            assert svg.stem.endswith("-symbolic") and root_element.get("viewBox") == "0 0 16 16", svg
            assert "stroke" not in svg.read_text(), svg
        else:
            assert root_element.get("viewBox") == "0 0 64 64", svg


def schema_dir():
    for path in (Path("/usr/share/glib-2.0/schemas"),):
        if (path / "org.gnome.desktop.interface.gschema.xml").exists():
            return path
    return None


def compile_override(tmp_path, override):
    schemas = schema_dir()
    for name in ("org.gnome.desktop.interface.gschema.xml", "org.gnome.desktop.wm.preferences.gschema.xml",
                 "org.gnome.desktop.enums.xml"):
        shutil.copy(schemas / name, tmp_path / name)
    (tmp_path / "10_test.gschema.override").write_text(override)
    return subprocess.run(["glib-compile-schemas", "--strict", "--dry-run", str(tmp_path)],
                          capture_output=True, text=True)


@pytest.mark.skipif(schema_dir() is None or shutil.which("glib-compile-schemas") is None,
                    reason="needs glib-compile-schemas and gsettings-desktop-schemas")
def test_gsettings_defaults_are_valid(tmp_path):
    override = (SYSTEM_THEMES / "mfruitos.gschema.override").read_text()
    result = compile_override(tmp_path, override)
    assert result.returncode == 0, result.stderr
    parsed = ConfigParser()
    parsed.read_string(override)
    interface = parsed["org.gnome.desktop.interface"]
    assert interface["gtk-theme"] == "'mFruit'"
    assert interface["icon-theme"] == "'mFruit'"
    assert interface["font-name"] == "'Inter 11'"
    # --strict does catch a key that does not exist.
    (tmp_path / "bad").mkdir()
    assert compile_override(tmp_path / "bad", "[org.gnome.desktop.interface]\nno-such-key=1\n").returncode != 0


def test_fontconfig_puts_inter_first():
    [conf] = (SYSTEM_THEMES / "fontconfig").glob("*.conf")
    # Before Debian's 60-latin.conf, which would put DejaVu Sans first.
    assert int(conf.name.split("-")[0]) < 60
    alias = ET.parse(conf).getroot().find("alias")
    assert alias.findtext("family") == "sans-serif"
    assert [f.text for f in alias.find("prefer").findall("family")] == ["Inter"]


# Drawn with GTK and Qt ------------------------------------------------------

needs_wayland = pytest.mark.skipif(running_wayland() is None,
                                   reason="needs a Wayland compositor (WAYLAND_DISPLAY)")


def near(a, b, tolerance=8):
    pa = [int(a[i:i + 2], 16) for i in (1, 3, 5)]
    pb = [int(b[i:i + 2], 16) for i in (1, 3, 5)]
    return all(abs(x - y) <= tolerance for x, y in zip(pa, pb))


@pytest.fixture(scope="module")
def share_env(built):
    env = running_wayland()
    env["XDG_DATA_DIRS"] = f"{built}:{env.get('XDG_DATA_DIRS', '/usr/local/share:/usr/share')}"
    return env


@needs_wayland
@pytest.mark.skipif(not have_gtk3(), reason="needs GTK 3 for Python (python3-gi, gir1.2-gtk-3.0)")
@pytest.mark.parametrize("name", SCHEMES)
def test_gtk_widgets_take_the_accent(share_env, tmp_path, name):
    out = Path(OUT) / "gtk" if OUT else tmp_path
    out.mkdir(parents=True, exist_ok=True)
    probe, output = gtk_probe(share_env, out / f"{name}.png", theme=name)
    assert css_errors(output) == [], output
    accent = opaque(TOKENS[SCHEMES[name]]["accent"])
    for part in ("button", "switch", "check", "scale", "row"):
        assert near(probe[part], accent), (part, probe[part], accent)


@needs_wayland
@pytest.mark.skipif(not have_gtk3(), reason="needs GTK 3 for Python (python3-gi, gir1.2-gtk-3.0)")
def test_adwaita_alone_has_no_mfruit_accent(share_env, tmp_path):
    """The probe tells the themes apart."""
    probe, _ = gtk_probe(share_env, tmp_path / "Adwaita.png", theme="Adwaita")
    assert not near(probe["button"], opaque(TOKENS["light"]["accent"]), 40)


def shown(values, name):
    """A colour the probe read, as #rrggbb."""
    return "#%02x%02x%02x" % tuple(round(c * 255) for c in values[name][:3])


@needs_wayland
@pytest.mark.skipif(not have_gtk3(), reason="needs GTK 3 for Python (python3-gi, gir1.2-gtk-3.0)")
@pytest.mark.parametrize("name", SCHEMES)
def test_file_manager_look(share_env, name):
    """The rules for PCManFM find their widgets: a window put together with
    its names and nesting (as gtk_style_context_to_string printed them for
    Raspberry Pi's pcmanfm 1.4.0-1+rpt9) takes the shell's colours, and the
    same widgets in another app's window do not."""
    probe, output = file_manager_probe(share_env, theme=name)
    assert css_errors(output) == [], output
    colours = TOKENS[SCHEMES[name]]
    bar, page, accent = (opaque(colours[key]) for key in ("secondaryBackground", "background", "accent"))
    ours, other = probe["pcmanfm"], probe["other"]
    assert shown(ours, "toolbar") == shown(ours, "menubar") == bar
    assert shown(ours, "sidePane") == shown(ours, "statusbar") == bar
    assert shown(ours, "icons") == page
    # What is chosen shows: a rule for the page must not hide it.
    assert shown(ours, "iconsSelected") == accent
    assert shown(ours, "sidePaneSelected") != bar
    # The toolbar's pictures are in the label's colour, Home's too, which is an
    # orange folder elsewhere; and New Folder, which PCManFM gives none, has one.
    label = opaque(colours["label"])
    assert label in ours["home"] and label not in other["home"], (ours["home"], other["home"])
    assert label in ours["newFolder"] and len(other["newFolder"]) == 1, (ours["newFolder"], other["newFolder"])
    assert ours["frame"] == 0
    assert shown(other, "sidePaneSelected") == accent


def gtk_platform_theme(qml):
    """Qt's GTK platform theme beside this qml tool, or Debian's."""
    for plugin in (Path(qml).resolve().parent.parent / "plugins/platformthemes/libqgtk3.so",
                   Path("/usr/lib/aarch64-linux-gnu/qt6/plugins/platformthemes/libqgtk3.so")):
        if plugin.exists():
            return plugin
    return None


@needs_wayland
@pytest.mark.parametrize("name", SCHEMES)
def test_qt_apps_take_the_accent_from_gtk(share_env, name):
    qml = qml_runtime()
    if qml is None or gtk_platform_theme(qml) is None:
        pytest.skip("needs Qt's qml tool and Qt's GTK platform theme")
    probe, output = palette_probe(qml, dict(share_env, GTK_THEME=name))
    colours = TOKENS[SCHEMES[name]]
    assert probe["highlight"] == opaque(colours["accent"]), output
    assert probe["highlightedText"] == opaque(colours["accentLabel"]), output
