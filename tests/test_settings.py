"""mfruit-settings' source: the Settings app's list of pages, search and the
detail pages that slide in. The C++ and the QML have their own tests
(desktop/settings/tests/, run by the package build) and the app runs in
labwc in tests/test_session_dpkg.py; this checks what holds the pieces
together."""

import json
import re
from configparser import ConfigParser
from pathlib import Path

REPO = Path(__file__).resolve().parent.parent
SETTINGS = REPO / "desktop" / "settings"
PACKAGE = REPO / "packages" / "mfruitos-settings"
THEME = REPO / "desktop" / "themes" / "MFruit"
CMAKE = (SETTINGS / "CMakeLists.txt").read_text()
PAGES = json.loads((SETTINGS / "pages.json").read_text())


def cmake_list(pattern):
    """The words of the first CMake list that `pattern` (a regex with one
    group) finds."""
    match = re.search(pattern, CMAKE, re.S)
    assert match, pattern
    return match.group(1).split()


def pages():
    return [page for section in PAGES["sections"] for page in section["pages"]]


def test_every_qml_file_is_in_the_module():
    files = sorted(f"qml/{p.name}" for p in (SETTINGS / "qml").glob("*.qml"))
    assert sorted(cmake_list(r"set\(settings_qml\s([^)]*)\)")) == files
    # qmllint reads the module's own list of files, so it lints them all,
    # and fails on any warning.
    assert '--max-warnings 0 "@${CMAKE_BINARY_DIR}/.rcc/qmllint/mfruitsettings.rsp"' in CMAKE


def test_every_source_file_is_built():
    listed = set(re.findall(r"\bsrc/(\w+\.(?:h|cpp))\b", CMAKE))
    assert listed == {p.name for p in (SETTINGS / "src").iterdir()}


def test_the_pages_are_the_ones_milestone_0_3_asks_for():
    # Prompt 06's pages, in its order, in four groups.
    assert [page["id"] for page in pages()] == ["wifi", "bluetooth", "sound", "display", "appearance", "datetime",
                                                "raspberry-pi", "software-update", "about"]
    assert [len(section["pages"]) for section in PAGES["sections"]] == [2, 3, 2, 2]
    items = {page["id"]: [item["id"] for item in page["items"]] for page in pages()}
    assert items["raspberry-pi"] == ["i2c", "spi", "serial", "camera", "ssh", "vnc", "boot"]
    assert {"model", "memory", "version", "kernel", "temperature", "throttling"} <= set(items["about"])
    assert {"timezone"} <= set(items["datetime"]) and {"scale"} <= set(items["display"])
    assert {"output"} <= set(items["sound"]) and {"mode", "accent", "wallpaper"} <= set(items["appearance"])
    for page in pages():
        assert re.fullmatch(r"[a-z0-9]+(-[a-z0-9]+)*", page["id"]), page["id"]
        assert page["title"] and page["summary"] and page["items"], page["id"]
        assert len({item["id"] for item in page["items"]}) == len(page["items"]), page["id"]


def test_pages_use_glyphs_and_hues_that_exist():
    glyphs = set(re.findall(r"^        (\w+): \{$", (THEME / "Glyph.qml").read_text(), re.M))
    used = {page["glyph"] for page in pages()}
    for path in (SETTINGS / "qml").glob("*.qml"):
        for block in re.findall(r"\bGlyph \{(.*?)\n\s*\}", path.read_text(), re.S):
            used |= set(re.findall(r'^\s*name: "(\w+)"$', block, re.M))
    assert {"wifi", "chip", "chevronLeft", "info"} <= used
    assert used <= glyphs, used - glyphs
    # The hues the catalog accepts are the MFruit module's (Colors.qml, red
    # to gray), which the list shows with Theme.color[tint].
    colours = re.findall(r"required property color (\w+)", (THEME / "Colors.qml").read_text())
    hues = colours[colours.index("red"):colours.index("gray") + 1]
    code = (SETTINGS / "src" / "catalog.cpp").read_text()
    tints = re.search(r"const QStringList tints = \{(.*?)\};", code, re.S).group(1)
    assert re.findall(r'u"(\w+)"_s', tints) == hues
    assert {page["tint"] for page in pages()} <= set(hues)


def test_desktop_file_names_the_window():
    desktop = ConfigParser(interpolation=None)
    desktop.optionxform = str
    desktop.read(SETTINGS / "org.mfruitos.Settings.desktop")
    entry = desktop["Desktop Entry"]
    assert entry["Type"] == "Application" and entry["Name"] == "Settings"
    assert entry["Exec"] == "mfruit-settings"
    # The window's app ID is the desktop file's name, so the dock knows the
    # window is Settings'; the icon is installed by the same name.
    main = (SETTINGS / "src" / "main.cpp").read_text()
    assert 'setDesktopFileName(u"org.mfruitos.Settings"_s)' in main
    assert entry["Icon"] == "org.mfruitos.Settings" and (SETTINGS / "org.mfruitos.Settings.svg").exists()
    # The home screen puts it in its Settings folder.
    assert "Settings" in entry["Categories"].split(";")
    home = json.loads((REPO / "desktop" / "shell" / "home.json").read_text())
    assert {"name": "Settings", "categories": ["Settings"]} in home["folders"]
    for line in ('install(FILES org.mfruitos.Settings.desktop DESTINATION "${CMAKE_INSTALL_DATADIR}/applications")',
                 'install(FILES org.mfruitos.Settings.svg DESTINATION '
                 '"${CMAKE_INSTALL_DATADIR}/icons/hicolor/scalable/apps")',
                 'install(FILES mfruit-settings.1 DESTINATION "${CMAKE_INSTALL_MANDIR}/man1")'):
        assert line in CMAKE, line


def test_tests_run_in_the_build():
    assert "add_test(NAME settings COMMAND tst_settings)" in CMAKE
    assert "add_test(NAME qml COMMAND tst_qml)" in CMAKE
    assert "QT_QPA_PLATFORM=offscreen;QT_QUICK_BACKEND=software" in CMAKE
    assert (SETTINGS / "tests" / "qml" / "tst_settings.qml").exists()
    # --list prints what can be opened, and an unknown page is an error.
    assert 'PASS_REGULAR_EXPRESSION "raspberry-pi/i2c\\tI2C"' in CMAKE
    assert "add_test(NAME unknown-page COMMAND mfruit-settings no-such-page)" in CMAKE


def test_nothing_runs_as_root():
    # Settings is an app the person runs: no sudo, pkexec or setuid. The
    # pages will change the system through mfruitos-system, behind polkit.
    for path in [*SETTINGS.rglob("*.cpp"), *SETTINGS.rglob("*.h"), *SETTINGS.rglob("*.qml")]:
        text = path.read_text()
        for word in ("sudo", "pkexec", "setuid", "QProcess"):
            assert word not in text, (path, word)


def test_version_is_the_packages():
    changelog = (PACKAGE / "debian" / "changelog").read_text()
    version = re.match(r"mfruitos-settings \(([^)]+)\)", changelog).group(1)
    assert re.search(rf"project\(mfruitos-settings VERSION {re.escape(version)} ", CMAKE)
    assert 'MFRUITOS_SETTINGS_VERSION="${PROJECT_VERSION}"' in CMAKE


def test_package_builds_settings_with_cmake():
    control = (PACKAGE / "debian" / "control").read_text()
    source, binary = control.split("\n\n", 1)
    assert "Architecture: any" in binary and "${shlibs:Depends}" in binary
    for build in ("cmake", "qt6-base-dev", "qt6-declarative-dev", "qt6-declarative-dev-tools", "qml6-module-qttest",
                  "qml6-module-qtquick-templates", "qml6-module-qtquick-shapes"):
        assert re.search(rf"^\s+{re.escape(build)},?$", source, re.M), build
    rules = (PACKAGE / "debian" / "rules").read_text()
    assert "--buildsystem=cmake --sourcedirectory=settings" in rules
    assert "-DMFRUITOS_QML_IMPORT_PATH=$(CURDIR)" in rules
    assert (PACKAGE / "settings").resolve() == SETTINGS and (PACKAGE / "MFruit").resolve() == THEME
    # The pages need the glyphs mfruitos-theme 0.7 added (chevronLeft, chip
    # and the rest): it depends on that version, or a later one the theme's
    # changelog has; and on Wayland.
    changelog = (REPO / "packages" / "mfruitos-theme" / "debian" / "changelog").read_text()
    versions = re.findall(r"^mfruitos-theme \(([^)]+)\)", changelog, re.M)
    needed = re.search(r"mfruitos-theme \(>= ([^)]+)\)", binary).group(1)
    assert needed in versions and versions.index(needed) <= versions.index("0.7"), needed
    assert re.search(r"^\s+qt6-wayland,?$", binary, re.M)
