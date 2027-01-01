"""mfruit-gpio's source: GPIO & Sensors. The C++ and the QML have their own
tests (applications/gpio-sensors/tests/, run by the package build), its helper
has test_gpio_helper.py, and the app runs in labwc in test_session_dpkg.py;
this checks what holds the pieces together."""

import re
from configparser import ConfigParser
from pathlib import Path

REPO = Path(__file__).resolve().parent.parent
GPIO = REPO / "applications" / "gpio-sensors"
HELPER = GPIO / "helper"
COMMON = REPO / "desktop" / "common"
PACKAGE = REPO / "packages" / "mfruitos-gpio"
THEME = REPO / "desktop" / "themes" / "MFruit"
CMAKE = (GPIO / "CMakeLists.txt").read_text()
CONTROL = (PACKAGE / "debian" / "control").read_text()
DEPENDS = re.search(r"^Depends: (.*?)\n(?!\s)", CONTROL, re.M | re.S).group(1)
README = (GPIO / "README.md").read_text()


def test_every_file_is_built_and_installed():
    qml = re.search(r"set\(gpio_qml\s([^)]*)\)", CMAKE).group(1).split()
    assert sorted(qml) == sorted(f"qml/{path.name}" for path in (GPIO / "qml").glob("*.qml"))
    assert set(re.findall(r"\bsrc/(\w+\.(?:h|cpp))\b", CMAKE)) == {path.name for path in (GPIO / "src").iterdir()}
    # qmllint reads the module's own list of files, and fails on any warning.
    assert '--max-warnings 0 "@${CMAKE_BINARY_DIR}/.rcc/qmllint/mfruitgpio.rsp"' in CMAKE
    assert 'install(DIRECTORY helper/ DESTINATION "${CMAKE_INSTALL_DATADIR}/mfruit-gpio"' in CMAKE
    assert 'u"/usr/share/mfruit-gpio/helper.py"_s' in (GPIO / "src" / "helper.cpp").read_text()


def test_tests_run_in_the_build():
    programs = re.findall(r"add_test\(NAME \S+ COMMAND (tst_\w+)", CMAKE)
    assert sorted(programs) == sorted(path.stem for path in (GPIO / "tests").glob("tst_*.cpp"))
    [files] = re.findall(r"foreach\(name ([\w ]+)\)", CMAKE)
    assert {f"tst_{name}.qml" for name in files.split()} == {
        path.name for path in (GPIO / "tests" / "qml").glob("tst_*.qml")}
    # None reaches the computer's own buses or pins.
    for path in (GPIO / "tests").glob("tst_*.cpp"):
        text = path.read_text()
        assert "TestBus" not in text or "TestBus::isolate();" in text, path
        if "HELPER)" in text:
            assert '"mock"' in text or 'u"mock"_s' in text, path


def test_no_other_library_for_pins_and_no_root():
    for path in [*HELPER.rglob("*.py"), *(GPIO / "src").iterdir()]:
        text = path.read_text()
        for word in ("RPi.GPIO", "pigpio", "sudo", "pkexec", "setuid", "shell=True"):
            assert word not in text, (path, word)
    assert not list((PACKAGE / "debian").glob("*.service")) and not list((PACKAGE / "debian").glob("*inst"))


def test_the_readme_has_every_line_they_say():
    """The app and its helper know the same words, and the README lists them."""
    helper = "".join(path.read_text() for path in HELPER.glob("*.py"))
    app = "".join(path.read_text() for path in (GPIO / "src").glob("*.cpp"))
    asked = set(re.findall(r'\{u"do"_s, u"(\w+)"_s\}', app))
    assert asked == set(re.findall(r'"do":"(\w+)"', README)) == {
        "watch", "output", "blink", "pwm", "input", "release", "scan", "sensor"}
    for word in asked:
        assert f'"{word}"' in (HELPER / "helper.py").read_text(), word
    said = set(re.findall(r'\b_?say\("([\w-]+)"', helper))
    assert said == set(re.findall(r'"event":"([\w-]+)"', README)), said
    # Those the app does not know, it logs.
    for word in said - {"look-failed", "error"}:
        assert f'u"{word}"' in app, word


def test_every_sensor_is_named_everywhere():
    names = set(re.findall(r'"([A-Z]+\d+)": Sensor\(|Sensor\("([A-Z]+\d+)"', (HELPER / "sensors" / "__init__.py").read_text()))
    names = {name for pair in names for name in pair if name}
    assert len(names) == 6, names
    for path in (GPIO / "README.md", GPIO / "mfruit-gpio.1", PACKAGE / "debian" / "control"):
        text = path.read_text()
        assert all(name in text for name in names), path


def test_desktop_file_names_the_window():
    desktop = ConfigParser(interpolation=None)
    desktop.optionxform = str
    desktop.read(GPIO / "org.mfruitos.Gpio.desktop")
    entry = desktop["Desktop Entry"]
    assert entry["Name"] == "GPIO & Sensors" and entry["Exec"] == "mfruit-gpio"
    assert 'setDesktopFileName(u"org.mfruitos.Gpio"_s)' in (GPIO / "src" / "main.cpp").read_text()
    assert entry["Icon"] == "org.mfruitos.Gpio" and (GPIO / "org.mfruitos.Gpio.svg").exists()
    for line in ('install(FILES org.mfruitos.Gpio.desktop DESTINATION "${CMAKE_INSTALL_DATADIR}/applications")',
                 'install(FILES org.mfruitos.Gpio.svg DESTINATION '
                 '"${CMAKE_INSTALL_DATADIR}/icons/hicolor/scalable/apps")',
                 'install(FILES mfruit-gpio.1 DESTINATION "${CMAKE_INSTALL_MANDIR}/man1")'):
        assert line in CMAKE, line


def test_version_is_the_packages():
    changelog = (PACKAGE / "debian" / "changelog").read_text()
    version = re.match(r"mfruitos-gpio \(([^)]+)\) trixie;", changelog).group(1)
    assert re.search(rf"project\(mfruitos-gpio VERSION {re.escape(version)} ", CMAKE)
    assert 'MFRUITOS_GPIO_VERSION="${PROJECT_VERSION}"' in CMAKE


def test_package():
    source = CONTROL.split("\n\n", 1)[0]
    # The build runs the helper, on mock pins.
    for build in ("python3-gpiozero <!nocheck>", "python3-smbus2 <!nocheck>", "python3-bme280 <!nocheck>",
                  "dbus-daemon <!nocheck>", "qml6-module-qttest"):
        assert re.search(rf"^\s+{re.escape(build)},?$", source, re.M), build
    rules = (PACKAGE / "debian" / "rules").read_text()
    assert "--buildsystem=cmake --sourcedirectory=gpio-sensors" in rules
    assert (PACKAGE / "gpio-sensors").resolve() == GPIO and (PACKAGE / "MFruit").resolve() == THEME
    assert (PACKAGE / "common").resolve() == COMMON
    names = {need.strip().split(" ")[0] for need in DEPENDS.split(",")}
    assert {"python3-gpiozero", "python3-lgpio", "python3-libgpiod", "python3-smbus2", "python3-bme280", "i2c-tools",
            "raspi-utils-core", "mfruitos-hardware", "mfruitos-core", "mfruitos-theme", "qt6-wayland"} <= names
    # GPIO Zero 1.6, which Debian has, keeps its pins in another way.
    assert "python3-gpiozero (>= 2.0)" in DEPENDS
    # Nothing brings it: who wants it installs it (docs/decisions.md, 2027-01-01).
    for control in (REPO / "packages").glob("*/debian/control"):
        if control.parts[-3] != "mfruitos-gpio":
            assert "mfruitos-gpio" not in control.read_text(), control
