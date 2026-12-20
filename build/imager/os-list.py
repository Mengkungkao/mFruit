#!/usr/bin/env python3
"""Make and check the Raspberry Pi Imager repository list of mFruit OS.

    os-list.py make --os-json FILE --url URL [options] > os-list.json
        Write the list for one image. FILE is the .os.json that pi-gen writes
        beside the image: its sizes, SHA-256 sums and date go into the list.
        URL is where the image can be downloaded.
    os-list.py check FILE [--image IMAGE]
        Check a list as Imager reads it. With --image, also check that the
        sizes and SHA-256 sums in the list are those of IMAGE (an .img.xz).

Imager reads the boards it offers from "imager"/"devices" and shows an image
for a board when one of the image's "devices" tags is one of the board's
"tags". The boards come from hardware/profiles/*/imager.json. Imager's own
settings (user, Wi-Fi, SSH, locale) are written for cloud-init, as for
Raspberry Pi OS Lite: "init_format" is "cloudinit-rpi".
"""

import argparse
import hashlib
import json
import lzma
import re
import sys
from pathlib import Path

TOP = Path(__file__).resolve().parent.parent.parent
PROFILES = TOP / "hardware/profiles"
OS_RELEASE = TOP / "packages/mfruitos-branding/os-release"
SITE = "https://mengkungkao.github.io/mFruit/"
ICON = SITE + "imager/mfruitos.png"
INIT_FORMAT = "cloudinit-rpi"

SHA256 = re.compile(r"[0-9a-f]{64}")
DATE = re.compile(r"\d{4}-\d{2}-\d{2}")
OS_FIELDS = {
    "name": str,
    "description": str,
    "icon": str,
    "url": str,
    "extract_size": int,
    "extract_sha256": str,
    "image_download_size": int,
    "image_download_sha256": str,
    "release_date": str,
    "init_format": str,
    "devices": list,
}
KINDS = {str: "a string", int: "a whole number", list: "a list"}
DEVICE_FIELDS = {
    "name": str,
    "tags": list,
    "icon": str,
    "description": str,
    "matching_type": str,
    "capabilities": list,
}


def fail(message):
    print(f"os-list.py: {message}", file=sys.stderr)
    sys.exit(1)


def os_release(path):
    fields = {}
    for line in Path(path).read_text().splitlines():
        key, sep, value = line.partition("=")
        if sep:
            fields[key] = value.strip('"')
    return fields


def boards(names):
    if names:
        paths = [PROFILES / name / "imager.json" for name in names]
    else:
        paths = sorted(PROFILES.glob("*/imager.json"))
    if not paths:
        fail(f"no hardware profile in {PROFILES} has an imager.json")
    devices = []
    for path in paths:
        if not path.is_file():
            fail(f"{path} not found")
        devices.append(json.loads(path.read_text()))
    return devices


def make(args):
    image = json.loads(Path(args.os_json).read_text())
    release = os_release(args.os_release)
    devices = boards(args.profile)
    if len(devices) == 1:
        devices[0]["default"] = True
    tags = [tag for device in devices for tag in device["tags"]]
    board_names = " and ".join(device["name"] for device in devices)
    entry = {
        "name": f"{release['NAME']} {release['VERSION_ID']} (64-bit)",
        "description": (
            f"{release['NAME']} {release['VERSION']}: Debian Trixie with the Raspberry Pi kernel "
            f"and firmware, no desktop. For {board_names}."
        ),
        "icon": args.icon,
        "url": args.url,
        "extract_size": image["extract_size"],
        "extract_sha256": image["extract_sha256"],
        "image_download_size": image["image_download_size"],
        "image_download_sha256": image["image_download_sha256"],
        "release_date": image["release_date"],
        "init_format": INIT_FORMAT,
        "devices": tags,
    }
    listing = {"imager": {"devices": devices}, "os_list": [entry]}
    errors = problems(listing)
    if errors:
        fail("the list would not work in Imager:\n  " + "\n  ".join(errors))
    json.dump(listing, sys.stdout, indent=2)
    print()


def typed(item, fields, where, errors):
    for name, kind in fields.items():
        if name not in item:
            errors.append(f"{where}: no {name}")
        elif not isinstance(item[name], kind) or (kind is int and isinstance(item[name], bool)):
            errors.append(f"{where}: {name} is not {KINDS[kind]}")


def problems(listing):
    errors = []
    if not isinstance(listing, dict):
        return ["the list is not a JSON object"]
    devices = listing.get("imager", {}).get("devices") if isinstance(listing.get("imager"), dict) else None
    if not isinstance(devices, list) or not devices:
        errors.append('no "imager"/"devices": Imager offers no board to choose')
        devices = []
    tags = set()
    for number, device in enumerate(devices):
        where = f"device {number + 1}"
        if not isinstance(device, dict):
            errors.append(f"{where} is not an object")
            continue
        typed(device, DEVICE_FIELDS, where, errors)
        if device.get("matching_type") not in ("inclusive", "exclusive"):
            errors.append(f"{where}: matching_type is not inclusive or exclusive")
        tags.update(tag for tag in device.get("tags", []) if isinstance(tag, str))
    entries = listing.get("os_list")
    if not isinstance(entries, list) or not entries:
        return errors + ['no "os_list"']
    for number, entry in enumerate(entries):
        where = f"image {number + 1}"
        if not isinstance(entry, dict):
            errors.append(f"{where} is not an object")
            continue
        typed(entry, OS_FIELDS, where, errors)
        if not str(entry.get("url", "")).startswith("https://"):
            errors.append(f"{where}: url is not https")
        if not str(entry.get("icon", "")).startswith("https://"):
            errors.append(f"{where}: icon is not https")
        for name in ("extract_sha256", "image_download_sha256"):
            if not SHA256.fullmatch(str(entry.get(name, ""))):
                errors.append(f"{where}: {name} is not a SHA-256 sum")
        if not DATE.fullmatch(str(entry.get("release_date", ""))):
            errors.append(f"{where}: release_date is not YYYY-MM-DD")
        if entry.get("init_format") != INIT_FORMAT:
            errors.append(f"{where}: init_format is not {INIT_FORMAT}: Imager's settings would not reach cloud-init")
        shown = [tag for tag in entry.get("devices", []) if tag in tags]
        if not shown:
            errors.append(f"{where}: none of its devices is a board's tag, so no board shows it")
    return errors


def digest(path):
    """Size and SHA-256 of the file, and of what it unpacks to."""
    packed, unpacked = hashlib.sha256(), hashlib.sha256()
    packed_size = unpacked_size = 0
    decompressor = lzma.LZMADecompressor()
    with open(path, "rb") as image:
        while chunk := image.read(1 << 20):
            packed.update(chunk)
            packed_size += len(chunk)
            data = decompressor.decompress(chunk)
            unpacked.update(data)
            unpacked_size += len(data)
    if not decompressor.eof:
        fail(f"{path} ends before its xz stream does")
    return packed_size, packed.hexdigest(), unpacked_size, unpacked.hexdigest()


def check(args):
    try:
        listing = json.loads(Path(args.file).read_text())
    except (OSError, ValueError) as error:
        fail(f"{args.file}: {error}")
    errors = problems(listing)
    if not errors and args.image:
        size, sha, extract_size, extract_sha = digest(args.image)
        entry = listing["os_list"][0]
        found = (entry["image_download_size"], entry["image_download_sha256"],
                 entry["extract_size"], entry["extract_sha256"])
        if found != (size, sha, extract_size, extract_sha):
            errors.append(f"the sizes and sums are not those of {args.image}")
    if errors:
        fail(f"{args.file}:\n  " + "\n  ".join(errors))
    print(f"os-list.py: {args.file}: ok" + (f", matches {args.image}" if args.image else ""))


def main():
    parser = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    commands = parser.add_subparsers(dest="command", required=True)
    maker = commands.add_parser("make", help="write the list for one image")
    maker.add_argument("--os-json", required=True, help="the .os.json pi-gen wrote beside the image")
    maker.add_argument("--url", required=True, help="where the image can be downloaded")
    maker.add_argument("--icon", default=ICON, help=f"the image's icon (default: {ICON})")
    maker.add_argument("--os-release", default=OS_RELEASE, help="the image's os-release, for its name")
    maker.add_argument("--profile", action="append",
                       help="hardware profile the image is for (default: every profile with an imager.json)")
    checker = commands.add_parser("check", help="check a list as Imager reads it")
    checker.add_argument("file")
    checker.add_argument("--image", help="the .img.xz the list describes")
    args = parser.parse_args()
    if args.command == "make":
        make(args)
    else:
        check(args)


if __name__ == "__main__":
    main()
