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
COMMON = REPO / "desktop" / "common"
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
    """Every page, one inside another right after it."""
    top = [page for section in PAGES["sections"] for page in section["pages"]]
    return [page for first in top for page in (first, *first.get("pages", []))]


def test_every_qml_file_is_in_the_module():
    files = [f"qml/{p.name}" for p in (SETTINGS / "qml").glob("*.qml")]
    # What Settings and mFruit Store share.
    files += [f'"${{common_dir}}/qml/{p.name}"' for p in (COMMON / "qml").glob("*.qml")]
    # And what it takes from the login screen, for choosing a passcode and
    # the person's picture.
    files += [f'"${{common_dir}}/qml/login/{name}.qml"' for name in ("PasscodePane", "PasswordField", "WaitPane",
                                                                      "LinkButton", "Avatar")]
    assert sorted(cmake_list(r"set\(settings_qml\s([^)]*)\)")) == sorted(files)
    # qmllint reads the module's own list of files, so it lints them all,
    # and fails on any warning.
    assert '--max-warnings 0 "@${CMAKE_BINARY_DIR}/.rcc/qmllint/mfruitsettings.rsp"' in CMAKE


def test_every_source_file_is_built():
    listed = set(re.findall(r"\bsrc/(\w+\.(?:h|cpp))\b", CMAKE))
    assert listed == {p.name for p in (SETTINGS / "src").iterdir()}


def test_the_pages_are_the_ones_milestone_0_3_asks_for():
    # Prompt 06's pages, and Storage. Four of them are inside General, so
    # that the list stays short: ten rows, in three groups.
    assert [[page["id"] for page in section["pages"]] for section in PAGES["sections"]] == [
        ["wifi", "bluetooth"], ["general", "accessibility", "appearance", "desktop-dock", "display", "keyboard", "lock-screen", "notifications", "sound", "users"],
        ["raspberry-pi"]]
    # The account at the top of the list opens it.
    assert [page["id"] for page in pages() if page.get("hidden")] == ["users"]
    inside = {page["id"]: [inner["id"] for inner in page["pages"]] for page in pages() if "pages" in page}
    assert inside == {"general": ["about", "software-update", "storage", "startup-apps", "default-apps", "datetime"]}
    assert len({page["id"] for page in pages()}) == len(pages()) == 19
    items = {page["id"]: [item["id"] for item in page.get("items", [])] for page in pages()}
    assert items["storage"] == ["used", "apps", "files", "packages", "bin", "drives"]
    assert items["raspberry-pi"] == ["i2c", "spi", "serial", "camera", "ssh", "vnc", "boot", "autologin"]
    assert items["software-update"] == ["check"]
    assert {"model", "memory", "version", "kernel", "temperature", "throttling"} <= set(items["about"])
    assert {"timezone"} <= set(items["datetime"]) and {"scale"} <= set(items["display"])
    assert {"output"} <= set(items["sound"]) and {"mode", "accent", "wallpaper"} <= set(items["appearance"])
    for page in pages():
        assert re.fullmatch(r"[a-z0-9]+(-[a-z0-9]+)*", page["id"]), page["id"]
        # General has pages; the others have settings.
        assert page["title"] and page["summary"] and bool(items[page["id"]]) != ("pages" in page), page["id"]
        assert len(set(items[page["id"]])) == len(items[page["id"]]), page["id"]


def test_pages_use_glyphs_and_hues_that_exist():
    glyphs = set(re.findall(r"^        (\w+): \{$", (THEME / "Glyph.qml").read_text(), re.M))
    used = {page["glyph"] for page in pages()}
    for path in (*(SETTINGS / "qml").glob("*.qml"), *(COMMON / "qml").glob("*.qml")):
        for block in re.findall(r"\bGlyph \{(.*?)\n\s*\}", path.read_text(), re.S):
            used |= set(re.findall(r'^\s*name: "(\w+)"$', block, re.M))
    assert {"wifi", "chip", "chevronLeft", "info", "lock", "checkmark"} <= used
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
    for name, program in (("settings", "tst_settings"), ("window", "tst_window"), ("onewindow", "tst_onewindow"),
                          ("wifilogic", "tst_wifilogic"), ("wifi", "tst_wifi"),
                          ("bluetoothlogic", "tst_bluetoothlogic"), ("bluetooth", "tst_bluetooth"),
                          ("soundlogic", "tst_soundlogic"), ("sound", "tst_sound"),
                          ("displaylogic", "tst_displaylogic"), ("display", "tst_display"),
                          ("appearance", "tst_appearance"), ("accessibility", "tst_accessibility"), ("clock", "tst_clock"), ("datetime", "tst_datetime"),
                          ("inputs", "tst_inputs"), ("notificationchoices", "tst_notificationchoices"),
                          ("notificationapps", "tst_notificationapps"), ("startupapps", "tst_startupapps"), ("defaultapps", "tst_defaultapps"), ("deskchoices", "tst_deskchoices"),
                          ("deskshell", "tst_deskshell"), ("system", "tst_system"), ("storagelogic", "tst_storagelogic"),
                          ("storage", "tst_storage"), ("qml", "tst_qml")):
        assert f"add_test(NAME {name} COMMAND {program})" in CMAKE, name
        assert (SETTINGS / "tests" / f"{program}.cpp").exists(), program
    assert "QT_QPA_PLATFORM=offscreen;QT_QUICK_BACKEND=software" in CMAKE
    for name in ("settings", "wifi", "bluetooth", "sound", "display", "appearance", "accessibility", "datetime", "raspberrypi",
                 "storage", "keyboard", "notifications", "desktopdock", "users", "startupapps", "defaultapps"):
        assert (SETTINGS / "tests" / "qml" / f"tst_{name}.qml").exists(), name
    # --list prints what can be opened, and an unknown page is an error.
    assert 'PASS_REGULAR_EXPRESSION "raspberry-pi/i2c\\tI2C"' in CMAKE
    assert "add_test(NAME unknown-page COMMAND mfruit-settings no-such-page)" in CMAKE


def app_files():
    """The app's own code, not its tests (which start stand-in services), and
    what it shares with mFruit Store."""
    return [*(SETTINGS / "src").iterdir(), *(SETTINGS / "qml").glob("*.qml"), *(COMMON / "qml").glob("*.qml"),
            *COMMON.glob("package*"), *COMMON.glob("onewindow.*")]


def test_nothing_runs_as_root():
    # Settings is an app the person runs: no sudo, pkexec or setuid, and no
    # programs started but two. The pages change the system through D-Bus
    # services that ask polkit: NetworkManager, and mfruitos-system for the
    # rest.
    for path in app_files():
        # What it tells the reader to type in Terminal is only text.
        text = path.read_text().replace("\\u201Csudo dpkg --configure -a\\u201D", "")
        if path == SETTINGS / "src" / "storage.cpp":
            # Storage asks dpkg-query how large the apps are; it only reads.
            programs = re.findall(r"outputOf\(([^,]+),", text)
            assert programs == ["const QString &program", "places.dpkgQuery", "places.dpkgQuery"], programs
            assert text.count('u"dpkg-query"_s') == 1
            text = text.replace("QProcess", "")
        elif path.stem == "passwordchange":
            # The person's own password is changed by passwd, which asks for
            # the old one itself. Nothing else is started, with no arguments
            # and the passwords on its input.
            if path.suffix == ".cpp":
                assert re.findall(r"^QString PasswordChange::program = (.*);$", text, re.M) == ['u"/usr/bin/passwd"_s']
                assert re.findall(r"\.start\((.*)\);", text) == ["program, QStringList()"]
            text = text.replace("QProcess", "")
        for word in ("sudo", "pkexec", "setuid", "QProcess", "nmcli", "wpctl", "pactl", "wlr-randr", "system(",
                     "popen"):
            assert word not in text, (path, word)


def test_wifi_goes_through_networkmanager_and_mfruitos_system():
    wifi = (SETTINGS / "src" / "wifi.cpp").read_text()
    assert 'u"org.freedesktop.NetworkManager"_s' in wifi
    for method in ("AddAndActivateConnection", "ActivateConnection", "RequestScan", "Delete"):
        assert f'u"{method}"_s' in wifi, method
    # NetworkManager and mfruitos-system may ask polkit for an
    # administrator's password, so Settings lets them.
    system = (SETTINGS / "src" / "systemsettings.cpp").read_text()
    for code in (wifi, system):
        assert "setInteractiveAuthorizationAllowed(true)" in code
    assert 'u"org.mfruitos.System1"_s' in system
    # The Wi-Fi country is mfruitos-system's wifiCountry, which it sets with
    # raspi-config; the page asks for it by that name.
    page = (SETTINGS / "qml" / "WifiPage.qml").read_text()
    assert 'system.set("wifiCountry", code)' in page
    settings = (REPO / "platform" / "system" / "src" / "settings.c").read_text()
    assert '{ "wifiCountry",' in settings
    # The countries are the tz database's, as raspi-config lists them.
    assert '"/usr/share/zoneinfo/iso3166.tab"' in (SETTINGS / "src" / "countries.cpp").read_text()
    # What search can open on the page is there to be lit up.
    wifi_page = next(page for page in pages() if page["id"] == "wifi")
    page_text = (SETTINGS / "qml" / "WifiPage.qml").read_text()
    for item in wifi_page["items"]:
        assert f'objectName: "item-{item["id"]}"' in page_text, item["id"]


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
    assert (PACKAGE / "common").resolve() == REPO / "desktop" / "common"
    # The Storage page needs what mfruitos-theme 0.14 added (its glyphs): it
    # depends on that version, or a later one the theme's changelog has;
    # and on Wayland, the tz database's countries and what reads the
    # wallpapers.
    changelog = (REPO / "packages" / "mfruitos-theme" / "debian" / "changelog").read_text()
    versions = re.findall(r"^mfruitos-theme \(([^)]+)\)", changelog, re.M)
    needed = re.search(r"mfruitos-theme \(>= ([^)]+)\)", binary).group(1)
    assert needed in versions and versions.index(needed) <= versions.index("0.14"), needed
    for need in ("qt6-wayland", "tzdata", "qt6-svg-plugins"):
        assert re.search(rf"^\s+{need},?$", binary, re.M), need
    # Wi-Fi needs NetworkManager and the country mfruitos-system, Bluetooth
    # BlueZ, the sound PipeWire's server for libpulse; without them the
    # pages say what is missing. The screens are put back at login by
    # mfruitos-session's mfruitos-displays.service.
    recommends = re.search(r"^Recommends: (.*?)\n(?!\s)", binary, re.M | re.S).group(1)
    assert {"bluez", "network-manager", "pipewire-pulse"} <= {d.strip() for d in recommends.split(",")}
    session = re.search(r"mfruitos-session \(>= ([^)]+)\)", recommends).group(1)
    changelog = (REPO / "packages" / "mfruitos-session" / "debian" / "changelog").read_text()
    versions = re.findall(r"^mfruitos-session \(([^)]+)\)", changelog, re.M)
    # Its 0.11 leaves Settings a window.
    assert session in versions and versions.index(session) <= versions.index("0.11"), session
    # The shell asks for the password, turns the screen off, applies the look, writes the time as chosen, brings the
    # window forward, follows the main screen has labwc follow the mouse
    # and the keyboard, goes by what was chosen for notifications and, from
    # 0.56, for the dock, the home screen and the windows; from 0.65 it opens
    # the startup apps,
    # mfruitos-desktop-theme 0.6 has the wallpapers and the themes for every
    # accent, and mfruitos-system 0.10 the clock, how the Pi starts, the
    # firmware, who may install updates, and clearing the downloaded packages;
    # its 0.22 sets the passcode with the password.
    # mfruitos-core opens mFruit Store and the file manager for the Storage
    # page, and UDisks has the USB drives.
    assert {"mfruitos-core", "udisks2"} <= {d.strip() for d in recommends.split(",")}
    for package, version in (("mfruitos-shell", "0.69"), ("mfruitos-desktop-theme", "0.8"),
                             ("mfruitos-system", "0.22")):
        assert f"{package} (>= {version})" in recommends, package
        changelog = (REPO / "packages" / package / "debian" / "changelog").read_text()
        assert f"{package} ({version})" in changelog, package
    # The D-Bus, sound and screen tests run in the build, against stand-ins,
    # and what is kept of the screens against the real kanshi.
    for build in ("dbus-daemon <!nocheck>", "python3-dbusmock <!nocheck>", "tzdata <!nocheck>", "libpulse-dev",
                  "pkgconf", "pulseaudio <!nocheck>", "pulseaudio-utils <!nocheck>", "libwayland-dev",
                  "kanshi <!nocheck>", "libglib2.0-dev", "qt6-svg-plugins <!nocheck>",
                  "qt6-base-private-dev", "qt6-wayland-dev", "qt6-wayland-private-dev"):
        assert re.search(rf"^\s+{re.escape(build)},?$", source, re.M), build


def test_bluetooth_goes_through_bluez():
    code = (SETTINGS / "src" / "bluetooth.cpp").read_text()
    assert 'u"org.bluez"_s' in code
    for method in ("RegisterAgent", "UnregisterAgent", "StartDiscovery", "StopDiscovery", "Pair", "CancelPairing",
                   "Connect", "Disconnect", "RemoveDevice"):
        assert f'u"{method}"_s' in code, method
    # The agent is for the devices paired here, not everyone's.
    assert "RequestDefaultAgent" not in code
    # Every method BlueZ may call on it is there.
    agent = (SETTINGS / "src" / "bluetoothagent.h").read_text()
    assert 'Q_CLASSINFO("D-Bus Interface", "org.bluez.Agent1")' in agent
    for method in ("Release", "RequestPinCode", "DisplayPinCode", "RequestPasskey", "DisplayPasskey",
                   "RequestConfirmation", "RequestAuthorization", "AuthorizeService", "Cancel"):
        assert re.search(rf"Q_SCRIPTABLE \w+ {method}\(", agent), method
    # A code is for the screen, never for the log.
    for name in ("bluetooth.cpp", "bluetoothagent.cpp"):
        for line in (SETTINGS / "src" / name).read_text().splitlines():
            if "lcSettings" in line or "<<" in line:
                assert not re.search(r"\b(code|pin|pincode|passkey)\b", line), line
    # What search can open on the page is there to be lit up.
    page = next(page for page in pages() if page["id"] == "bluetooth")
    page_text = (SETTINGS / "qml" / "BluetoothPage.qml").read_text()
    for item in page["items"]:
        assert f'objectName: "item-{item["id"]}"' in page_text, item["id"]


def test_bluetooth_unblocks_the_radio_as_the_shell_does():
    # One piece of code in two programs, which share no library: a fix to
    # one must reach the other.
    for name in ("rfkill.h", "rfkill.cpp"):
        assert (SETTINGS / "src" / name).read_text() == (REPO / "desktop" / "shell" / "src" / name).read_text(), name


def test_sound_goes_through_the_sound_server():
    # libpulse, in one piece of code with the shell: the two offer the same
    # outputs and microphones, under the same names.
    code = (COMMON / "soundserver.cpp").read_text()
    for cmake in (CMAKE, (REPO / "desktop" / "shell" / "CMakeLists.txt").read_text()):
        for name in ("soundserver", "soundlogic"):
            assert f'"${{common_dir}}/{name}.cpp"' in cmake, name
    assert "#include <pulse/pulseaudio.h>" in code
    # Waits for the session's sound server and never starts one.
    assert "PA_CONTEXT_NOFAIL | PA_CONTEXT_NOAUTOSPAWN" in code
    assert "pa_context_subscribe" in code
    for call in ("set_default_sink", "set_default_source", "set_sink_volume_by_name", "set_sink_mute_by_name",
                 "set_source_volume_by_name", "set_source_mute_by_name"):
        assert f"pa_context_{call}(" in code, call
    # The tests must not reach the sound of the computer they run on: they
    # point libpulse nowhere before the application is made.
    helper = (COMMON / "tests" / "mocksound.cpp").read_text()
    assert 'qputenv("PULSE_SERVER", "unix:/nonexistent/mfruit-tests")' in helper
    for name in ("tst_sound.cpp", "tst_qml.cpp"):
        assert "MockSound::isolate();" in (SETTINGS / "tests" / name).read_text(), name
    # What search can open on the page is there to be lit up.
    page = next(page for page in pages() if page["id"] == "sound")
    page_text = (SETTINGS / "qml" / "SoundPage.qml").read_text()
    for item in page["items"]:
        assert f'objectName: "item-{item["id"]}"' in page_text, item["id"]


def test_display_goes_through_the_compositor():
    # labwc's own protocol, as wlr-randr and kanshi use it: never xrandr,
    # and no program started.
    protocol = COMMON / "protocols" / "wlr-output-management-unstable-v1.xml"
    assert '<protocol name="wlr_output_management_unstable_v1">' in protocol.read_text()
    build = (COMMON / "outputprotocol.cmake").read_text()
    assert "set(protocol wlr-output-management-unstable-v1)" in build and "/protocols/${protocol}.xml" in build
    assert 'include("${common_dir}/outputprotocol.cmake")' in CMAKE
    code = (COMMON / "displayserver.cpp").read_text()
    for call in ("create_configuration", "enable_head", "disable_head", "apply"):
        assert f"_{call}(" in code, call
    # A change that can leave a screen unreadable goes back by itself: the
    # design's 20 seconds.
    header = (COMMON / "displayserver.h").read_text()
    assert re.search(r"\bm_secondsToAnswer = 20;", header)
    # What is kept is a file of Settings' own, which mfruitos-session's
    # service gives to kanshi; a person's ~/.config/kanshi is left alone.
    unit = (REPO / "desktop" / "session" / "systemd" / "mfruitos-displays.service").read_text()
    assert "ExecStart=/usr/bin/kanshi --config %E/mfruitos/displays.conf" in unit
    assert "mfruitos-displays.service" in code and "/mfruitos/displays.conf" in code
    assert "kanshi/config" not in code
    # The protocol's file is another project's: its notice goes along.
    notice = "Copyright © 2019 Purism SPC"
    assert notice in protocol.read_text()
    copyright_file = (PACKAGE / "debian" / "copyright").read_text()
    assert "Files: common/protocols/wlr-output-management-unstable-v1.xml" in copyright_file
    assert "Copyright: 2019 Purism SPC" in copyright_file and "License: HPND-sell-variant" in copyright_file
    # The tests must not reach the screens of the computer they run on.
    helper = (COMMON / "tests" / "mockscreens.cpp").read_text()
    assert 'qputenv("WAYLAND_DISPLAY"' in helper and 'qputenv("XDG_CONFIG_HOME"' in helper
    for name in ("tst_display.cpp", "tst_qml.cpp"):
        assert "MockScreens::isolate();" in (SETTINGS / "tests" / name).read_text(), name
    # What search can open on the page is there to be lit up.
    page = next(page for page in pages() if page["id"] == "display")
    page_text = (SETTINGS / "qml" / "DisplayPage.qml").read_text()
    for item in page["items"]:
        assert f'objectName: "item-{item["id"]}"' in page_text, item["id"]


def test_appearance_goes_through_gnomes_settings():
    # One piece of code for the shell and Settings: they read and write the
    # same keys, and Settings only writes what the person chooses. The
    # themes are the shell's to apply.
    look = (REPO / "desktop" / "common" / "desktoplook.cpp").read_text()
    for key in ("color-scheme", "accent-color", "picture-uri", "picture-uri-dark"):
        assert f'"{key}"' in look, key
    for cmake in (CMAKE, (REPO / "desktop" / "shell" / "CMakeLists.txt").read_text()):
        assert '"${common_dir}/desktoplook.cpp"' in cmake
    code = (SETTINGS / "src" / "appearancesettings.cpp").read_text()
    for path in app_files():
        for word in ("setGtkTheme", "gtk-theme"):
            assert word not in path.read_text(), (path, word)
    # The wallpapers are where mfruitos-desktop-theme puts them.
    assert 'u"backgrounds/mfruitos"_s' in code
    makefile = (REPO / "packages" / "mfruitos-desktop-theme" / "Makefile").read_text()
    assert "/backgrounds/mfruitos" in makefile
    # No window of the desktop's own to choose a file in: it does not fit a
    # small screen. The sheet for it is loaded only when it is opened.
    assert not [path.name for path in (SETTINGS / "qml").glob("*.qml") if "import QtQuick.Dialogs" in path.read_text()]
    page_text = (SETTINGS / "qml" / "AppearancePage.qml").read_text()
    assert 'Qt.createComponent("MFruit.Settings", "PictureChooser")' in page_text
    # The tests must not reach the settings of whoever runs them.
    helper = (SETTINGS / "tests" / "mocklook.cpp").read_text()
    assert 'qputenv("GSETTINGS_BACKEND", "memory")' in helper and 'qputenv("XDG_DATA_HOME"' in helper
    for name in ("tst_appearance.cpp", "tst_qml.cpp"):
        assert "MockLook::isolate(" in (SETTINGS / "tests" / name).read_text(), name
    # What search can open on the page is there to be lit up.
    page = next(page for page in pages() if page["id"] == "appearance")
    for item in page["items"]:
        assert f'objectName: "item-{item["id"]}"' in page_text, item["id"]


def test_date_and_time_go_through_the_system_service():
    # The time zone and the clock are the computer's: mfruitos-system changes
    # them, and polkit decides. 12 or 24 hours is GNOME's setting, in one
    # piece of code for the shell and Settings.
    page_text = (SETTINGS / "qml" / "DateTimePage.qml").read_text()
    for call in ('system.set("timezone"', 'system.set("networkTime"', "system.setTime("):
        assert call in page_text, call
    system = (SETTINGS / "src" / "systemsettings.cpp").read_text()
    interface = (REPO / "platform" / "dbus" / "org.mfruitos.System1.Settings.xml").read_text()
    assert 'u"SetTime"_s' in system and '<method name="SetTime">' in interface
    for path in app_files():
        assert "org.freedesktop.timedate1" not in path.read_text(), path
    clock = (REPO / "desktop" / "common" / "wallclock.cpp").read_text()
    assert '"clock-format"' in clock
    for cmake in (CMAKE, (REPO / "desktop" / "shell" / "CMakeLists.txt").read_text()):
        assert '"${common_dir}/wallclock.cpp"' in cmake
    # What search can open on the page is there to be lit up.
    page = next(page for page in pages() if page["id"] == "datetime")
    for item in page["items"]:
        assert f'objectName: "item-{item["id"]}"' in page_text, item["id"]


def test_the_raspberry_pi_page_goes_through_the_system_service():
    # raspi-config runs as root, so mfruitos-system runs it, and polkit
    # decides. Every setting the page changes is one of the service's.
    page_text = (SETTINGS / "qml" / "RaspberryPiPage.qml").read_text()
    interface = (REPO / "platform" / "dbus" / "org.mfruitos.System1.Settings.xml").read_text()
    names = set(re.findall(r'setting: "(\w+)"', page_text)) | set(re.findall(r'(?:page\.choose\(\w+, |page\.change\()"(\w+)"',
                                                                              page_text))
    assert names == {"i2c", "spi", "serial", "camera", "ssh", "vnc", "bootTo", "autologin"}
    for name in names:
        assert re.search(rf"^    {name} +[bs] ", interface, re.M), name
    # An interface waits for a restart, which the page offers.
    assert "restartSystem: systemSettings" in page_text
    system = (SETTINGS / "src" / "systemsettings.cpp").read_text()
    power = (REPO / "platform" / "dbus" / "org.mfruitos.System1.Power.xml").read_text()
    assert 'u"Reboot"_s' in system and '<method name="Reboot">' in power
    assert 'u"RestartNeeded"_s' in system and '<property name="RestartNeeded"' in power
    # What search can open on the page is there to be lit up.
    page = next(page for page in pages() if page["id"] == "raspberry-pi")
    for item in page["items"]:
        assert f'objectName: "item-{item["id"]}"' in page_text, item["id"]


def test_enter_does_what_a_tap_does():
    # Qt presses a button with Space only. A row that opens or does something
    # says that Enter does it too; a switch keeps to Space.
    for path in sorted((SETTINGS / "qml").glob("*.qml")):
        text = path.read_text()
        for row in re.finditer(r"^( *)(?:\w+: )?\w*Row \{\n", text, re.M):
            indent = row.group(1)
            block = text[row.end():text.index(f"\n{indent}}}", row.end() - 1)]
            # Its own lines, without those of the items in it.
            own = re.sub(rf"^{indent} {{5,}}.*$", "", block, flags=re.M)
            if "onClicked:" in own:
                line = text.count("\n", 0, row.start()) + 1
                assert "Keys.onReturnPressed:" in own, f"{path.name}:{line}"


def test_about_reads_files_and_asks_the_system_service():
    # The firmware is asked by mfruitos-system, with Raspberry Pi's vcgencmd;
    # the rest is in the kernel's files, for any computer.
    page_text = (SETTINGS / "qml" / "AboutPage.qml").read_text()
    page = next(page for page in pages() if page["id"] == "about")
    assert [item["id"] for item in page["items"]] == ["name", "model", "memory", "version", "kernel", "temperature",
                                                      "throttling"]
    for item in page["items"]:
        assert f'objectName: "item-{item["id"]}"' in page_text, item["id"]
    sources = "".join(path.read_text() for path in (SETTINGS / "src").glob("computer*"))
    for path in ("proc/device-tree/model", "proc/meminfo", "etc/os-release", "sys/class/thermal"):
        assert path in sources, path
    assert "/dev/" not in sources
    recommends = (REPO / "packages" / "mfruitos-settings" / "debian" / "control").read_text().split("Recommends:")[1]
    assert "mfruitos-system (>= 0.22)," in recommends


def test_storage_leaves_what_needs_root_to_the_system_service():
    # Settings counts and empties the person's own Bin itself. apt's packages
    # are root's: mfruitos-system clears them, for a password. UDisks takes
    # the drives out, and mfruitos-core opens the other apps.
    page_text = (SETTINGS / "qml" / "StoragePage.qml").read_text()
    assert "system.clearPackages()" in page_text
    system = (SETTINGS / "src" / "systemsettings.cpp").read_text()
    interface = (REPO / "platform" / "dbus" / "org.mfruitos.System1.Storage.xml").read_text()
    assert 'u"ClearPackages"_s' in system and '<method name="ClearPackages">' in interface
    # What cannot be undone is asked about first.
    assert "storage.emptyBin()" in page_text
    assert page_text.index("binAlert.open()") < page_text.index("storage.emptyBin()")
    drives = (SETTINGS / "src" / "drives.cpp").read_text()
    assert 'u"org.freedesktop.UDisks2"_s' in drives
    for path in ("storage.cpp", "storagelogic.cpp", "drives.cpp"):
        assert "/dev/" not in (SETTINGS / "src" / path).read_text(), path
    # The tests must neither count nor empty what is this computer's.
    for name in ("tst_storage.cpp", "tst_qml.cpp"):
        assert "MockPlaces::isolate();" in (SETTINGS / "tests" / name).read_text(), name
    # What search can open on the page is there to be lit up.
    page = next(page for page in pages() if page["id"] == "storage")
    for item in page["items"]:
        assert f'objectName: "item-{item["id"]}"' in page_text, item["id"]


def test_every_page_works():
    view = (SETTINGS / "qml" / "SettingsView.qml").read_text()
    components = re.search(r"readonly property var components: \(\{(.*?)\}\)", view, re.S).group(1)
    made = dict(re.findall(r'"?([a-z-]+)"?: (\w+)', components))
    assert set(made) == {page["id"] for page in pages()}
    for page, component in made.items():
        assert f"id: {component}\n" in view, page
    assert not list((SETTINGS / "qml").glob("Placeholder*"))
    for path in (SETTINGS / "README.md", SETTINGS / "mfruit-settings.1",
                 REPO / "packages" / "mfruitos-settings" / "debian" / "control"):
        text = path.read_text()
        assert "does not work yet" not in text and "a placeholder" not in text, path


def test_updates_go_through_packagekit():
    # PackageKit runs apt as root, and its polkit rules decide: Settings asks
    # on the system bus, for signed packages only. So does mFruit Store, with
    # the same code.
    source = (REPO / "desktop" / "common" / "softwareupdates.cpp").read_text()
    assert "flagOnlyTrusted | flagSimulate" in source
    assert source.count('run(u"UpdatePackages"_s, {QVariant::fromValue(flagOnlyTrusted') == 2
    control = (REPO / "packages" / "mfruitos-settings" / "debian" / "control").read_text()
    recommends = control.split("Recommends:")[1].split("Description:")[0]
    assert "packagekit," in recommends
    # The tests must not see whether this computer needs a restart.
    for name in ("tst_updates.cpp", "tst_qml.cpp"):
        assert "MockPackageKit::isolate(" in (SETTINGS / "tests" / name).read_text(), name
    # What search can open on the page is there to be lit up.
    page_text = (SETTINGS / "qml" / "SoftwareUpdatePage.qml").read_text()
    page = next(page for page in pages() if page["id"] == "software-update")
    for item in page["items"]:
        assert f'objectName: "item-{item["id"]}"' in page_text, item["id"]
