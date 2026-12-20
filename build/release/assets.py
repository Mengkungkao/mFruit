#!/usr/bin/env python3
"""Make the files of an mFruit OS release from an image that build/image.sh
made and tests/image/check-image.sh checked.

    build/release/assets.py --tag v0.1.0 build/out/image build/out/release

The tag is v<major>.<minor>.<patch>, and <major>.<minor> must be the image's
VERSION_ID. The folder gets:

    mfruitos-0.1-pi4-arm64.img.xz           the image
    mfruitos-0.1-pi4-arm64.img.xz.sha256    its SHA-256, for sha256sum -c
    mfruitos-0.1-pi4-arm64.packages.txt     every package in it, with its version
    os-list.json                            the Raspberry Pi Imager list
    release-notes.md                        a draft of the release notes

A patch release keeps its patch number in the name: mfruitos-0.1.1-pi4-...
The board in the name comes from the hardware profile's Imager tag.
"""

import argparse
import hashlib
import json
import os
import re
import shutil
import subprocess
import sys
from pathlib import Path

TOP = Path(__file__).resolve().parent.parent.parent
OS_LIST = TOP / "build/imager/os-list.py"
PROFILES = TOP / "hardware/profiles"
BRANDING = TOP / "packages/mfruitos-branding/os-release"
LIST_URL = "https://mengkungkao.github.io/mFruit/imager/os-list.json"
TAG = re.compile(r"v(\d+)\.(\d+)\.(\d+)")


def fail(message):
    print(f"assets.py: {message}", file=sys.stderr)
    sys.exit(1)


def one(folder, pattern):
    found = sorted(folder.glob(pattern))
    if len(found) != 1:
        fail(f"want one {pattern} in {folder}, found {len(found)}")
    return found[0]


def os_release(path):
    fields = {}
    for line in path.read_text().splitlines():
        key, sep, value = line.partition("=")
        if sep:
            fields[key] = value.strip('"')
    return fields


def packages(info):
    """name, version and architecture of each installed package, from the
    dpkg -l listing in pi-gen's .info file."""
    rows = []
    for line in info.read_text().splitlines():
        fields = line.split()
        if len(fields) >= 4 and fields[0] == "ii":
            rows.append((fields[1].split(":")[0], fields[2], fields[3]))
    if not rows:
        fail(f"{info} lists no installed package")
    return rows


def sha256(path):
    digest = hashlib.sha256()
    with open(path, "rb") as file:
        while chunk := file.read(1 << 20):
            digest.update(chunk)
    return digest.hexdigest()


def board(profile):
    """The board's short name, from its Imager tag (pi4-64bit gives pi4), and
    its name."""
    path = PROFILES / profile / "imager.json"
    if not path.is_file():
        fail(f"{path} not found")
    device = json.loads(path.read_text())
    tags = [tag for tag in device["tags"] if tag.endswith("-64bit")]
    if not tags:
        fail(f"{path} has no 64-bit Imager tag")
    return tags[0].removesuffix("-64bit"), device["name"]


def notes(tag, name, release, image, rows, size, digest, previous, repo, board_name):
    mfruitos = [f"- `{package}` {version}" for package, version, _ in rows if package.startswith("mfruitos-")]
    kernel = image.get("kernel_version", "?")
    changes = f"https://github.com/{repo}/compare/{previous}...{tag}" if previous else None
    lines = [
        f"# {release['PRETTY_NAME']}",
        "",
        "_Draft written by the release workflow: edit it before telling anyone._",
        "",
        f"mFruit OS {release['VERSION_ID']} for Raspberry Pi, built on Raspberry Pi OS Lite and "
        f"Debian {image.get('debian_version', '?')}, with no desktop.",
        "",
        "## Install",
        "",
        "Add the mFruit OS list to Raspberry Pi Imager (**App Options** > **Content Repository** > "
        "**Use custom URL**):",
        "",
        "```",
        LIST_URL,
        "```",
        "",
        f"Then pick **{release['NAME']} {release['VERSION_ID']} (64-bit)**. Or download `{name}` below "
        "and write it with Imager's **Use custom**.",
        "",
        "## This image",
        "",
        f"- `{name}`: {size / 1e6:.0f} MB, {image['extract_size'] / 1e9:.1f} GB unpacked",
        f"- SHA-256: `{digest}`",
        f"- Released {image['release_date']}, kernel {kernel}",
        f"- {len(rows)} packages: see `{name.removesuffix('.img.xz')}.packages.txt`",
        "",
        "mFruit OS packages:",
        "",
        *mfruitos,
        "",
        "## Changes",
        "",
        f"See {changes}." if changes else "The first release.",
        "",
        "## Known limits",
        "",
        f"- Made for {board_name}. Other boards are not tested.",
        "- Console only: no desktop, login screen or settings app yet.",
        "",
    ]
    return "\n".join(lines)


def previous_tag(tag):
    result = subprocess.run(
        ["git", "-C", str(TOP), "describe", "--tags", "--abbrev=0", "--match", "v[0-9]*", f"{tag}^"],
        capture_output=True, text=True,
    )
    return result.stdout.strip() if result.returncode == 0 else None


def main():
    parser = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    parser.add_argument("--tag", required=True, help="the release tag, v<major>.<minor>.<patch>")
    parser.add_argument("--repo", default=os.environ.get("GITHUB_REPOSITORY", "Mengkungkao/mFruit"),
                        help="owner/name of the GitHub repository")
    parser.add_argument("--profile", default="raspberry-pi-4", help="the hardware profile the image is for")
    parser.add_argument("--previous", help="the tag of the release before (default: from git)")
    parser.add_argument("--check-tag", action="store_true",
                        help="only check the tag against mfruitos-branding's os-release, before a build")
    parser.add_argument("images", type=Path, nargs="?", help="the folder build/image.sh wrote")
    parser.add_argument("out", type=Path, nargs="?", help="the folder to write the release files to")
    args = parser.parse_args()

    match = TAG.fullmatch(args.tag)
    if not match:
        fail(f"{args.tag} is not v<major>.<minor>.<patch>")
    major, minor, patch = match.groups()
    if args.check_tag:
        # Before the build: the version mfruitos-branding at this commit gives.
        branding = os_release(BRANDING).get("VERSION_ID")
        if branding != f"{major}.{minor}":
            fail(f"tag {args.tag} is not the version in {BRANDING.relative_to(TOP)}, {branding}")
        print(f"assets.py: {args.tag} is mFruit OS {branding}")
        return
    if args.images is None or args.out is None:
        parser.error("the image folder and the output folder are needed")
    release = os_release(one(args.images, "os-release"))
    if release.get("VERSION_ID") != f"{major}.{minor}":
        fail(f"tag {args.tag} is not the image's version, {release.get('VERSION_ID')}")
    version = f"{major}.{minor}" if patch == "0" else f"{major}.{minor}.{patch}"

    xz = one(args.images, "*.img.xz")
    os_json = one(args.images, "*.os.json")
    image = json.loads(os_json.read_text())
    if image["image_filename"] != xz.name:
        fail(f"{os_json.name} describes {image['image_filename']}, not {xz.name}")
    rows = packages(one(args.images, "*.info"))

    short, board_name = board(args.profile)
    stem = f"mfruitos-{version}-{short}-arm64"
    name = f"{stem}.img.xz"
    args.out.mkdir(parents=True, exist_ok=True)
    target = args.out / name
    shutil.copyfile(xz, target)
    size, digest = target.stat().st_size, sha256(target)
    if (size, digest) != (image["image_download_size"], image["image_download_sha256"]):
        fail(f"{xz.name} is not the image {os_json.name} describes")
    (args.out / f"{name}.sha256").write_text(f"{digest}  {name}\n")
    (args.out / f"{stem}.packages.txt").write_text(
        "".join(f"{package}\t{version_}\t{arch}\n" for package, version_, arch in rows))

    url = f"https://github.com/{args.repo}/releases/download/{args.tag}/{name}"
    listing = subprocess.run(
        [sys.executable, str(OS_LIST), "make", "--os-json", str(os_json), "--url", url,
         "--os-release", str(args.images / "os-release"), "--profile", args.profile],
        capture_output=True, text=True,
    )
    if listing.returncode != 0:
        fail(f"os-list.py make failed:\n{listing.stderr}")
    (args.out / "os-list.json").write_text(listing.stdout)

    previous = args.previous if args.previous is not None else previous_tag(args.tag)
    (args.out / "release-notes.md").write_text(
        notes(args.tag, name, release, image, rows, size, digest, previous, args.repo, board_name))
    print(f"assets.py: {args.out}: {name} ({digest}), {len(rows)} packages, os-list.json, release-notes.md")


if __name__ == "__main__":
    main()
