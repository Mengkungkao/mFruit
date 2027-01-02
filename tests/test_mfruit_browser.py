"""mfruit-browser's source: Browser, the web browser. The C code has its own
tests (applications/mfruit-browser/tests/, run by the package build) and the
app opens a page in labwc in tests/test_session_dpkg.py; this checks what holds
the pieces together."""

import re
from configparser import ConfigParser
from pathlib import Path

REPO = Path(__file__).resolve().parent.parent
APP = REPO / "applications" / "mfruit-browser"
PACKAGE = REPO / "packages" / "mfruitos-browser"
CMAKE = (APP / "CMakeLists.txt").read_text()


def source(name):
    return (APP / "src" / name).read_text()


def test_every_file_is_built():
    built = set(re.findall(r"\bsrc/([\w.-]+\.(?:h|c|css|xml))\b", CMAKE))
    assert built == {p.name for p in (APP / "src").iterdir()}
    tests = set(re.findall(r"\btests/(test-\w+)\.c\b", CMAKE))
    assert tests == {p.stem for p in (APP / "tests").glob("*.c")}


def test_nothing_runs_as_root():
    for path in (APP / "src").glob("*.c"):
        text = path.read_text()
        for word in ("sudo", "pkexec", "setuid", "system(", "popen", "g_spawn"):
            assert word not in text, (path, word)
    assert not [p for p in (PACKAGE / "debian").iterdir() if re.search(r"inst$|rm$|service$", p.name)]


def test_the_accents_are_the_themes():
    """The browser cannot read the MFruit module, which is QML."""
    theme = (REPO / "desktop" / "themes" / "MFruit" / "Theme.qml").read_text()
    rows = re.findall(r'\{"(\w+)", "(#\w{6})", "(#\w{6})", "(#\w{6})", "(#\w{6})"\}', source("look.c"))
    assert len(rows) == 9
    for name, *colours in rows:
        assert name in theme, name
        for colour in colours:
            assert colour in theme.lower(), (name, colour)


def test_the_icons_that_are_used_exist():
    there = set(re.findall(r'^    \{"(\w+)", "M', source("glyph.c"), re.M))
    used = set()
    for path in (APP / "src").glob("*.c"):
        text = path.read_text()
        used |= set(re.findall(r'glyph_(?:button_)?new\("(\w+)"', text))
    used |= set(re.findall(r'^    \{"(\w+)", "[A-Z]\w+", "', source("window.c"), re.M))
    assert len(used) > 8 and used <= there, used - there


def test_every_action_exists():
    window = source("window.c")
    there = set(re.findall(r'\{\.name = "([\w-]+)"', window))
    used = set()
    for path in [*(APP / "src").glob("*.c"), *(APP / "tests").glob("*.c")]:
        used |= set(re.findall(r'"win\.([\w-]+)"', path.read_text()))
    assert len(used) > 10 and used <= there, used - there


def test_only_the_test_turns_the_sandbox_off():
    for path in [*(APP / "src").iterdir(), *(PACKAGE / "debian").glob("*")]:
        if path.is_file():
            assert "DISABLE_SANDBOX" not in path.read_text(), path


def test_desktop_file_names_the_window():
    desktop = ConfigParser(interpolation=None)
    desktop.optionxform = str
    desktop.read(APP / "org.mfruitos.Browser.desktop")
    entry = desktop["Desktop Entry"]
    assert entry["Type"] == "Application" and entry["Name"] == "Browser"
    assert entry["Exec"] == "mfruit-browser %U" and entry["Terminal"] == "false"
    assert {"text/html", "x-scheme-handler/http", "x-scheme-handler/https"} <= set(entry["MimeType"].split(";"))
    assert 'adw_application_new("org.mfruitos.Browser"' in source("main.c")
    assert entry["Icon"] == "org.mfruitos.Browser" and (APP / "org.mfruitos.Browser.svg").exists()


def test_version_is_the_packages():
    changelog = (PACKAGE / "debian" / "changelog").read_text()
    version = re.match(r"mfruitos-browser \(([^)]+)\) trixie;", changelog).group(1)
    assert re.search(rf"project\(mfruitos-browser VERSION {re.escape(version)} ", CMAKE)


def test_package():
    first, binary = (PACKAGE / "debian" / "control").read_text().split("\n\n", 1)
    assert "Architecture: any" in binary and "${shlibs:Depends}" in binary
    for build in ("libwebkitgtk-6.0-dev", "libadwaita-1-dev", "libgtk-4-dev", "libpsl-dev", "weston <!nocheck>"):
        assert build in first, build
    # Most websites' films are H.264.
    assert "gstreamer1.0-libav" in binary
    assert (PACKAGE / "mfruit-browser").resolve() == APP
