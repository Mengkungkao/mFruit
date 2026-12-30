"""mfruitos-apps as installed on Raspberry Pi OS Lite, in the session test's
container (tests/session/run.sh). What it does is tested by test_apps.py."""

import json
import os
import subprocess
from pathlib import Path

import pytest

pytestmark = pytest.mark.skipif(os.environ.get("MFRUITOS_SESSION_TEST") != "1",
                                reason="runs in tests/session/run.sh's container")


def test_the_command_is_there(tmp_path):
    def run(*command):
        return subprocess.run(command, capture_output=True, text=True, env={"PATH": os.environ["PATH"], "HOME": "/tmp"})

    assert run("mfruit-app", "--version").stdout.startswith("mfruit-app ")
    result = run("setpriv", "--reuid=nobody", "--regid=nogroup", "--clear-groups", "mfruit-app", "list")
    assert (result.returncode, result.stdout) == (0, "No mFruit OS apps are installed.\n"), result.stderr
    assert json.loads(Path("/usr/share/mfruitos/api/manifest.schema.json").read_text())["title"]


def test_root_has_no_apps():
    result = subprocess.run(["mfruit-app", "list"], capture_output=True, text=True)
    assert result.returncode == 1 and "without sudo" in result.stderr
