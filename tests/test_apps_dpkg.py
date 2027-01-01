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


def test_a_new_app_opens(tmp_path):
    """The template, with the installed PySide6 and MFruit module."""
    tmp_path.chmod(0o777)
    for folder in tmp_path.parents:
        if folder != Path("/tmp") and folder.is_relative_to("/tmp"):
            folder.chmod(0o755)
    data = tmp_path / "data"
    data.mkdir(mode=0o777)
    data.chmod(0o777)
    script = (f"cd {tmp_path} && mfruit-app new org.example.Clock Clock && mfruit-app build clock && cd clock && "
              "python3 -B -c 'import main; main.load(); print(\"opened\")'")
    result = subprocess.run(["setpriv", "--reuid=nobody", "--regid=nogroup", "--clear-groups", "sh", "-c", script],
                            capture_output=True, text=True, env={
                                "PATH": os.environ["PATH"], "HOME": str(tmp_path), "MFRUIT_APP_ID": "org.example.Clock",
                                "MFRUIT_APP_DATA": str(data), "QT_QPA_PLATFORM": "offscreen",
                                "QT_QUICK_BACKEND": "software"})
    assert (result.returncode, result.stderr) == (0, ""), result.stdout + result.stderr
    assert result.stdout.endswith("opened\n")


def test_root_has_no_apps():
    result = subprocess.run(["mfruit-app", "list"], capture_output=True, text=True)
    assert result.returncode == 1 and "without sudo" in result.stderr
