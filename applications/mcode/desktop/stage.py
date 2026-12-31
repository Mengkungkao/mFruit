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
    shutil.copy2(HERE / "mcode", dest)
    # The desktop uses the QR encoder for pairing. The Whisplay screen,
    # daemon and SDK, and the standalone launch modes stay upstream.
    app = dest / "app"
    (app / "lcd").mkdir(parents=True)
    for name in ("__init__.py", "studio.py", "paths.py", "lcd/__init__.py", "lcd/qr.py"):
        shutil.copy2(source / name, app / name)
    for name in ("ai", "core", "hardware", "projects", "toolchains", "voice", "web"):
        shutil.copytree(source / name, app / name,
                        ignore=shutil.ignore_patterns("__pycache__", "*.pyc"))
    static = app / "web/static"
    shutil.copytree(HERE / "static", static, dirs_exist_ok=True)
    index = static / "index.html"
    page = index.read_text()
    # Load the desktop presentation after mCode's own controls and mobile layout.
    for tag, asset in (("</head>", '<link rel="stylesheet" href="/static/mfruit.css">'),
                       ("</body>", '<script src="/static/mfruit.js"></script>')):
        if page.count(tag) != 1:
            raise ValueError(f"Expected one {tag} in mCode's index.html")
        page = page.replace(tag, asset + "\n" + tag)
    index.write_text(page)


def archive(source, out):
    metadata = runpy.run_path(str(source / "__init__.py"))
    manifest = {
        "id": "org.mfruitos.MCode",
        "name": metadata["APP_NAME"],
        "version": metadata["VERSION"],
        "description": "Build, upload and monitor firmware with mCode Studio and AI Engineer.",
        "category": "coding",
        "entrypoint": "mcode",
        "icon": "app/web/static/icon.svg",
        "permissions": ["files", "usb-serial", "network", "microphone"],
        "minimum_os_version": "0.1",
        "supported_editions": ["desktop"],
        "supported_boards": ["raspberry-pi-4"],
        # WebServer tries the next nine ports if its first choice is busy.
        "network_ports": [{"port": n, "protocol": "tcp"} for n in range(8765, 8775)],
    }
    out.mkdir(parents=True, exist_ok=True)
    path = out / f"mcode-{manifest['version']}.mfruitapp"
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
    parser.add_argument("--app", type=Path, default=HERE.parent / "upstream/app")
    parser.add_argument("--archive", action="store_true", help="write a .mfruitapp in the destination")
    args = parser.parse_args()
    if not (args.app / "studio.py").is_file():
        parser.error("fetch mCode with git submodule update --init applications/mcode/upstream")
    (archive if args.archive else stage)(args.app, args.destination)
