"""Stage the same desktop runtime for APT and for mfruit-app."""

import argparse
import json
from pathlib import Path
import runpy
import shutil
import tarfile
import tempfile

HERE = Path(__file__).resolve().parent


def stage(source, dest):
    dest.mkdir(parents=True, exist_ok=True)
    shutil.copy2(HERE / "mdeveloper", dest)
    shutil.copytree(source, dest / "app", ignore=shutil.ignore_patterns("__pycache__", "*.pyc"))


def archive(source, out):
    metadata = runpy.run_path(str(source / "__init__.py"))
    manifest = {
        "id": "org.mfruitos.MDeveloper",
        "name": metadata["APP_NAME"],
        "version": metadata["VERSION"],
        "description": "Build, upload and monitor firmware with mDeveloper and AI Engineer.",
        "category": "coding",
        "entrypoint": "mdeveloper",
        "icon": "app/web/static/icon.svg",
        "permissions": ["files", "usb-serial", "network", "microphone"],
        "minimum_os_version": "0.1",
        "supported_editions": ["desktop"],
        "supported_boards": ["raspberry-pi-4"],
        # WebServer tries the next nine ports if its first choice is busy.
        "network_ports": [{"port": n, "protocol": "tcp"} for n in range(8785, 8795)],
    }
    out.mkdir(parents=True, exist_ok=True)
    path = out / f"mdeveloper-{manifest['version']}.mfruitapp"
    with tempfile.TemporaryDirectory() as tmp:
        folder = Path(tmp)
        stage(source, folder)
        (folder / "manifest.json").write_text(json.dumps(manifest, indent=2) + "\n")
        with tarfile.open(path, "w:gz") as tar:
            tar.add(folder, arcname=".")
    print(path)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("destination", type=Path)
    parser.add_argument("--app", type=Path, default=HERE.parent / "app")
    parser.add_argument("--archive", action="store_true", help="write a .mfruitapp in the destination")
    args = parser.parse_args()
    if not (args.app / "studio.py").is_file():
        parser.error("Missing mDeveloper sources")
    (archive if args.archive else stage)(args.app, args.destination)
