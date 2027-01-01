#!/usr/bin/python3
"""Check an mFruit OS APT archive the way APT reads it.

    check-archive.py [--keyring FILE] [--suite SUITE]... [--expect SUITE/SOURCE/VERSION]... ROOT

ROOT is the archive's top directory, or its https:// URL. For every suite in
dists/, the check fails unless:

  - InRelease and Release.gpg are signed by a key in --keyring, if given;
  - every index that InRelease lists has the size and SHA-256 it lists;
  - every file that Packages and Sources name has its size and SHA-256;
  - the source package of every binary package, at the version it was built
    from, is in the same suite's Sources ("publish the source package for
    every binary package");
  - each --expect source package is in its suite at that version.

The catalogue of apps, if there is one, must be signed by such a key too.

For a directory it also fails if a file in pool/ belongs to no suite, if a
file is larger than GitHub Pages allows, or if the archive is larger than
GitHub Pages suits.
"""

import argparse
import gzip
import hashlib
import json
import os
import re
import subprocess
import sys
import tempfile
import urllib.error
import urllib.request

MiB = 1024 * 1024
MAX_FILE = 100 * MiB  # GitHub refuses files above 100 MB.
MAX_TOTAL = 1024 * MiB  # GitHub Pages sites should stay below 1 GB.
WARN_TOTAL = 800 * MiB


class Archive:
    def __init__(self, root):
        self.root = root.rstrip("/")
        self.remote = root.startswith(("https://", "http://"))

    def read(self, path):
        if self.remote:
            with urllib.request.urlopen(f"{self.root}/{path}", timeout=60) as reply:
                return reply.read()
        with open(os.path.join(self.root, path), "rb") as f:
            return f.read()

    def exists(self, path):
        if self.remote:
            request = urllib.request.Request(f"{self.root}/{path}", method="HEAD")
            try:
                with urllib.request.urlopen(request, timeout=60):
                    return True
            except urllib.error.HTTPError as error:
                if error.code == 404:
                    return False
                raise
        return os.path.isfile(os.path.join(self.root, path))

    def suites(self):
        if self.remote:
            raise SystemExit("for a URL, name the suites with --suite")
        return sorted(os.listdir(os.path.join(self.root, "dists")))


def stanzas(text):
    """Parse deb822 text into a list of dicts. Continuation lines are kept."""
    result, fields, key = [], {}, None
    for line in text.splitlines():
        if not line.strip():
            if fields:
                result.append(fields)
            fields, key = {}, None
        elif line[0] in " \t":
            fields[key] += "\n" + line[1:]
        else:
            key, _, value = line.partition(":")
            fields[key] = value.strip()
    if fields:
        result.append(fields)
    return result


def signed_text(inrelease):
    """The signed text of a clearsigned file, as GnuPG checks it."""
    lines = inrelease.decode().splitlines()
    if not lines or lines[0] != "-----BEGIN PGP SIGNED MESSAGE-----":
        raise ValueError("InRelease is not clearsigned")
    start = lines.index("") + 1
    end = lines.index("-----BEGIN PGP SIGNATURE-----")
    body = [line[2:] if line.startswith("- ") else line for line in lines[start:end]]
    return "\n".join(body) + "\n"


def checksums(field):
    """Lines of "sha256 size name" from a Checksums-Sha256 or SHA256 field."""
    for line in field.splitlines():
        parts = line.split()
        if len(parts) == 3:
            yield parts[0], int(parts[1]), parts[2]


def source_of(binary):
    """(source name, source version) that a Packages stanza was built from."""
    source = binary.get("Source", binary["Package"])
    match = re.fullmatch(r"(\S+) \((\S+)\)", source)
    if match:
        return match.group(1), match.group(2)
    return source, binary["Version"]


def verify_signatures(archive, suite, keyring, errors):
    with tempfile.TemporaryDirectory() as tmp:
        files = {}
        for name in ("InRelease", "Release", "Release.gpg"):
            files[name] = os.path.join(tmp, name)
            with open(files[name], "wb") as f:
                f.write(archive.read(f"dists/{suite}/{name}"))
        checks = [
            ["gpgv", "--keyring", keyring, files["InRelease"]],
            ["gpgv", "--keyring", keyring, files["Release.gpg"], files["Release"]],
        ]
        for command in checks:
            result = subprocess.run(command, capture_output=True, text=True)
            if result.returncode != 0:
                errors.append(f"{suite}: {' '.join(command[3:])} has no good signature:\n{result.stderr}")


def check_catalogue(archive, keyring, errors):
    path = "catalogue/catalogue.json.asc"
    if not archive.exists(path):
        return
    with tempfile.TemporaryDirectory() as tmp:
        signed, text = os.path.join(tmp, "signed"), os.path.join(tmp, "text")
        with open(signed, "wb") as f:
            f.write(archive.read(path))
        result = subprocess.run(["gpgv", "--keyring", keyring, "--output", text, signed], capture_output=True, text=True)
        if result.returncode != 0:
            errors.append(f"{path} has no good signature:\n{result.stderr}")
            return
        with open(text, encoding="utf-8") as f:
            print(f"catalogue: {len(json.load(f)['apps'])} apps")


def check_suite(archive, suite, keyring, errors, referenced, expected=()):
    if keyring:
        verify_signatures(archive, suite, keyring, errors)
    inrelease = archive.read(f"dists/{suite}/InRelease")
    text = signed_text(inrelease)
    if archive.read(f"dists/{suite}/Release").decode() != text:
        errors.append(f"{suite}: Release and InRelease differ")
    release = stanzas(text)[0]

    indexes = {}
    listed = {name for _, _, name in checksums(release.get("SHA256", ""))}
    for sha256, size, name in checksums(release.get("SHA256", "")):
        # reprepro lists an uncompressed index that it does not write. APT
        # then fetches the compressed one.
        compressed = {name + ".gz", name + ".xz"} & listed
        if compressed and not archive.exists(f"dists/{suite}/{name}"):
            continue
        data = archive.read(f"dists/{suite}/{name}")
        if len(data) != size or hashlib.sha256(data).hexdigest() != sha256:
            errors.append(f"{suite}: {name} does not match InRelease")
        indexes[name] = data

    def index(name):
        if name in indexes:
            return indexes[name].decode()
        if name + ".gz" in indexes:
            return gzip.decompress(indexes[name + ".gz"]).decode()
        errors.append(f"{suite}: InRelease does not list {name}")
        return ""

    sources, binaries = {}, []
    for component in release["Components"].split():
        for stanza in stanzas(index(f"{component}/source/Sources")):
            sources[stanza["Package"], stanza["Version"]] = stanza
            for sha256, size, name in checksums(stanza["Checksums-Sha256"]):
                check_file(archive, suite, f"{stanza['Directory']}/{name}", size, sha256, errors, referenced)
        for arch in release["Architectures"].split():
            if arch == "source":
                continue
            for stanza in stanzas(index(f"{component}/binary-{arch}/Packages")):
                binaries.append(stanza)
                check_file(archive, suite, stanza["Filename"], int(stanza["Size"]), stanza["SHA256"], errors, referenced)
    for binary in binaries:
        if source_of(binary) not in sources:
            name, version = source_of(binary)
            errors.append(f"{suite}: {binary['Package']} {binary['Version']} has no source package {name} {version}")
    for name, version in expected:
        if (name, version) not in sources:
            have = sorted(v for n, v in sources if n == name) or ["none"]
            errors.append(f"{suite}: expected {name} {version}, found {', '.join(have)}")
    binary_count = len({(b["Package"], b["Version"]) for b in binaries})
    print(f"{suite}: {binary_count} binary and {len(sources)} source packages")


def check_file(archive, suite, path, size, sha256, errors, referenced):
    referenced.add(path)
    if not archive.exists(path):
        errors.append(f"{suite}: {path} is missing")
        return
    data = archive.read(path)
    if len(data) != size or hashlib.sha256(data).hexdigest() != sha256:
        errors.append(f"{suite}: {path} does not match its index")


def check_tree(root, referenced, errors):
    total = 0
    for directory, _, names in os.walk(root):
        if os.sep + ".git" in directory:
            continue
        for name in names:
            path = os.path.join(directory, name)
            size = os.path.getsize(path)
            total += size
            relative = os.path.relpath(path, root)
            if size > MAX_FILE:
                errors.append(f"{relative} is {size // MiB} MiB: GitHub refuses files above 100 MB")
            if relative.startswith("pool" + os.sep) and relative not in referenced:
                errors.append(f"{relative} is in no suite")
    print(f"archive: {total / MiB:.1f} MiB")
    if total > MAX_TOTAL:
        errors.append("the archive is above 1 GB: remove old packages")
    elif total > WARN_TOTAL:
        print("warning: the archive is above 800 MB; GitHub Pages suits sites below 1 GB", file=sys.stderr)


def main():
    parser = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    parser.add_argument("--keyring", help="binary keyring that must have signed each suite")
    parser.add_argument("--suite", action="append", help="suite to check (default: all in dists/)")
    parser.add_argument(
        "--expect", action="append", default=[], metavar="SUITE/SOURCE/VERSION",
        help="fail unless this source package version is in this suite",
    )
    parser.add_argument("root", help="archive directory or URL")
    args = parser.parse_args()

    archive = Archive(args.root)
    expected = {}
    for item in args.expect:
        suite, name, version = item.split("/", 2)
        expected.setdefault(suite, []).append((name, version))
    errors, referenced = [], set()
    for suite in args.suite or archive.suites():
        check_suite(archive, suite, args.keyring, errors, referenced, expected.pop(suite, ()))
    if args.keyring:
        check_catalogue(archive, args.keyring, errors)
    for suite in expected:
        errors.append(f"{suite} was not checked")
    if not archive.remote:
        check_tree(archive.root, referenced, errors)
    for error in errors:
        print(f"error: {error}", file=sys.stderr)
    return 1 if errors else 0


if __name__ == "__main__":
    sys.exit(main())
