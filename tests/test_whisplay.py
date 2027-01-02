"""Tests for packages/mfruitos-whisplay-drivers: the vendor's files are as
PiSugar published them, the overlay and the firmware settings say what
hardware/profiles/whisplay-hat-plus/hat.conf says, and the helper that puts
the overlay on the boot partition. Building the modules is
tests/conversion/whisplay.sh's; the HAT itself is tests/device/whisplay.sh's.
"""

import configparser
import hashlib
import re
import shutil
import subprocess
import xml.etree.ElementTree as ET
from pathlib import Path

import pytest

from test_boot_config import STOCK_CONFIG, USER_LINES

REPO = Path(__file__).resolve().parent.parent
PKG = REPO / "packages" / "mfruitos-whisplay-drivers"
UPSTREAM = PKG / "upstream"
BOOT_CONFIG = REPO / "packages" / "mfruitos-boot-config" / "boot-config.sh"
SETTINGS = PKG / "mfruitos-whisplay.txt"
NAME = "mfruitos-whisplay-drivers"


@pytest.fixture(scope="module")
def hat():
    parser = configparser.ConfigParser(delimiters="=")
    parser.optionxform = str
    parser.read(REPO / "hardware" / "profiles" / "whisplay-hat-plus" / "hat.conf")
    return parser


def settings(text):
    """(section, line) for each setting."""
    section, found = "all", []
    for line in text.splitlines():
        if line.startswith("["):
            section = line.strip("[]")
        elif line and not line.startswith("#"):
            found.append((section, line))
    return found


# The vendor's source --------------------------------------------------------


def test_upstream_is_unchanged():
    listed = dict(reversed(line.split("  ")) for line in (PKG / "upstream.sha256").read_text().splitlines())
    here = {str(path.relative_to(UPSTREAM)): hashlib.sha256(path.read_bytes()).hexdigest()
            for path in UPSTREAM.rglob("*") if path.is_file() and "__pycache__" not in path.parts}
    assert here == listed


def test_dkms_builds_both_modules():
    conf = (PKG / "debian" / f"{NAME}.dkms").read_text()
    for number, name, folder in ((0, "st7701p_pisugar", "display/driver"), (1, "snd-soc-whisplay-soundcard", "sound")):
        assert f'BUILT_MODULE_NAME[{number}]="{name}"' in conf
        assert f'BUILT_MODULE_LOCATION[{number}]="{folder}"' in conf
        assert re.search(rf"^obj-m\s*[:+]=\s*{name}\.o$", (UPSTREAM / folder / "Makefile").read_text(), re.M)


def test_the_overlay_and_the_profile_agree(hat):
    overlay = (UPSTREAM / "overlay" / "whisplay-plus.dts").read_text()
    display = (UPSTREAM / "display" / "dts" / "display.dtsi").read_text()
    sound = (UPSTREAM / "sound" / "dts" / "sound.dtsi").read_text()
    sensors = (UPSTREAM / "sensors" / "sensors.dtsi").read_text()
    assert f"touchscreen-size-x = <{hat['Display']['Width']}>" in display
    assert f"touchscreen-size-y = <{hat['Display']['Height']}>" in display
    assert f"reg = <{hat['Touch']['Address']}>" in display
    assert f"reg = <{hat['Sound']['Address']}>" in sound
    assert hat["Display"]["Backlight"] + " {" in overlay
    for sensor in hat["Sensors"].values():
        assert f"reg = <{sensor.split(';')[1]}>" in sensors
    pins = hat["Pins"]
    assert set(re.findall(r"(?:reset|ledc|irq)-gpios = <&gpio (\d+) ", display)) == {"4", "22", "13", "6"}
    assert {"4", "6", "13", "22", "27"} <= set(pins)
    assert "gpios = <27 0>" in overlay


def test_the_button_and_the_light_have_the_pins_of_the_profile(hat, tmp_path):
    """Built as debian/rules does; dtc reads it back."""
    if not all(map(shutil.which, ("make", "cpp", "dtc"))):
        pytest.skip("needs make, cpp and dtc")
    package = tmp_path / "package"
    shutil.copytree(PKG, package, ignore=shutil.ignore_patterns("build", "__pycache__"))
    subprocess.run(["make", "-f", "debian/rules", "override_dh_auto_build"], cwd=package, check=True,
                   capture_output=True)
    source = subprocess.run(["dtc", "-q", "-I", "dtb", "-O", "dts", "build/whisplay-plus.dtbo"], cwd=package,
                            check=True, capture_output=True, text=True).stdout
    # PiSugar's fragments and settings are all there still.
    assert source.count("fragment@") >= 15 and "__overrides__ {" in source

    def node(name):
        # Not the list of what refers to what, which dtc writes last.
        found = re.findall(rf"^(\t+){name} \{{\n(.*?)^\1\}};", source.split("__local_fixups__")[0], re.M | re.S)
        assert len(found) == 1, name
        return found[0][1]

    pins = {int(pin): use for pin, use in hat["Pins"].items()}
    for name, high in (("led-red", False), ("led-blue", False), ("whisplay-green-pwm", False), ("button", True)):
        # The pin, and 1 for a device that is on when the pin is low.
        pin, low = (int(n, 16) for n in re.search(r"gpios = <0x[0-9a-f]+ (0x[0-9a-f]+) (0x[0-9a-f]+)>", node(name)).groups())
        words = {"led-red": "LED red", "led-blue": "LED blue", "whisplay-green-pwm": "LED green", "button": "button"}
        assert pins[pin].startswith(words[name]) and ("high when pressed" in pins[pin]) == high
        assert low == (0 if high else 1)
    for led in ("red", "green", "blue"):
        assert f'label = "whisplay:{led}"' in node(f"led-{led}")
    # An input, without the chip's own resistors.
    [button] = [pin for pin, use in pins.items() if use.startswith("button")]
    setting = node("whisplay-button-pins")
    assert f"brcm,pins = <{button:#04x}>" in setting and "brcm,function = <0x00>" in setting
    # The input device's name comes from its node's.
    assert 'compatible = "gpio-keys"' in node("whisplay-button")


def test_the_session_keeps_touch_on_the_hats_screen(hat):
    touch = ET.parse(REPO / "desktop" / "session" / "labwc" / "rc.xml").getroot().findall("touch")
    assert [dict(entry.attrib) for entry in touch] == [
        {"deviceName": hat["Touch"]["Name"], "mapToOutput": hat["Display"]["Output"], "mouseEmulation": "no"}]


# The firmware settings ------------------------------------------------------


def test_settings():
    text = SETTINGS.read_text()
    assert settings(text) == [("pi4", "dtparam=display_dsi=1"), ("pi4", "dtparam=i2c_vc=on"),
                              ("all", "dtparam=pwm_backlight=on")]
    # No overlay line: the EEPROM loads it, and twice means a black screen.
    assert not re.search(r"^\s*dtoverlay", text, re.M)
    assert text.rstrip().rsplit("[", 1)[1].startswith("all]")
    assert max(map(len, text.splitlines())) <= 98
    # raspi-config rewrites a commented-out "#name=...".
    assert not re.search(r"^#\s*\w+=", text, re.M)


class Boot:
    def __init__(self, root, config):
        self.dir = root / "boot"
        self.dir.mkdir()
        self.root = root
        self.data = root / "data"
        self.data.mkdir()
        (self.data / "whisplay-plus.dtbo").write_bytes(b"overlay 1")
        (self.data / SETTINGS.name).write_bytes(SETTINGS.read_bytes())
        (self.dir / "config.txt").write_bytes(config)
        (self.dir / "cmdline.txt").write_bytes(b"root=x\n")

    def config(self, action, *options):
        options = options or ("--owner", NAME, "--include", SETTINGS.name)
        return subprocess.run(["sh", str(BOOT_CONFIG), "--boot", str(self.dir), "--state", str(self.root / "state"),
                               "--data", str(self.data), *options, action], capture_output=True, text=True)

    def overlay(self, action):
        return subprocess.run(["sh", str(PKG / "whisplay-overlay.sh"), "--boot", str(self.dir),
                               "--data", str(self.data), action], capture_output=True, text=True)

    def files(self):
        return {str(path.relative_to(self.dir)): path.read_bytes() for path in self.dir.rglob("*") if path.is_file()}


@pytest.fixture
def boot(tmp_path):
    return Boot(tmp_path, STOCK_CONFIG + USER_LINES)


def test_the_block_comes_before_every_overlay_and_goes_again(boot):
    before = boot.files()
    result = boot.config("apply")
    assert result.returncode == 0, result.stderr
    config = boot.files()["config.txt"].decode()
    lines = config.splitlines()
    assert lines[0] == f"# >>> {NAME} >>>"
    assert lines.index(f"include {SETTINGS.name}") < min(
        number for number, line in enumerate(lines) if line.startswith("dtoverlay="))
    assert boot.files()["cmdline.txt"] == before["cmdline.txt"]
    boot.config("apply")
    assert boot.files()["config.txt"].decode() == config
    boot.config("revert")
    assert boot.files() == before
    assert not (boot.root / "state").exists()


def test_it_lives_beside_mfruit_oss_own_block(boot):
    """Either may come and go without the other's changing."""
    ours = ("--owner", NAME, "--include", SETTINGS.name)
    data = BOOT_CONFIG.parent

    def main(action):
        result = subprocess.run(["sh", str(BOOT_CONFIG), "--boot", str(boot.dir), "--state", str(boot.root / "main"),
                                 "--data", str(data), action], capture_output=True, text=True)
        assert result.returncode == 0, result.stderr

    before = boot.files()
    main("apply")
    alone = boot.files()
    assert boot.config("apply", *ours).returncode == 0
    both = boot.files()["config.txt"].decode()
    assert both.index(NAME) < both.index("# >>> mfruitos-boot-config >>>") < both.index("dtoverlay=")
    boot.config("revert", *ours)
    assert boot.files() == alone
    boot.config("apply", *ours)
    main("revert")
    boot.config("revert", *ours)
    assert boot.files() == before


@pytest.mark.parametrize("options", [
    ("--owner", NAME), ("--include", SETTINGS.name),
    ("--owner", NAME, "--include", "mfruitos-config.txt"),
    ("--owner", "a/b", "--include", SETTINGS.name), ("--owner", NAME, "--include", "../x")])
def test_a_name_or_file_that_is_not_the_packages_own_is_refused(boot, options):
    before = boot.files()
    assert boot.config("apply", *options).returncode == 2
    assert boot.files() == before


# The overlay ----------------------------------------------------------------


def test_overlay_comes_changes_and_goes(boot):
    before = boot.files()
    for version in (b"overlay 1", b"overlay 2"):
        (boot.data / "whisplay-plus.dtbo").write_bytes(version)
        result = boot.overlay("install")
        assert (result.returncode, result.stdout, result.stderr) == (0, "", "")
        assert boot.files() == {**before, "overlays/whisplay-plus.dtbo": version}
    assert boot.overlay("remove").returncode == 0
    assert boot.files() == before


def test_an_overlay_that_is_not_ours_is_kept_on_removal(boot):
    boot.overlay("install")
    (boot.dir / "overlays" / "whisplay-plus.dtbo").write_bytes(b"another")
    assert "keeping" in boot.overlay("remove").stdout
    assert boot.files()["overlays/whisplay-plus.dtbo"] == b"another"


@pytest.mark.parametrize("line, warns", [
    ("dtoverlay=whisplay-plus,display_dsi=1", True), ("dtoverlay=whisplay-plus", True),
    ("#dtoverlay=whisplay-plus", False)])
def test_it_warns_of_the_line_that_blanks_the_screen(tmp_path, line, warns):
    boot = Boot(tmp_path, STOCK_CONFIG + line.encode() + b"\n")
    result = boot.overlay("install")
    assert result.returncode == 0
    assert ("take the line out" in result.stderr) == warns
    assert boot.files()["config.txt"].endswith(line.encode() + b"\n")


def test_no_boot_partition_no_change(boot):
    (boot.dir / "config.txt").unlink()
    before = boot.files()
    for action in ("install", "remove"):
        assert boot.overlay(action).returncode == 0
    assert boot.files() == before
