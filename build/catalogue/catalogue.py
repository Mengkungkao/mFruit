#!/usr/bin/python3
"""Make mFruit OS's catalogue of apps from the files in catalogue/.

    catalogue.py --mfruit-app PROGRAM --made TIME [--published FILE|URL] FOLDER

Every FOLDER/<id>.json names an app's file: {"url": "https://...", "sha256":
"..."}. Each is fetched, compared with its checksum, and read with `mfruit-app
manifest`, which checks it as a device would and runs nothing of it. The
catalogue goes to standard output; build/archive/publish.sh signs it.

TIME is when it was made, in UTC (2027-01-01T12:00:00Z): a device never goes
back to an older one. --published is the signed catalogue that devices have
now: an app there may not get an older version, or another file for the same
version, which no device would install.
"""

import argparse
import base64
import hashlib
import json
import posixpath
import re
import subprocess
import sys
import tarfile
import tempfile
import urllib.error
import urllib.parse
import urllib.request
from pathlib import Path

PROFILES = Path(__file__).resolve().parents[2] / "hardware" / "profiles"
SCHEMES = ("https",)
MAX_SIZE = 500 * 1000 * 1000
# The catalogue is fetched whole by every device.
MAX_ICON = 64 * 1024
TIME = r"\d{4}-\d\d-\d\dT\d\d:\d\d:\d\dZ"


class Wrong(Exception):
    """What a pull request has to change, in words for its author."""


class OnlyAllowedSchemes(urllib.request.HTTPRedirectHandler):
    def redirect_request(self, request, fp, code, message, headers, url):
        check_url(url)
        return super().redirect_request(request, fp, code, message, headers, url)


def check_url(url):
    parts = urllib.parse.urlsplit(url)
    if parts.scheme not in SCHEMES or not parts.hostname or parts.username or not re.fullmatch(r"[!-~]+", url):
        raise Wrong(f"{url!r} is not an https:// address")


def fetch(url, file):
    """Writes what is at url to file; returns its size and SHA-256."""
    check_url(url)
    size, checksum = 0, hashlib.sha256()
    try:
        with urllib.request.build_opener(OnlyAllowedSchemes).open(url, timeout=60) as reply:
            while block := reply.read(1 << 20):
                size += len(block)
                if size > MAX_SIZE:
                    raise Wrong(f"{url} is larger than {MAX_SIZE // 1000000} MB")
                checksum.update(block)
                file.write(block)
    except OSError as error:
        raise Wrong(f"cannot fetch {url}: {error}") from error
    file.flush()
    return size, checksum.hexdigest()


def read_entry(path):
    try:
        entry = json.loads(path.read_text())
    except ValueError as error:
        raise Wrong(f"it is not JSON: {error}") from error
    if not isinstance(entry, dict) or set(entry) != {"url", "sha256"} or \
            not all(isinstance(value, str) for value in entry.values()):
        raise Wrong('it is to have "url" and "sha256", two texts, and nothing else')
    if not re.fullmatch(r"[0-9a-f]{64}", entry["sha256"]):
        raise Wrong('"sha256" is not one: sha256sum <file> prints it')
    return entry


def read_icon(package, name):
    """The app's picture for who has not installed it, or None: mFruit Store
    then shows the app's first letter."""
    try:
        with tarfile.open(package) as tar:
            for member in tar:
                if member.isfile() and posixpath.normpath(member.name) == name:
                    if member.size > MAX_ICON:
                        break
                    return base64.b64encode(tar.extractfile(member).read()).decode()
    except tarfile.TarError:
        pass  # packed in a way that only mfruit-app reads
    print(f"{name} is not in the catalogue: it is larger than {MAX_ICON // 1024} KB, or cannot be read",
          file=sys.stderr)
    return None


def make_app(path, program):
    entry = read_entry(path)
    with tempfile.NamedTemporaryFile(suffix=".mfruitapp") as file:
        size, sha256 = fetch(entry["url"], file)
        if sha256 != entry["sha256"]:
            raise Wrong(f"the file at {entry['url']} has the SHA-256 {sha256}, not {entry['sha256']}")
        result = subprocess.run([program, "manifest", file.name], capture_output=True, text=True)
        if result.returncode != 0:
            raise Wrong(result.stderr.strip().removeprefix("mfruit-app: "))
        manifest = json.loads(result.stdout)
        icon = read_icon(file.name, manifest["icon"])
    if path.name != f"{manifest['id']}.json":
        raise Wrong(f"it is to be called {manifest['id']}.json, after the app's ID")
    for board in manifest["supported_boards"]:
        if not (PROFILES / board).is_dir():
            raise Wrong(f"mFruit OS does not run on a board called {board}")
    app = {"manifest": manifest, "url": entry["url"], "sha256": sha256, "size": size}
    return {**app, "icon": icon} if icon else app


def version(app):
    numbers = [int(part) for part in app["manifest"]["version"].split(".")]
    return numbers + [0] * (3 - len(numbers))


def compare(app, published):
    """Whether devices would take the app in the place of the published one."""
    name, old = app["manifest"]["version"], published["manifest"]["version"]
    if version(app) < version(published):
        raise Wrong(f"version {name} is older than {old}, which is in the catalogue")
    if version(app) == version(published) and app["sha256"] != published["sha256"]:
        raise Wrong(f"version {name} is in the catalogue already, as another file: give this one a new version")


def read_published(source):
    """The apps in a signed catalogue. Its signature is not checked: nothing of
    it is used but to compare with."""
    if source is None:
        return {}
    if source.startswith(("https://", "http://")):
        try:
            with urllib.request.urlopen(source, timeout=60) as reply:
                text = reply.read().decode()
        except urllib.error.HTTPError as error:
            if error.code == 404:
                return {}
            raise
    else:
        text = Path(source).read_text()
    signed = re.search(r"-----BEGIN PGP SIGNED MESSAGE-----\n.*?\n\n(.*)\n-----BEGIN PGP SIGNATURE-----", text, re.S)
    return {app["manifest"]["id"]: app for app in json.loads(signed.group(1))["apps"]}


def make(folder, program, made, published):
    apps, errors = [], []
    for path in sorted(folder.iterdir()):
        if path.name == "README.md":
            continue
        try:
            if path.suffix != ".json" or not path.is_file():
                raise Wrong("there is to be nothing but <ID of an app>.json here")
            app = make_app(path, program)
            if app["manifest"]["id"] in published:
                compare(app, published[app["manifest"]["id"]])
            apps.append(app)
            print(f"{path.name}: {app['manifest']['name']} {app['manifest']['version']}", file=sys.stderr)
        except Wrong as error:
            errors.append(f"{path.name}: {error}")
    return {"format": 1, "made": made, "apps": apps}, errors


def main(arguments=None):
    parser = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    parser.add_argument("--mfruit-app", required=True, metavar="PROGRAM")
    parser.add_argument("--made", required=True, metavar="TIME")
    parser.add_argument("--published", metavar="FILE|URL")
    parser.add_argument("folder", type=Path)
    args = parser.parse_args(arguments)
    if not re.fullmatch(TIME, args.made):
        parser.error("--made is a time in UTC, such as 2027-01-01T12:00:00Z")
    catalogue, errors = make(args.folder, args.mfruit_app, args.made, read_published(args.published))
    for error in errors:
        print(f"error: {error}", file=sys.stderr)
    if errors:
        return 1
    # Signed as text: one that any program reads alike.
    print(json.dumps(catalogue, indent=1, sort_keys=True))
    return 0


if __name__ == "__main__":
    sys.exit(main())
