"""Tests for packages/mfruitos-plymouth-theme that need no root: the theme
file, the initramfs hook, the logo, and the images the package build draws.

test_plymouth_theme_dpkg.py installs the built package and renders the splash
with plymouthd.
"""

import configparser
import shutil
import struct
import subprocess
from pathlib import Path

import pytest

REPO = Path(__file__).resolve().parent.parent
PKG = REPO / "packages" / "mfruitos-plymouth-theme"
THEME = PKG / "mfruitos.plymouth"
HOOK = PKG / "initramfs-hook.sh"
MODES = ["boot-up", "shutdown", "reboot", "updates", "system-upgrade",
         "firmware-upgrade", "system-reset"]


def theme():
    parser = configparser.ConfigParser(interpolation=None)
    parser.optionxform = str
    parser.read(THEME)
    return parser


def test_theme_uses_two_step_from_its_install_folder():
    t = theme()
    assert t["Plymouth Theme"]["ModuleName"] == "two-step"
    assert t["two-step"]["ImageDir"] == "/usr/share/plymouth/themes/mfruitos"


def test_initramfs_hook_can_read_the_theme():
    # Debian's plymouth initramfs hook reads these with sed and grep, which
    # need "ModuleName=" at the start of a line, and only one ImageDir line.
    lines = THEME.read_text().splitlines()
    assert "ModuleName=two-step" in lines
    assert sum("ImageDir" in line for line in lines) == 1


@pytest.mark.parametrize("mode", MODES)
def test_every_mode_turns_off_the_end_animation(mode):
    # Without this, two-step takes the throbber-*.png frames for a one-off end
    # animation and drops the spinner.
    assert theme()[mode]["UseEndAnimation"] == "false"


def test_only_known_modes():
    groups = set(theme().sections())
    assert groups == {"Plymouth Theme", "two-step", *MODES}


def test_text_is_in_inter():
    # docs/AGENTS.md: use Inter. The initramfs hook copies the font in.
    fonts = theme()["two-step"]
    assert fonts["Font"].split()[0] == "Inter"
    assert fonts["TitleFont"].split()[0] == "Inter"
    assert "inter=/usr/share/fonts/opentype/inter/Inter-Regular.otf" in HOOK.read_text().splitlines()


def test_initramfs_hook_runs_after_plymouths():
    # initramfs-tools orders hooks by what "<hook> prereqs" prints.
    out = subprocess.run(["sh", str(HOOK), "prereqs"], capture_output=True, text=True, check=True)
    assert out.stdout.split() == ["plymouth"]


def test_initramfs_hook_does_nothing_for_another_theme(tmp_path):
    # plymouth's hook copies only the theme that is set; without ours there,
    # the hook must leave the initramfs alone.
    subprocess.run(["sh", str(HOOK)], env={"DESTDIR": str(tmp_path), "PATH": "/usr/bin:/bin"},
                   check=True)
    assert list(tmp_path.iterdir()) == []


def test_logo_is_the_branding_logo():
    branding = REPO / "packages" / "mfruitos-branding" / "logo" / "mfruitos-logo.svg"
    assert (PKG / "logo" / "mfruitos-logo.svg").read_bytes() == branding.read_bytes()


def png_size(path):
    data = path.read_bytes()
    assert data[:8] == b"\x89PNG\r\n\x1a\n", path
    return struct.unpack(">II", data[16:24])


@pytest.fixture(scope="module")
def built(tmp_path_factory):
    if not shutil.which("rsvg-convert"):
        pytest.skip("rsvg-convert is not installed (librsvg2-bin)")
    work = tmp_path_factory.mktemp("theme")
    shutil.copytree(PKG, work, dirs_exist_ok=True, ignore=shutil.ignore_patterns("png"))
    dest = tmp_path_factory.mktemp("dest")
    subprocess.run(["make", "-s", "-C", str(work), "install", f"DESTDIR={dest}"], check=True)
    return dest / "usr/share/plymouth/themes/mfruitos"


def test_build_installs_every_image_two_step_needs(built):
    names = {p.name for p in built.iterdir()}
    # two-step refuses to load without these.
    assert {"lock.png", "entry.png", "bullet.png"} <= names
    assert "watermark.png" in names
    assert "mfruitos.plymouth" in names
    frames = sorted(n for n in names if n.startswith("throbber-"))
    assert frames == [f"throbber-{i:04d}.png" for i in range(1, 37)]
    # No end-animation frames, which two-step would play instead.
    assert not [n for n in names if "animation-" in n]


def test_image_sizes(built):
    assert png_size(built / "watermark.png") == (160, 160)
    assert {png_size(p) for p in built.glob("throbber-*.png")} == {(40, 40)}


def test_spinner_frames_differ(built):
    frames = [p.read_bytes() for p in sorted(built.glob("throbber-*.png"))]
    assert len(set(frames)) == len(frames)
