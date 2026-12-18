"""Tests for packages/mfruitos-boot-config: the helper that adds the mFruit OS
settings to config.txt and cmdline.txt, and the include file it installs.

The helper runs against a temporary boot folder. The starting files are the
ones pi-gen's Trixie arm64 branch puts on a new image (tests/fixtures/).
test_boot_config_dpkg.py repeats the main cases through dpkg itself.
"""

import hashlib
import re
import subprocess
import tempfile
from pathlib import Path

import pytest

REPO = Path(__file__).resolve().parent.parent
PKG = REPO / "packages" / "mfruitos-boot-config"
HELPER = PKG / "boot-config.sh"
INCLUDE = PKG / "mfruitos-config.txt"
FIXTURES = Path(__file__).with_name("fixtures") / "pi-gen-trixie"
STOCK_CONFIG = (FIXTURES / "config.txt").read_bytes()
STOCK_CMDLINE = (FIXTURES / "cmdline.txt").read_bytes()
SPLASH = b" quiet splash plymouth.ignore-serial-consoles"
BEGIN = b"# >>> mfruitos-boot-config >>>"
END = b"# <<< mfruitos-boot-config <<<"

# What a user might have added to config.txt before mFruit OS was installed.
USER_LINES = b"""
# My settings
dtparam=i2c_arm=on
dtoverlay=disable-bt
[pi4]
hdmi_enable_4kp60=1
[all]
"""

# Settings the bootloader reads from config.txt itself and not from an
# included file (Raspberry Pi config.txt documentation, "include").
BOOTLOADER_ONLY = {
    "bootcode_delay", "gpu_mem", "gpu_mem_256", "gpu_mem_512",
    "gpu_mem_1024", "total_mem", "sdram_freq", "start_x", "start_debug",
    "start_file", "fixup_file", "uart_2ndstage",
}

# raspi-config's set_config_var, copied from raspi-config (RPi-Distro,
# trixie). It rewrites the first line that sets or comments out "key".
RASPI_SET_CONFIG_VAR = r'''
$0 ~ "^#?[[:space:]]*" key "=" { print key "=" value; made_change=1; next }
{ print }
END { if (!made_change) print key "=" value }
'''


class Boot:
    """A boot folder, a state folder, and the helper that edits them."""

    def __init__(self, root, config=STOCK_CONFIG, cmdline=STOCK_CMDLINE):
        self.dir = root / "boot"
        self.state = root / "state"
        self.dir.mkdir()
        if config is not None:
            self.config = config
        if cmdline is not None:
            self.cmdline = cmdline

    def run(self, action, check=True):
        result = subprocess.run(
            ["sh", str(HELPER), "--boot", str(self.dir), "--state",
             str(self.state), "--data", str(PKG), action],
            capture_output=True, text=True,
        )
        if check:
            assert result.returncode == 0, result.stderr
        return result

    def apply(self):
        return self.run("apply")

    def revert(self):
        return self.run("revert")

    def _get(self, name):
        return (self.dir / name).read_bytes()

    def _set(self, name, data):
        (self.dir / name).write_bytes(data)

    config = property(lambda self: self._get("config.txt"),
                      lambda self, v: self._set("config.txt", v))
    cmdline = property(lambda self: self._get("cmdline.txt"),
                       lambda self, v: self._set("cmdline.txt", v))
    include = property(lambda self: self._get("mfruitos-config.txt"),
                       lambda self, v: self._set("mfruitos-config.txt", v))

    def files(self):
        return {p.name: p.read_bytes() for p in self.dir.iterdir()}


@pytest.fixture
def boot(tmp_path):
    return Boot(tmp_path)


def block_of(config):
    """The mFruit OS block in config, as bytes, or None."""
    m = re.search(rb"^" + re.escape(BEGIN) + rb".*?^" + re.escape(END) + rb"\r?\n",
                  config, re.M | re.S)
    return m.group(0) if m else None


def without_block(config):
    block = block_of(config)
    assert block is not None
    return config.replace(block, b"", 1)


# config.txt -----------------------------------------------------------------


CONFIGS = {
    "stock": STOCK_CONFIG,
    "stock and user lines": STOCK_CONFIG + USER_LINES,
    "windows line endings": (STOCK_CONFIG + USER_LINES).replace(b"\n", b"\r\n"),
    "no newline at the end": STOCK_CONFIG + b"dtparam=spi=on",
    "empty": b"",
}


@pytest.mark.parametrize("original", CONFIGS.values(), ids=CONFIGS.keys())
def test_install_then_remove_gives_back_the_same_bytes(tmp_path, original):
    boot = Boot(tmp_path, config=original)
    before = boot.files()
    boot.apply()
    assert boot.config.startswith(BEGIN + b"\n")
    assert without_block(boot.config) == original
    boot.revert()
    assert boot.files() == before
    assert not boot.state.exists()


def test_block_includes_the_file_between_all_filters(boot):
    boot.apply()
    lines = block_of(boot.config).decode().splitlines()
    settings = [l for l in lines if l and not l.startswith("#")]
    assert settings == ["[all]", "include mfruitos-config.txt", "[all]"]
    assert boot.include == INCLUDE.read_bytes()


def test_second_apply_changes_nothing(boot):
    boot.apply()
    after_first = boot.files()
    result = boot.apply()
    assert boot.files() == after_first
    assert "reboot" not in result.stdout


def test_lines_added_after_install_survive_removal(boot):
    boot.apply()
    boot.config += b"gpu_mem=128\n"
    boot.cmdline = boot.cmdline.replace(b"\n", b" mine=1\n")
    boot.revert()
    assert boot.config == STOCK_CONFIG + b"gpu_mem=128\n"
    assert boot.cmdline == STOCK_CMDLINE.replace(b"\n", b" mine=1\n")


def test_block_taken_out_by_hand_stays_out_on_upgrade(boot):
    boot.apply()
    boot.config = without_block(boot.config)
    result = boot.apply()
    assert boot.config == STOCK_CONFIG
    assert "taken out" in result.stdout


def test_reinstall_after_removal_adds_the_block_again(boot):
    boot.apply()
    installed = boot.files()
    boot.revert()
    boot.apply()
    assert boot.files() == installed


def test_block_edited_by_hand_is_left_alone(boot):
    boot.apply()
    edited = boot.config.replace(b"include mfruitos-config.txt\n",
                                 b"#include mfruitos-config.txt\nmy_setting=1\n")
    boot.config = edited
    result = boot.apply()
    assert boot.config == edited
    assert "edited" in result.stderr
    boot.revert()
    # The lines the user wrote inside the block stay; the block's own go.
    assert boot.config == b"#include mfruitos-config.txt\nmy_setting=1\n" + STOCK_CONFIG


def test_untouched_block_from_an_older_version_is_updated(boot):
    old_block = BEGIN + b"\n[all]\ninclude mfruitos-config.txt\n" + END + b"\n"
    boot.config = old_block + STOCK_CONFIG
    boot.state.mkdir()
    (boot.state / "config-block").write_text(hashlib.sha256(old_block).hexdigest() + "\n")
    boot.apply()
    assert block_of(boot.config) != old_block
    assert without_block(boot.config) == STOCK_CONFIG


@pytest.mark.parametrize("damage", [
    BEGIN + b"\n",
    END + b"\n" + BEGIN + b"\n",
    BEGIN + b"\n" + BEGIN + b"\n" + END + b"\n",
], ids=["no end marker", "markers swapped", "two begin markers"])
def test_damaged_markers_leave_config_alone(boot, damage):
    boot.config = damage + STOCK_CONFIG
    for action in ("apply", "revert"):
        result = boot.run(action)
        assert boot.config == damage + STOCK_CONFIG
        assert "damaged" in result.stderr


def test_no_boot_partition_is_not_an_error(tmp_path):
    boot = Boot(tmp_path, config=None, cmdline=None)
    for action in ("apply", "revert"):
        result = boot.run(action)
        assert "no Raspberry Pi boot partition" in result.stdout
    assert boot.files() == {}
    assert not boot.state.exists()


@pytest.mark.parametrize("key,value", [
    ("dtparam=spi", "on"), ("dtparam=i2c_arm", "on"), ("enable_uart", "1"),
    ("disable_overscan", "1"), ("hdmi_enable_4kp60", "1"), ("disable_splash", "0"),
])
def test_raspi_config_settings_do_not_touch_the_block(boot, key, value):
    boot.apply()
    block = block_of(boot.config)
    config = boot.dir / "config.txt"
    out = subprocess.run(["awk", "-v", f"key={key}", "-v", f"value={value}",
                          RASPI_SET_CONFIG_VAR, str(config)],
                         capture_output=True, check=True).stdout
    assert block_of(out) == block
    assert f"{key}={value}".encode() in out.splitlines()


def test_large_config_gets_a_warning(tmp_path):
    big = STOCK_CONFIG + b"#" * 16000 + b"\n"
    boot = Boot(tmp_path, config=big)
    result = boot.apply()
    assert "16384" in result.stderr


# mfruitos-config.txt on the boot partition -----------------------------------


def test_edited_include_file_is_kept_on_upgrade_and_removal(boot):
    boot.apply()
    boot.include += b"my_setting=1\n"
    edited = boot.include
    result = boot.apply()
    assert boot.include == edited
    assert "edited" in result.stderr
    boot.revert()
    assert boot.include == edited


def test_include_file_deleted_by_hand_stays_deleted(boot):
    boot.apply()
    (boot.dir / "mfruitos-config.txt").unlink()
    boot.apply()
    assert not (boot.dir / "mfruitos-config.txt").exists()


def test_untouched_include_file_from_an_older_version_is_updated(boot):
    boot.apply()
    old = b"[all]\ndisable_splash=0\n"
    boot.include = old
    (boot.state / "include").write_text(hashlib.sha256(old).hexdigest() + "\n")
    boot.apply()
    assert boot.include == INCLUDE.read_bytes()


# cmdline.txt ----------------------------------------------------------------


def test_splash_options_go_at_the_end_of_the_line(boot):
    boot.apply()
    assert boot.cmdline == STOCK_CMDLINE.replace(b"\n", SPLASH + b"\n")


def test_options_already_there_are_not_added_or_removed(tmp_path):
    desktop = STOCK_CMDLINE.replace(b"\n", SPLASH + b"\n")
    boot = Boot(tmp_path, cmdline=desktop)
    boot.apply()
    assert boot.cmdline == desktop
    boot.revert()
    assert boot.cmdline == desktop


def test_only_missing_options_are_added(tmp_path):
    boot = Boot(tmp_path, cmdline=b"console=tty1 quiet root=/dev/x\n")
    boot.apply()
    assert boot.cmdline == b"console=tty1 quiet root=/dev/x splash plymouth.ignore-serial-consoles\n"
    boot.revert()
    assert boot.cmdline == b"console=tty1 quiet root=/dev/x\n"


@pytest.mark.parametrize("cmdline", [
    STOCK_CMDLINE.replace(b"\n", b"\r\n"),
    STOCK_CMDLINE.rstrip(b"\n"),
    STOCK_CMDLINE + b"second line is not read by the firmware\n",
], ids=["windows line ending", "no newline", "two lines"])
def test_cmdline_round_trip_keeps_every_byte(tmp_path, cmdline):
    boot = Boot(tmp_path, cmdline=cmdline)
    boot.apply()
    first = boot.cmdline.split(b"\n")[0].rstrip(b"\r")
    assert first.endswith(SPLASH)
    boot.revert()
    assert boot.cmdline == cmdline


def test_first_boot_changes_do_not_stop_removal(boot):
    # On first boot Raspberry Pi OS sets a new PARTUUID and takes out "resize"
    # (raspberrypi-sys-mods: sed -i 's| resize||g').
    boot.apply()
    boot.cmdline = boot.cmdline.replace(b"ROOTDEV", b"PARTUUID=1234abcd-02").replace(b" resize", b"")
    boot.revert()
    assert boot.cmdline == STOCK_CMDLINE.replace(b"ROOTDEV", b"PARTUUID=1234abcd-02").replace(b" resize", b"")


def test_options_removed_by_hand_stay_removed(boot):
    boot.apply()
    # raspi-config's "Splash Screen: No" (do_boot_splash 1).
    for opt in (b" quiet", b" splash", b" plymouth.ignore-serial-consoles"):
        boot.cmdline = boot.cmdline.replace(opt, b"", 1)
    boot.apply()
    assert boot.cmdline == STOCK_CMDLINE
    boot.revert()
    assert boot.cmdline == STOCK_CMDLINE


def test_removal_takes_out_only_the_options_it_added(boot):
    boot.apply()
    boot.cmdline = boot.cmdline.replace(b"console=tty1", b"console=tty1 splash")
    boot.revert()
    assert boot.cmdline == STOCK_CMDLINE.replace(b"console=tty1", b"console=tty1 splash")


def test_options_are_matched_as_whole_words(tmp_path):
    line = b"console=tty1 quietly=1 splashy plymouth.ignore-serial-consoles2\n"
    boot = Boot(tmp_path, cmdline=line)
    boot.apply()
    assert boot.cmdline == line.replace(b"\n", SPLASH + b"\n")
    boot.revert()
    assert boot.cmdline == line


def test_missing_cmdline_is_a_warning(tmp_path):
    boot = Boot(tmp_path, cmdline=None)
    result = boot.apply()
    assert "cmdline.txt is missing" in result.stderr
    assert boot.config.startswith(BEGIN)


# The shipped text --------------------------------------------------------------


def shipped_texts():
    """The include file, and the block the helper writes."""
    with tempfile.TemporaryDirectory() as root:
        boot = Boot(Path(root))
        boot.apply()
        block = block_of(boot.config)
    return {"mfruitos-config.txt": INCLUDE.read_text(), "block": block.decode()}


SHIPPED = shipped_texts()


@pytest.mark.parametrize("name", SHIPPED)
def test_lines_fit_the_firmware_limit(name):
    for line in SHIPPED[name].splitlines():
        assert len(line) <= 98, line


@pytest.mark.parametrize("name", SHIPPED)
def test_comments_do_not_look_like_settings(name):
    # raspi-config's set_config_var would turn "# key=value" into a setting.
    for line in SHIPPED[name].splitlines():
        if line.startswith("#"):
            assert not re.match(r"#\s*[^\s=]+=", line), line


def settings(text):
    return [l.strip() for l in text.splitlines() if l.strip() and not l.lstrip().startswith("#")]


def test_include_file_has_no_overlays():
    assert not [s for s in settings(SHIPPED["mfruitos-config.txt"]) if s.startswith("dtoverlay")]


def test_include_file_has_no_bootloader_settings():
    keys = {s.split("=", 1)[0] for s in settings(SHIPPED["mfruitos-config.txt"]) if "=" in s}
    assert not keys & BOOTLOADER_ONLY


def test_include_file_ends_unfiltered():
    filters = [s for s in settings(SHIPPED["mfruitos-config.txt"]) if s.startswith("[")]
    assert filters and filters[-1] == "[all]"


def test_include_file_lines_are_settings_or_filters():
    for s in settings(SHIPPED["mfruitos-config.txt"]):
        assert re.fullmatch(r"\[[a-z0-9=+]+\]|[a-z0-9_]+=\S+", s), s
