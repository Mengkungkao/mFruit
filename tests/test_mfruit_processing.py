"""mfruit-processing's source: Processing, which shows what runs on the
computer and quits an app that hangs. The C++ and the QML have their own tests
(applications/mfruit-processing/tests/, run by the package build) and the app
runs in labwc in tests/test_session_dpkg.py; this checks what holds the pieces
together."""

import re
from configparser import ConfigParser
from pathlib import Path

REPO = Path(__file__).resolve().parent.parent
APP = REPO / "applications" / "mfruit-processing"
COMMON = REPO / "desktop" / "common"
PACKAGE = REPO / "packages" / "mfruitos-processing"
THEME = REPO / "desktop" / "themes" / "MFruit"
CMAKE = (APP / "CMakeLists.txt").read_text()


def app_files():
    """The app's own code, not its tests, and what it shares with others."""
    shared = re.findall(r'"\$\{common_dir\}/((?!tests/)[\w/]+\.(?:h|cpp|qml))"', CMAKE)
    return [*(APP / "src").iterdir(), *(APP / "qml").glob("*.qml"), *(COMMON / name for name in shared)]


def test_every_file_is_built():
    qml = re.search(r"set\(processing_qml\s([^)]*)\)", CMAKE).group(1).split()
    assert sorted(qml) == sorted(f"qml/{p.name}" for p in (APP / "qml").glob("*.qml"))
    assert set(re.findall(r"\bsrc/(\w+\.(?:h|cpp))\b", CMAKE)) == {p.name for p in (APP / "src").iterdir()}
    for path in app_files():
        assert path.is_file(), path
    # qmllint reads the module's own list of files, and fails on any warning.
    assert '--max-warnings 0 "@${CMAKE_BINARY_DIR}/.rcc/qmllint/mfruitprocessing.rsp"' in CMAKE


def test_tests_run_in_the_build():
    programs = re.findall(r"add_test\(NAME \w+ COMMAND (tst_\w+)\)", CMAKE)
    assert sorted(programs) == sorted(p.stem for p in (APP / "tests").glob("tst_*.cpp"))
    # Those that talk on a bus have buses of their own.
    for name in ("tst_activity.cpp", "tst_qml.cpp"):
        assert "TestBus::isolate();" in (APP / "tests" / name).read_text(), name


def test_nothing_runs_as_root():
    # It reads what everyone may read, and has the person's own systemd and the
    # compositor end the person's own apps. No sudo, pkexec or polkit, no
    # program started, and no signal sent by itself.
    for path in app_files():
        # The table of services names polkit's own, to show it.
        text = path.read_text().replace('{"polkit.service", "Permissions", "lock"}', "")
        for word in ("sudo", "pkexec", "polkit", "setuid", "QProcess", "system(", "popen", "::kill("):
            assert word not in text, (path, word)
    assert not list((PACKAGE / "debian").glob("*.service"))
    assert not list((PACKAGE / "debian").glob("*inst")) and not list((PACKAGE / "debian").glob("*rm"))


def test_only_the_persons_systemd_is_told_to_end_something():
    [end] = re.findall(r'u"KillUnit"_s\);.*?asyncCall\(call\)', (APP / "src" / "activity.cpp").read_text(), re.S)
    assert "QDBusConnection::sessionBus().asyncCall(call)" in end, end


def test_the_protocol_is_the_shells():
    protocol = APP / "protocols" / "wlr-foreign-toplevel-management-unstable-v1.xml"
    assert protocol.resolve() == REPO / "desktop" / "shell" / "protocols" / protocol.name


def test_desktop_file_names_the_window():
    desktop = ConfigParser(interpolation=None)
    desktop.optionxform = str
    desktop.read(APP / "org.mfruitos.Processing.desktop")
    entry = desktop["Desktop Entry"]
    assert entry["Type"] == "Application" and entry["Name"] == "Processing"
    assert entry["Exec"] == "mfruit-processing" and entry["Terminal"] == "false"
    # What people from other systems look for.
    assert {"task", "manager", "activity", "monitor", "htop"} <= set(entry["Keywords"].split(";"))
    assert 'setDesktopFileName(u"org.mfruitos.Processing"_s)' in (APP / "src" / "main.cpp").read_text()
    assert entry["Icon"] == "org.mfruitos.Processing" and (APP / "org.mfruitos.Processing.svg").exists()
    for line in ('install(FILES org.mfruitos.Processing.desktop DESTINATION "${CMAKE_INSTALL_DATADIR}/applications")',
                 'install(FILES org.mfruitos.Processing.svg DESTINATION '
                 '"${CMAKE_INSTALL_DATADIR}/icons/hicolor/scalable/apps")',
                 'install(FILES mfruit-processing.1 DESTINATION "${CMAKE_INSTALL_MANDIR}/man1")'):
        assert line in CMAKE, line


def test_glyphs_exist():
    glyphs = set(re.findall(r"^        (\w+): \{$", (THEME / "Glyph.qml").read_text(), re.M))
    used = set(re.findall(r'\bglyph = u"(\w+)"_s', (APP / "src" / "tally.cpp").read_text()))
    # The table of services: unit, name, glyph.
    used |= set(re.findall(r'\{"[^"]+", "[^"]+", "(\w+)"\}', (APP / "src" / "plainnames.cpp").read_text()))
    for path in (APP / "qml").glob("*.qml"):
        used |= set(re.findall(r'^\s*name: "(\w+)"$', path.read_text(), re.M))
    assert len(used) > 8 and used <= glyphs, used - glyphs


def test_version_is_the_packages():
    changelog = (PACKAGE / "debian" / "changelog").read_text()
    version = re.match(r"mfruitos-processing \(([^)]+)\) trixie;", changelog).group(1)
    assert re.search(rf"project\(mfruitos-processing VERSION {re.escape(version)} ", CMAKE)
    assert 'MFRUITOS_PROCESSING_VERSION="${PROJECT_VERSION}"' in CMAKE


def test_package_builds_the_app_with_cmake():
    source, binary = (PACKAGE / "debian" / "control").read_text().split("\n\n", 1)
    assert "Architecture: any" in binary and "${shlibs:Depends}" in binary
    for build in ("cmake", "libglib2.0-dev", "qt6-base-dev", "qt6-declarative-dev", "qt6-declarative-dev-tools",
                  "qt6-wayland-dev", "qt6-wayland-dev-tools", "qml6-module-qttest"):
        assert re.search(rf"^\s+{re.escape(build)},?$", source, re.M), build
    rules = (PACKAGE / "debian" / "rules").read_text()
    assert "--buildsystem=cmake --sourcedirectory=mfruit-processing" in rules
    assert "-DMFRUITOS_COMMON_DIR=$(CURDIR)/common" in rules and "-DMFRUITOS_QML_IMPORT_PATH=$(CURDIR)" in rules
    assert (PACKAGE / "mfruit-processing").resolve() == APP and (PACKAGE / "MFruit").resolve() == THEME
    assert (PACKAGE / "common").resolve() == COMMON


def test_package_brings_what_the_app_needs():
    control = (PACKAGE / "debian" / "control").read_text()
    depends = re.search(r"^Depends: (.*?)\n(?!\s)", control, re.M | re.S).group(1)
    names = {need.strip().split(" ")[0] for need in depends.split(",")}
    # mfruitos-core knows the apps' names and icons.
    assert {"mfruitos-core", "mfruitos-theme", "qt6-wayland", "qt6-svg-plugins"} <= names
    needed = re.search(r"mfruitos-theme \(>= ([^)]+)\)", depends).group(1)
    changelog = (REPO / "packages" / "mfruitos-theme" / "debian" / "changelog").read_text()
    assert needed in re.findall(r"^mfruitos-theme \(([^)]+)\)", changelog, re.M)


def test_it_says_what_it_cannot_know():
    # Memory of the system's services is an estimate, and no app's network use
    # is there: the README and the manual page say so.
    for path in (APP / "README.md", APP / "mfruit-processing.1"):
        text = re.sub(r"\s+", " ", path.read_text())
        assert "estimate" in text, path
        assert "of the whole computer" in text, path
