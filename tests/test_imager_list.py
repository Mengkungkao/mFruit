"""Tests for the Raspberry Pi Imager list (build/imager/os-list.py) and its
place on the archive site."""

import hashlib
import json
import lzma
import re
import struct
import subprocess
import sys
from pathlib import Path

import pytest

TOP = Path(__file__).resolve().parent.parent
OS_LIST = TOP / "build/imager/os-list.py"
SITE = TOP / "build/archive/site"
SOURCES = TOP / "packages/mfruitos-archive/apt/mfruitos.sources"
LIST_URL = "https://mengkungkao.github.io/mFruit/imager/os-list.json"
IMAGE_URL = "https://github.com/Mengkungkao/mFruit/releases/download/v0.1.0/mfruitos-0.1-pi4-arm64.img.xz"


def run(*args, check=True):
    result = subprocess.run([sys.executable, OS_LIST, *map(str, args)], capture_output=True, text=True)
    if check and result.returncode != 0:
        raise AssertionError(f"os-list.py {' '.join(map(str, args))} failed:\n{result.stdout}\n{result.stderr}")
    return result


def image(tmp_path, data=b"mFruit OS\0" * 4096):
    """A small .img.xz and the .os.json pi-gen would write beside it."""
    path = tmp_path / "image_2026-12-20-mfruitos.img.xz"
    path.write_bytes(lzma.compress(data))
    packed = path.read_bytes()
    info = {
        "image_filename": path.name,
        "release_date": "2026-12-20",
        "extract_size": len(data),
        "extract_sha256": hashlib.sha256(data).hexdigest(),
        "image_download_size": len(packed),
        "image_download_sha256": hashlib.sha256(packed).hexdigest(),
        "kernel_version": "6.18.65",
        "debian_version": "13 (trixie)",
    }
    os_json = tmp_path / "2026-12-20-mfruitos.os.json"
    os_json.write_text(json.dumps(info))
    return path, os_json, info


def make(tmp_path, *extra):
    path, os_json, info = image(tmp_path)
    listing = json.loads(run("make", "--os-json", os_json, "--url", IMAGE_URL, *extra).stdout)
    return path, listing, info


def write(tmp_path, listing):
    path = tmp_path / "os-list.json"
    path.write_text(json.dumps(listing))
    return path


def imager_filter(os_list, tags, inclusive):
    """What Imager shows for a board: filterOsListWithHWTags in imagewriter.cpp."""
    shown = []
    for entry in os_list:
        if "devices" in entry:
            if any(tag in tags for tag in entry["devices"]):
                shown.append(entry)
        elif inclusive:
            shown.append(entry)
    return shown


def test_list_for_one_image(tmp_path):
    _, listing, info = make(tmp_path)
    (entry,) = listing["os_list"]
    assert entry == {
        "name": "mFruit OS 0.1 (64-bit)",
        "description": "mFruit OS 0.1 (Acerola): Debian Trixie with the Raspberry Pi kernel and firmware, "
                       "no desktop. For Raspberry Pi 4.",
        "icon": "https://mengkungkao.github.io/mFruit/imager/mfruitos.png",
        "url": IMAGE_URL,
        "extract_size": info["extract_size"],
        "extract_sha256": info["extract_sha256"],
        "image_download_size": info["image_download_size"],
        "image_download_sha256": info["image_download_sha256"],
        "release_date": "2026-12-20",
        "init_format": "cloudinit-rpi",
        "devices": ["pi4-64bit"],
    }


def test_boards_come_from_the_hardware_profiles(tmp_path):
    _, listing, _ = make(tmp_path)
    profile = json.loads((TOP / "hardware/profiles/raspberry-pi-4/imager.json").read_text())
    assert listing["imager"]["devices"] == [dict(profile, default=True)]
    assert set(listing["imager"]) == {"devices"}, "latest_version or url would make Imager offer updates of itself"


def test_every_board_shows_the_image(tmp_path):
    _, listing, _ = make(tmp_path)
    for device in listing["imager"]["devices"]:
        shown = imager_filter(listing["os_list"], device["tags"], device["matching_type"] == "inclusive")
        assert shown == listing["os_list"], device["name"]


def test_check_accepts_the_list_and_its_image(tmp_path):
    path, listing, _ = make(tmp_path)
    file = write(tmp_path, listing)
    assert run("check", file).stdout.strip().endswith(": ok")
    assert "matches" in run("check", file, "--image", path).stdout


def test_check_finds_another_image(tmp_path):
    _, listing, _ = make(tmp_path)
    other = tmp_path / "other"
    other.mkdir()
    path, _, _ = image(other, b"another image\0" * 4096)
    result = run("check", write(tmp_path, listing), "--image", path, check=False)
    assert result.returncode == 1 and "not those of" in result.stderr


@pytest.mark.parametrize("change, message", [
    (lambda l: l.pop("imager"), "Imager offers no board"),
    (lambda l: l["imager"]["devices"].clear(), "Imager offers no board"),
    (lambda l: l["os_list"][0].update(devices=["pi5-64bit"]), "no board shows it"),
    (lambda l: l["os_list"][0].update(init_format="systemd"), "would not reach cloud-init"),
    (lambda l: l["os_list"][0].update(url="http://example.com/a.img.xz"), "url is not https"),
    (lambda l: l["os_list"][0].update(extract_sha256="abc"), "extract_sha256 is not a SHA-256"),
    (lambda l: l["os_list"][0].update(extract_size="3"), "extract_size is not a whole number"),
    (lambda l: l["os_list"][0].update(release_date="20 Dec 2026"), "release_date is not"),
    (lambda l: l["os_list"][0].pop("image_download_sha256"), "no image_download_sha256"),
    (lambda l: l["imager"]["devices"][0].update(matching_type="any"), "matching_type"),
])
def test_check_refuses_a_list_imager_would_get_wrong(tmp_path, change, message):
    _, listing, _ = make(tmp_path)
    change(listing)
    result = run("check", write(tmp_path, listing), check=False)
    assert result.returncode == 1 and message in result.stderr, result.stderr


def test_make_refuses_a_profile_that_does_not_exist(tmp_path):
    _, os_json, _ = image(tmp_path)
    result = run("make", "--os-json", os_json, "--url", IMAGE_URL, "--profile", "no-such-board", check=False)
    assert result.returncode == 1 and "not found" in result.stderr


def test_icon_is_on_the_archive_site():
    icon = SITE / "imager/mfruitos.png"
    data = icon.read_bytes()
    assert data[:8] == b"\x89PNG\r\n\x1a\n"
    width, height = struct.unpack(">II", data[16:24])
    assert (width, height) == (80, 80)
    # The URL in the list is where GitHub Pages serves this file.
    uris = re.search(r"^URIs: (\S+)$", SOURCES.read_text(), re.M).group(1)
    source = OS_LIST.read_text()
    assert f'SITE = "{uris}"' in source
    assert 'ICON = SITE + "imager/mfruitos.png"' in source


def test_pages_give_the_list_address():
    uris = re.search(r"^URIs: (\S+)$", SOURCES.read_text(), re.M).group(1)
    assert LIST_URL == uris + "imager/os-list.json"
    for page in (TOP / "docs/install.md", SITE / "index.html"):
        assert LIST_URL in page.read_text(), page
