"""Tests for build/release/assets.py, which makes the files of an mFruit OS
release from a checked image, on a small stand-in for the image."""

import hashlib
import json
import lzma
import os
import shutil
import subprocess
import sys
from pathlib import Path

import pytest

TOP = Path(__file__).resolve().parent.parent
ASSETS = TOP / "build/release/assets.py"
OS_LIST = TOP / "build/imager/os-list.py"
OS_RELEASE = TOP / "packages/mfruitos-branding/os-release"

INFO = """mFruit OS 2026-12-20
Generated using pi-gen, https://github.com/RPi-Distro/pi-gen, ac7da68984dee90bee0e581a3dd2af067ec824bd, stage-mfruitos

Packages:
Desired=Unknown/Install/Remove/Purge/Hold
| Status=Not/Inst/Conf-files/Unpacked/halF-conf/Half-inst/trig-aWait/Trig-pend
|/ Err?=(none)/Reinst-required (Status,Err: uppercase=bad)
||/ Name                    Version              Architecture Description
+++-=======================-====================-============-=========================
ii  bash                    5.2.37-2+b10         arm64        GNU Bourne Again SHell
ii  binutils-common:arm64   2.44-3               arm64        Common files for the GNU assembler
ii  mfruitos-minimal        0.1                  all          mFruit OS minimal system
ii  mfruitos-pi-dev         0.2                  all          mFruit OS Raspberry Pi development tools
"""


def run(*args, check=True):
    result = subprocess.run([sys.executable, *map(str, args)], capture_output=True, text=True)
    if check and result.returncode != 0:
        raise AssertionError(f"{' '.join(map(str, args))} failed:\n{result.stdout}\n{result.stderr}")
    return result


@pytest.fixture
def images(tmp_path):
    """A folder as build/image.sh and check-image.sh leave it."""
    folder = tmp_path / "image"
    folder.mkdir()
    data = b"mFruit OS\0" * 4096
    xz = folder / "image_2026-12-20-mfruitos.img.xz"
    xz.write_bytes(lzma.compress(data))
    packed = xz.read_bytes()
    (folder / "2026-12-20-mfruitos.os.json").write_text(json.dumps({
        "image_filename": xz.name,
        "release_date": "2026-12-20",
        "extract_size": len(data),
        "extract_sha256": hashlib.sha256(data).hexdigest(),
        "image_download_size": len(packed),
        "image_download_sha256": hashlib.sha256(packed).hexdigest(),
        "kernel_version": "6.18.65",
        "debian_version": "13 (trixie)",
    }))
    (folder / "2026-12-20-mfruitos.info").write_text(INFO)
    shutil.copy(OS_RELEASE, folder / "os-release")
    (folder / "build.log").write_text("")
    return folder


def assets(images, out, tag="v0.1.0", previous=""):
    return run(ASSETS, "--tag", tag, "--previous", previous, "--repo", "Mengkungkao/mFruit", images, out)


def test_release_files(images, tmp_path):
    out = tmp_path / "release"
    assets(images, out)
    name = "mfruitos-0.1-pi4-arm64.img.xz"
    assert sorted(p.name for p in out.iterdir()) == sorted([
        name, f"{name}.sha256", "mfruitos-0.1-pi4-arm64.packages.txt", "os-list.json", "release-notes.md"])
    assert (out / name).read_bytes() == (images / "image_2026-12-20-mfruitos.img.xz").read_bytes()
    # sha256sum -c accepts the checksum file.
    subprocess.run(["sha256sum", "-c", f"{name}.sha256"], cwd=out, check=True, capture_output=True)
    assert (out / "mfruitos-0.1-pi4-arm64.packages.txt").read_text() == (
        "bash\t5.2.37-2+b10\tarm64\n"
        "binutils-common\t2.44-3\tarm64\n"
        "mfruitos-minimal\t0.1\tall\n"
        "mfruitos-pi-dev\t0.2\tall\n"
    )


def test_imager_list_points_at_the_release(images, tmp_path):
    out = tmp_path / "release"
    assets(images, out)
    listing = json.loads((out / "os-list.json").read_text())
    (entry,) = listing["os_list"]
    assert entry["url"] == ("https://github.com/Mengkungkao/mFruit/releases/download/v0.1.0/"
                            "mfruitos-0.1-pi4-arm64.img.xz")
    assert entry["name"] == "mFruit OS 0.1 (64-bit)"
    run(OS_LIST, "check", out / "os-list.json", "--image", out / "mfruitos-0.1-pi4-arm64.img.xz")


def test_release_notes_draft(images, tmp_path):
    out = tmp_path / "release"
    assets(images, out)
    notes = (out / "release-notes.md").read_text()
    sha = (out / "mfruitos-0.1-pi4-arm64.img.xz.sha256").read_text().split()[0]
    assert notes.startswith("# mFruit OS 0.1 (Acerola)\n")
    assert "Draft" in notes
    assert "https://mengkungkao.github.io/mFruit/imager/os-list.json" in notes
    assert f"SHA-256: `{sha}`" in notes
    assert "- `mfruitos-minimal` 0.1\n- `mfruitos-pi-dev` 0.2\n" in notes
    assert "kernel 6.18.65" in notes and "4 packages" in notes
    assert "The first release." in notes
    assert "Made for Raspberry Pi 4. Other boards are not tested." in notes
    assert "Raspberry Pi OS Lite and Debian 13 (trixie)," in notes

    again = tmp_path / "again"
    assets(images, again, tag="v0.1.1", previous="v0.1.0")
    notes = (again / "release-notes.md").read_text()
    assert "https://github.com/Mengkungkao/mFruit/compare/v0.1.0...v0.1.1" in notes
    assert (again / "mfruitos-0.1.1-pi4-arm64.img.xz").exists()


@pytest.mark.parametrize("tag, message", [
    ("0.1.0", "is not v<major>.<minor>.<patch>"),
    ("v0.1", "is not v<major>.<minor>.<patch>"),
    ("v0.2.0", "is not the image's version, 0.1"),
])
def test_refuses_a_tag_that_is_not_the_images_version(images, tmp_path, tag, message):
    result = run(ASSETS, "--tag", tag, images, tmp_path / "out", check=False)
    assert result.returncode == 1 and message in result.stderr


def test_refuses_an_image_that_is_not_the_one_described(images, tmp_path):
    xz = images / "image_2026-12-20-mfruitos.img.xz"
    xz.write_bytes(lzma.compress(b"another image"))
    result = run(ASSETS, "--tag", "v0.1.0", "--previous", "", images, tmp_path / "out", check=False)
    assert result.returncode == 1 and "is not the image" in result.stderr


def test_refuses_a_folder_without_os_release(images, tmp_path):
    (images / "os-release").unlink()
    result = run(ASSETS, "--tag", "v0.1.0", images, tmp_path / "out", check=False)
    assert result.returncode == 1 and "want one os-release" in result.stderr


def test_check_tag_before_the_build():
    assert "is mFruit OS 0.1" in run(ASSETS, "--tag", "v0.1.0", "--check-tag").stdout
    result = run(ASSETS, "--tag", "v0.2.0", "--check-tag", check=False)
    assert result.returncode == 1 and "packages/mfruitos-branding/os-release, 0.1" in result.stderr


CHECK_DOWNLOAD = TOP / "build/release/check-download.sh"
STUB_CURL = """#!/bin/sh
# curl as the release check uses it: -o FILE URL. Serves $STUB_WEB/<last part of URL>.
while [ $# -gt 1 ]; do
	case $1 in -o) out=$2; shift ;; esac
	shift
done
name=${1##*/}
[ -f "$STUB_WEB/$name" ] || exit 22
cp "$STUB_WEB/$name" "$out"
"""


def check_download(tmp_path, made, served_list, served_image):
    web, bin_ = tmp_path / "web", tmp_path / "bin"
    web.mkdir()
    bin_.mkdir()
    if served_list:
        shutil.copy(served_list, web / "os-list.json")
    if served_image:
        shutil.copy(served_image, web / "mfruitos-0.1-pi4-arm64.img.xz")
    curl = bin_ / "curl"
    curl.write_text(STUB_CURL)
    curl.chmod(0o755)
    env = dict(os.environ, PATH=f"{bin_}:{os.environ['PATH']}", STUB_WEB=str(web),
               RELEASE_WAIT="0", RELEASE_TRIES="2")
    return subprocess.run(["sh", CHECK_DOWNLOAD, made], capture_output=True, text=True, env=env)


def test_check_download_accepts_what_users_get(images, tmp_path):
    out = tmp_path / "release"
    assets(images, out)
    image = out / "mfruitos-0.1-pi4-arm64.img.xz"
    result = check_download(tmp_path, out / "os-list.json", out / "os-list.json", image)
    assert result.returncode == 0, result.stderr
    assert "which downloads and matches the list" in result.stdout


def test_check_download_waits_for_the_new_list(images, tmp_path):
    out = tmp_path / "release"
    assets(images, out)
    old = tmp_path / "old.json"
    old.write_text("{}")
    result = check_download(tmp_path, out / "os-list.json", old, out / "mfruitos-0.1-pi4-arm64.img.xz")
    assert result.returncode == 1 and "does not serve the new list after 2 tries" in result.stderr


def test_check_download_fails_when_the_image_does_not_download(images, tmp_path):
    out = tmp_path / "release"
    assets(images, out)
    result = check_download(tmp_path, out / "os-list.json", out / "os-list.json", None)
    assert result.returncode == 1 and "is the repository public?" in result.stderr


def test_check_download_finds_another_image(images, tmp_path):
    out = tmp_path / "release"
    assets(images, out)
    other = tmp_path / "other.img.xz"
    other.write_bytes(lzma.compress(b"another image"))
    result = check_download(tmp_path, out / "os-list.json", out / "os-list.json", other)
    assert result.returncode == 1 and "not those of" in result.stderr
