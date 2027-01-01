"""mfruit-store's source: mFruit Store, which installs, updates and removes apps
through PackageKit. The C++ and the QML have their own tests
(applications/mfruit-store/tests/, run by the package build) and the app runs in
labwc, with the real PackageKit, in tests/test_session_dpkg.py; this checks
what holds the pieces together."""

import json
import re
from configparser import ConfigParser
from pathlib import Path

REPO = Path(__file__).resolve().parent.parent
STORE = REPO / "applications" / "mfruit-store"
COMMON = REPO / "desktop" / "common"
PACKAGE = REPO / "packages" / "mfruitos-store"
THEME = REPO / "desktop" / "themes" / "MFruit"
CMAKE = (STORE / "CMakeLists.txt").read_text()
CONTROL = (PACKAGE / "debian" / "control").read_text()


def app_files():
    """The app's own code, not its tests, and what it shares with others."""
    shared = re.findall(r'"\$\{common_dir\}/((?!tests/)[\w/]+\.(?:h|cpp|qml))"', CMAKE)
    return [*(STORE / "src").iterdir(), *(STORE / "qml").glob("*.qml"), *(COMMON / name for name in shared)]


def test_every_file_is_built():
    qml = re.search(r"set\(store_qml\s([^)]*)\)", CMAKE).group(1).split()
    files = [f"qml/{p.name}" for p in (STORE / "qml").glob("*.qml")]
    # The picture of two screens is for Settings and the shell.
    files += [f'"${{common_dir}}/qml/{p.name}"' for p in (COMMON / "qml").glob("*.qml")
              if p.name != "ScreensPicture.qml"]
    assert sorted(qml) == sorted(files)
    assert set(re.findall(r"\bsrc/(\w+\.(?:h|cpp))\b", CMAKE)) == {p.name for p in (STORE / "src").iterdir()}
    for path in app_files():
        assert path.is_file(), path
    # qmllint reads the module's own list of files, and fails on any warning.
    assert '--max-warnings 0 "@${CMAKE_BINARY_DIR}/.rcc/qmllint/mfruitstore.rsp"' in CMAKE


def test_tests_run_in_the_build():
    programs = re.findall(r"add_test\(NAME \w+ COMMAND (tst_\w+)\)", CMAKE)
    assert sorted(programs) == sorted(p.stem for p in (STORE / "tests").glob("tst_*.cpp"))
    assert {p.name for p in (STORE / "tests" / "qml").glob("tst_*.qml")} == {
        "tst_buttons.qml", "tst_list.qml", "tst_layout.qml", "tst_apppage.qml", "tst_updates.qml", "tst_icon.qml",
        "tst_discover.qml"}
    # They have buses, a catalogue and a dpkg file of their own.
    for path in (STORE / "tests").glob("tst_*.cpp"):
        assert "TestCatalogue::isolate();" in path.read_text(), path


def test_nothing_runs_as_root():
    # mFruit Store is an app the person runs: PackageKit does the work, and asks
    # polkit. No sudo or pkexec, no programs started, and no lock touched.
    for path in app_files():
        # What it tells the reader to type in Terminal is only text.
        text = path.read_text().replace("\\u201Csudo dpkg --configure -a\\u201D", "")
        if path.name in ("piappssoftware.h", "piappssoftware.cpp"):
            # The one exception (docs/decisions.md, 2026-12-28): it runs the
            # script of the plugin for Pi-Apps, and nothing else, as the person.
            assert set(re.findall(r"->start\(([^,]+),", text)) <= {"PiApps::script()"}
            text = text.replace("QProcess", "").replace("runs commands as root, for which sudo asks", "")
        if path.name in ("mfruitapps.h", "mfruitapps.cpp", "mfruitappsoftware.h", "mfruitappsoftware.cpp"):
            # The other (docs/decisions.md, 2027-01-01): it runs mfruit-app, and
            # nothing else, as the person, whose own apps these are.
            assert set(re.findall(r"->start\(([^,]+),", text)) <= {"ownProgram", "MFruitApps::program()"}
            text = text.replace("QProcess", "")
        # Only tests have another program in its place.
        assert "MFruitApps::setProgram(" not in text or path.name == "mfruitapps.cpp", path
        for word in ("sudo", "pkexec", "setuid", "QProcess", "system(", "popen", "unlink", "flock", "fcntl"):
            assert word not in text, (path, word)
    assert 'QString ownProgram = u"/usr/bin/mfruit-app"_s;' in (STORE / "src" / "mfruitapps.cpp").read_text()
    assert "/usr/lib/systemd" not in CMAKE and not list((PACKAGE / "debian").glob("*.service"))
    assert not list((PACKAGE / "debian").glob("*inst")) and not list((PACKAGE / "debian").glob("*rm"))


def test_only_signed_packages_and_nothing_cleared_out():
    source = (STORE / "src" / "softwarepackage.cpp").read_text()
    calls = re.findall(r'(?:follow|simulate)\([^;]*?Packages"_s,.*?;', source, re.S)
    assert len(calls) == 5
    for call in calls:
        if "RemovePackages" in call:
            # RemovePackages(flags, ids, allow_deps, autoremove)
            assert re.search(r", false\}[,)]", call), call
        else:
            assert "flagOnlyTrusted" in call, call


def test_says_what_the_prompt_asks_for():
    page = (STORE / "qml" / "AppPage.qml").read_text()
    assert '"Waiting for another update to finish"' in page
    # Manifests and packages are no sandbox: mFruit Store says so.
    assert "Apps are not kept apart from your files." in page


def test_desktop_file_names_the_window():
    desktop = ConfigParser(interpolation=None)
    desktop.optionxform = str
    desktop.read(STORE / "org.mfruitos.Store.desktop")
    entry = desktop["Desktop Entry"]
    assert entry["Type"] == "Application" and entry["Name"] == "mFruit Store"
    assert entry["Exec"] == "mfruit-store"
    main = (STORE / "src" / "main.cpp").read_text()
    assert 'setDesktopFileName(u"org.mfruitos.Store"_s)' in main
    assert entry["Icon"] == "org.mfruitos.Store" and (STORE / "org.mfruitos.Store.svg").exists()
    for line in ('install(FILES org.mfruitos.Store.desktop DESTINATION "${CMAKE_INSTALL_DATADIR}/applications")',
                 'install(FILES org.mfruitos.Store.svg DESTINATION '
                 '"${CMAKE_INSTALL_DATADIR}/icons/hicolor/scalable/apps")',
                 'install(FILES mfruit-store.1 DESTINATION "${CMAKE_INSTALL_MANDIR}/man1")'):
        assert line in CMAKE, line


def test_glyphs_exist():
    glyphs = set(re.findall(r"^        (\w+): \{$", (THEME / "Glyph.qml").read_text(), re.M))
    used = set()
    for path in app_files():
        if path.suffix == ".qml":
            for block in re.findall(r"\bGlyph \{(.*?)\n\s*\}", path.read_text(), re.S):
                used |= set(re.findall(r'^\s*name: "(\w+)"$', block, re.M))
    assert used and used <= glyphs, used - glyphs


def test_version_is_the_packages():
    changelog = (PACKAGE / "debian" / "changelog").read_text()
    version = re.match(r"mfruitos-store \(([^)]+)\) trixie;", changelog).group(1)
    assert re.search(rf"project\(mfruitos-store VERSION {re.escape(version)} ", CMAKE)
    assert 'MFRUITOS_STORE_VERSION="${PROJECT_VERSION}"' in CMAKE


def test_package_builds_the_store_with_cmake():
    source, binary = CONTROL.split("\n\n", 1)
    assert "Architecture: any" in binary and "${shlibs:Depends}" in binary
    for build in ("cmake", "libappstream-dev", "libglib2.0-dev", "qt6-base-dev", "qt6-declarative-dev",
                  "qt6-declarative-dev-tools", "qml6-module-qttest"):
        assert re.search(rf"^\s+{re.escape(build)},?$", source, re.M), build
    rules = (PACKAGE / "debian" / "rules").read_text()
    assert "--buildsystem=cmake --sourcedirectory=mfruit-store" in rules
    assert "-DMFRUITOS_COMMON_DIR=$(CURDIR)/common" in rules and "-DMFRUITOS_QML_IMPORT_PATH=$(CURDIR)" in rules
    assert (PACKAGE / "mfruit-store").resolve() == STORE and (PACKAGE / "MFruit").resolve() == THEME
    assert (PACKAGE / "common").resolve() == COMMON


def test_the_plugin_is_a_package_of_its_own():
    plugin = CONTROL.split("\n\nPackage: mfruitos-store-pi-apps\n")[1]
    assert "mfruitos-store (= ${binary:Version})" in plugin
    for need in ("git", "sudo", "yad"):
        assert re.search(rf"\b{need},$", plugin, re.M), need
    assert (PACKAGE / "debian/mfruitos-store-pi-apps.install").read_text().split() == [
        "usr/libexec/mfruitos-store-pi-apps", "usr/share/mfruitos-store-pi-apps"]
    # Where mFruit Store looks for them.
    for path in ("/usr/libexec/mfruitos-store-pi-apps", "/usr/share/mfruitos-store-pi-apps/hidden"):
        assert f'u"{path}"_s' in (STORE / "src/piapps.cpp").read_text(), path
    assert "libexec" not in (PACKAGE / "debian/mfruitos-store.install").read_text()
    # Nobody gets it unasked, and the store's own package does not name it.
    assert "pi-apps" not in CONTROL.split("\n\nPackage: mfruitos-store-pi-apps\n")[0]
    for control in (REPO / "packages").glob("*/debian/control"):
        assert control.parent.parent == PACKAGE or "mfruitos-store-pi-apps" not in control.read_text(), control
    # Before Install, and in Pi-Apps' own entry, what its scripts may do.
    assert "full control of this computer" in (STORE / "qml/AppPage.qml").read_text()
    assert "full control of this computer" in re.sub(r'"\s+"', "", (STORE / "src/piapps.cpp").read_text())


def test_package_brings_what_the_store_needs():
    depends = re.search(r"^Depends: (.*?)\n(?!\s)", CONTROL, re.M | re.S).group(1)
    names = {need.strip().split(" ")[0] for need in depends.split(",")}
    # PackageKit installs; appstream and apt-config-icons have apt get the
    # catalogue and the icons; mfruitos-core starts an app.
    assert {"packagekit", "appstream", "apt-config-icons", "mfruitos-core", "qt6-wayland", "qt6-svg-plugins"} <= names
    # Its own icon, before Discover's title, is an SVG: its test in the build
    # needs what draws one too.
    source = CONTROL.split("\n\n", 1)[0]
    assert re.search(r"^\s+qt6-svg-plugins <!nocheck>,?$", source, re.M), source
    for package in ("mfruitos-system", "mfruitos-theme"):
        needed = re.search(rf"{package} \(>= ([^)]+)\)", depends).group(1)
        changelog = (REPO / "packages" / package / "debian" / "changelog").read_text()
        assert needed in re.findall(rf"^{package} \(([^)]+)\)", changelog, re.M), (package, needed)


def test_the_rule_the_store_counts_on():
    # mfruitos-system 0.6 has the polkit rule, for the three things mFruit Store
    # and Software Update ask of PackageKit.
    rules = (REPO / "platform" / "system" / "org.mfruitos.packages.rules").read_text()
    for action in ("package-install", "package-remove", "system-update"):
        assert f'"org.freedesktop.packagekit.{action}"' in rules, action


def test_discover_can_be_shown():
    # The apps that Discover shows. Whether the archives have them the session
    # test says, with Debian's own catalogue.
    discover = json.loads((STORE / "discover.json").read_text())
    assert set(discover) == {"cards", "rows"}
    page = (STORE / "qml" / "DiscoverPage.qml").read_text()
    colors = set(re.findall(r"^        (\w+): Theme\.color\.\w+", page, re.M))
    # As many cards as a wide window has beside each other.
    assert len(discover["cards"]) == 3
    for card in discover["cards"]:
        assert set(card) == {"app", "heading", "text", "color"}, card
        assert card["color"] in colors, card
        # They fit the narrowest window.
        assert len(card["heading"]) <= 24 and len(card["text"]) <= 64, card
    categories = set(re.findall(r'\{u"(\w+)"_s, u"[^"]+"_s, \{', (STORE / "src" / "appcatalogue.cpp").read_text()))
    assert len(categories) == 11
    for row in discover["rows"]:
        assert set(row) == {"title", "category", "apps"}, row
        assert row["category"] in categories, row
        # Two lines of four in a wide window.
        assert len(row["apps"]) == len(set(row["apps"])) == 8, row
    apps = [app for row in discover["rows"] for app in row["apps"]] + [card["app"] for card in discover["cards"]]
    assert len(apps) == len(set(apps)), "an app is there twice"
