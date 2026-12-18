"""The "Done when" check for mfruitos-boot-config: installing and removing the
built package through dpkg leaves the user's own config.txt and cmdline.txt
lines intact.

These tests install the package for real and write /boot/firmware, so they
run only in a throwaway container: `make pkgtest` sets MFRUITOS_DPKG_TEST=1
and runs them as root after `make packages`. They refuse to run where
/boot/firmware/config.txt already exists, such as on a Raspberry Pi.
"""

import os
import shutil
import subprocess
from pathlib import Path

import pytest

from test_boot_config import BEGIN, SPLASH, STOCK_CMDLINE, STOCK_CONFIG, USER_LINES, without_block

REPO = Path(__file__).resolve().parent.parent
DEBS = sorted((REPO / "build" / "out" / "mfruitos-boot-config").glob("mfruitos-boot-config_*_all.deb"))
BOOT = Path("/boot/firmware")
STATE = Path("/var/lib/mfruitos-boot-config")
SHIPPED = Path("/usr/share/mfruitos-boot-config/mfruitos-config.txt")

pytestmark = [
    pytest.mark.skipif(os.environ.get("MFRUITOS_DPKG_TEST") != "1",
                       reason="installs a package: run with make pkgtest"),
    pytest.mark.skipif(os.environ.get("MFRUITOS_DPKG_TEST") == "1" and os.geteuid() != 0,
                       reason="dpkg needs root"),
]

# A Raspberry Pi OS card after first boot, with the user's own lines.
CONFIG = STOCK_CONFIG + USER_LINES
CMDLINE = STOCK_CMDLINE.replace(b"ROOTDEV", b"PARTUUID=1234abcd-02").replace(b" resize", b"")


def dpkg(*args):
    result = subprocess.run(["dpkg", *args], capture_output=True, text=True)
    assert result.returncode == 0, result.stdout + result.stderr
    return result.stdout


def package_state():
    out = subprocess.run(["dpkg-query", "-W", "-f", "${db:Status-Abbrev}", "mfruitos-boot-config"],
                         capture_output=True, text=True)
    return out.stdout.strip() if out.returncode == 0 else "not known"


@pytest.fixture
def deb():
    assert len(DEBS) == 1, f"expected one built package, found {DEBS}: run make packages first"
    return str(DEBS[0])


@pytest.fixture
def card():
    """A fake boot partition at /boot/firmware, removed afterwards."""
    if (BOOT / "config.txt").exists():
        pytest.fail(f"{BOOT}/config.txt exists: refusing to run on a real boot partition")
    BOOT.mkdir(parents=True, exist_ok=True)
    (BOOT / "config.txt").write_bytes(CONFIG)
    (BOOT / "cmdline.txt").write_bytes(CMDLINE)
    yield BOOT
    subprocess.run(["dpkg", "--purge", "mfruitos-boot-config"], capture_output=True)
    shutil.rmtree(BOOT)


def read(name):
    return (BOOT / name).read_bytes()


def test_install_and_remove_keep_the_users_lines(deb, card):
    out = dpkg("-i", deb)
    assert "next reboot" in out
    config = read("config.txt")
    assert config.startswith(BEGIN)
    assert without_block(config) == CONFIG
    assert read("mfruitos-config.txt") == SHIPPED.read_bytes()
    assert read("cmdline.txt") == CMDLINE.replace(b"\n", SPLASH + b"\n")

    # The user edits both files while the package is installed.
    (BOOT / "config.txt").write_bytes(config + b"gpu_mem=128\n")
    (BOOT / "cmdline.txt").write_bytes(read("cmdline.txt").replace(b"\n", b" mine=1\n"))
    edited = {name: read(name) for name in ("config.txt", "cmdline.txt", "mfruitos-config.txt")}

    dpkg("-i", deb)  # reinstall: postinst configure with the same version
    assert {name: read(name) for name in edited} == edited

    dpkg("-r", "mfruitos-boot-config")
    assert package_state() == "rc"
    assert read("config.txt") == CONFIG + b"gpu_mem=128\n"
    assert read("cmdline.txt") == CMDLINE.replace(b"\n", b" mine=1\n")
    assert not (BOOT / "mfruitos-config.txt").exists()

    dpkg("-i", deb)  # back after removal: the block returns
    assert without_block(read("config.txt")) == CONFIG + b"gpu_mem=128\n"

    dpkg("--purge", "mfruitos-boot-config")
    assert package_state() == "not known"
    assert read("config.txt") == CONFIG + b"gpu_mem=128\n"
    assert read("cmdline.txt") == CMDLINE.replace(b"\n", b" mine=1\n")
    assert sorted(p.name for p in BOOT.iterdir()) == ["cmdline.txt", "config.txt"]
    assert not STATE.exists()


def test_install_without_a_boot_partition(deb):
    if BOOT.exists():
        pytest.fail(f"{BOOT} exists: refusing to run on a real boot partition")
    out = dpkg("-i", deb)
    assert "no Raspberry Pi boot partition" in out
    assert not BOOT.exists()
    dpkg("--purge", "mfruitos-boot-config")
    assert not STATE.exists()
