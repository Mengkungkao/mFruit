#!/usr/bin/env python3
"""Write a minimal wheel, so that a test can pip install a package without
the network:

    make-wheel.py <folder> <name> <version>

The wheel holds one package, <name>, whose __init__.py sets WHEEL = True.
The mfruit-venv tests install it into an environment, and use one named
picamera2 to stand for a copy of Picamera2 from pip.
"""

import base64
import hashlib
import sys
import zipfile
from pathlib import Path


def record_line(path, data):
    digest = base64.urlsafe_b64encode(hashlib.sha256(data).digest()).rstrip(b"=")
    return f"{path},sha256={digest.decode()},{len(data)}"


def make_wheel(folder, name, version):
    dist_info = f"{name}-{version}.dist-info"
    files = {
        f"{name}/__init__.py": b"WHEEL = True\n",
        f"{dist_info}/METADATA": (
            f"Metadata-Version: 2.1\nName: {name}\nVersion: {version}\n"
        ).encode(),
        f"{dist_info}/WHEEL": (
            b"Wheel-Version: 1.0\nGenerator: make-wheel.py\n"
            b"Root-Is-Purelib: true\nTag: py3-none-any\n"
        ),
        f"{dist_info}/top_level.txt": f"{name}\n".encode(),
    }
    record = [record_line(path, data) for path, data in files.items()]
    record.append(f"{dist_info}/RECORD,,")
    files[f"{dist_info}/RECORD"] = ("\n".join(record) + "\n").encode()

    wheel = Path(folder) / f"{name}-{version}-py3-none-any.whl"
    with zipfile.ZipFile(wheel, "w") as archive:
        for path, data in files.items():
            archive.writestr(path, data)
    return wheel


if __name__ == "__main__":
    if len(sys.argv) != 4:
        sys.exit("usage: make-wheel.py <folder> <name> <version>")
    print(make_wheel(*sys.argv[1:]))
