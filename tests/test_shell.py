"""mfruit-shell's source: the status bar and the dock. The C++ has its own
test (desktop/shell/tests/tst_apps.cpp, run by the package build) and the
whole shell runs in labwc in tests/test_session_dpkg.py; this checks what
holds the pieces together."""

import re
import xml.etree.ElementTree as ET
from configparser import ConfigParser
from pathlib import Path

REPO = Path(__file__).resolve().parent.parent
SHELL = REPO / "desktop" / "shell"
PACKAGE = REPO / "packages" / "mfruitos-shell"
GLYPH = REPO / "desktop" / "themes" / "MFruit" / "Glyph.qml"
PROTOCOL = SHELL / "protocols" / "wlr-foreign-toplevel-management-unstable-v1.xml"
CMAKE = (SHELL / "CMakeLists.txt").read_text()


def cmake_list(pattern):
    """The words of the first CMake list that `pattern` (a regex with one
    group) finds."""
    match = re.search(pattern, CMAKE, re.S)
    assert match, pattern
    return match.group(1).split()


def test_every_qml_file_is_installed_and_linted():
    files = sorted(p.name for p in SHELL.glob("*.qml"))
    assert sorted(cmake_list(r"set\(shell_qml ([^)]*)\)")) == files
    # Strict lint for all but ShellWindow.qml, which has its own test.
    linted = cmake_list(r"foreach\(file ([^)]*)\)")
    assert sorted(linted + ["ShellWindow.qml"]) == files
    assert "add_test(NAME qmllint-ShellWindow.qml" in CMAKE


def test_every_source_file_is_built():
    listed = set(re.findall(r"\bsrc/(\w+\.(?:h|cpp))\b", CMAKE))
    assert listed == {p.name for p in (SHELL / "src").iterdir()}


def test_the_protocol_is_the_one_the_code_binds():
    root = ET.parse(PROTOCOL).getroot()
    assert root.get("name") == "wlr_foreign_toplevel_management_unstable_v1"
    versions = {i.get("name"): int(i.get("version")) for i in root.iter("interface")}
    assert versions == {"zwlr_foreign_toplevel_manager_v1": 3, "zwlr_foreign_toplevel_handle_v1": 3}
    assert "QWaylandClientExtensionTemplate<ToplevelManager>(3)" in (SHELL / "src" / "windows.cpp").read_text()
    # It is not ours: debian/copyright gives its own licence.
    copyright = (PACKAGE / "debian" / "copyright").read_text()
    assert f"Files: shell/protocols/{PROTOCOL.name}\nCopyright: 2018 Ilia Bozhinov\nLicense: HPND-sell-variant" \
        in copyright
    assert "\nLicense: HPND-sell-variant\n Permission to use, copy, modify, distribute, and sell" in copyright


def test_shell_conf_pins_what_the_code_pins_without_it():
    config = ConfigParser()
    config.read(SHELL / "shell.conf")
    pinned = [app.strip() for app in config["Dock"]["pinned"].split(",")]
    code = (SHELL / "src" / "dockapps.cpp").read_text()
    body = code.split("DockApps::defaultPinned()", 1)[1].split("\n}", 1)[0]
    assert re.findall(r'u"([^"]+\.desktop)"_s', body) == pinned
    # Raspberry Pi OS's file manager, browsers, terminal and editors.
    assert {"pcmanfm.desktop", "chromium.desktop", "lxterminal.desktop", "org.thonny.Thonny.desktop"} <= set(pinned)


def test_status_bar_and_dock_use_glyphs_that_exist():
    names = set(re.findall(r"^        (\w+): \{$", GLYPH.read_text(), re.M))
    used = set()
    for qml in ("StatusBar.qml", "Dock.qml"):
        for line in re.findall(r"^\s*name: (.+)$", (SHELL / qml).read_text(), re.M):
            used |= set(re.findall(r'"(\w+)"', line))
    assert used, "no glyphs found"
    assert used <= names, used - names


def test_status_sources_poll_nothing():
    # Each follows signals (D-Bus), events (the sound server) or the
    # kernel's notifications (the low-voltage alarm): no timers.
    for name in ("network", "bluetooth", "power", "volume"):
        code = (SHELL / "src" / f"{name}.cpp").read_text() + (SHELL / "src" / f"{name}.h").read_text()
        for word in ("QTimer", "startTimer", "sleep(", "QElapsedTimer"):
            assert word not in code, (name, word)
    assert "Timer" not in (SHELL / "StatusBar.qml").read_text()
    # The clock wakes once a minute, at the minute.
    main = (SHELL / "Main.qml").read_text()
    assert main.count("Timer {") == 1 and "(60 - shell.now.getSeconds()) * 1000" in main


def test_shell_surfaces_are_layer_surfaces():
    for qml, scope, layer in (("Background.qml", "mfruit-shell-background", "BackgroundLayer"),
                              ("StatusBar.qml", "mfruit-shell-status-bar", "TopLayer"),
                              ("Dock.qml", "mfruit-shell-dock", "TopLayer")):
        text = (SHELL / qml).read_text()
        assert text.split("{", 1)[0].rstrip().endswith("ShellWindow"), qml
        assert f'scope: "{scope}"' in text and f"layer: ShellWindow.{layer}" in text, qml
    # The status bar and the dock keep maximised apps clear of them.
    assert "exclusiveZone: height" in (SHELL / "StatusBar.qml").read_text()
    assert "exclusiveZone: dockHeight" in (SHELL / "Dock.qml").read_text()


def test_apps_get_the_sessions_qt_settings_back():
    # The launcher sets QT_QPA_PLATFORM and drops QT_QPA_PLATFORMTHEME for
    # the shell, after keeping the session's values for the apps it starts.
    # Apps::appEnvironment puts them back (tst_apps checks how).
    launcher = (SHELL / "mfruit-shell").read_text()
    for name in ("QT_QPA_PLATFORM", "QT_QPA_PLATFORMTHEME"):
        keep = f'export MFRUIT_SESSION_{name}="${{{name}-}}"'
        assert keep in launcher, keep
    assert launcher.index("MFRUIT_SESSION_QT_QPA_PLATFORMTHEME") < launcher.index("unset QT_QPA_PLATFORMTHEME")
    code = (SHELL / "src" / "apps.cpp").read_text()
    assert 'u"MFRUIT_SESSION_"_s + name' in code
    assert '{u"QT_QPA_PLATFORM"_s, u"QT_QPA_PLATFORMTHEME"_s}' in code


def test_apps_start_in_scopes_of_their_own():
    # So they live on when the shell is restarted, and systemd can tell them
    # apart.
    code = (SHELL / "src" / "apps.cpp").read_text()
    for part in ('u"--user"_s', 'u"--scope"_s', 'u"--slice=app.slice"_s', 'u"--unit=app-mfruit-'):
        assert part in code, part


def test_package_builds_the_shell_with_cmake():
    control = (PACKAGE / "debian" / "control").read_text()
    assert "Architecture: any" in control and "${shlibs:Depends}" in control
    for build in ("cmake", "libpulse-dev", "qt6-base-dev", "qt6-declarative-dev", "qt6-wayland-dev",
                  "qt6-wayland-dev-tools", "qml6-module-org-kde-layershell"):
        assert re.search(rf"^\s+{re.escape(build)},?$", control.split("\n\n", 1)[0], re.M), build
    rules = (PACKAGE / "debian" / "rules").read_text()
    assert "--buildsystem=cmake --sourcedirectory=shell" in rules
    assert not (PACKAGE / "Makefile").exists()
    # The shell's QML needs the MFruit glyphs this version of the theme adds.
    changelog = (REPO / "packages" / "mfruitos-theme" / "debian" / "changelog").read_text()
    theme = re.match(r"mfruitos-theme \(([^)]+)\)", changelog).group(1)
    assert f"mfruitos-theme (>= {theme})" in control
