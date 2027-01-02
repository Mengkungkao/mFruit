"""mDeveloper as the desktop starts it. Only Chromium is a stand-in."""

import configparser
import http.cookiejar
import json
import os
import re
import socket
import subprocess
import tempfile
import time
import urllib.error
import urllib.parse
import urllib.request
from pathlib import Path

import pytest

REPO = Path(__file__).resolve().parents[1]
PACKAGE = REPO / "packages/mfruitos-mdeveloper"
DESKTOP = REPO / "applications/mdeveloper/desktop"
APP = DESKTOP.parent / "app"
ID = "org.mfruitos.MDeveloper"


def test_desktop_entry_and_sources():
    assert (PACKAGE / "app").resolve() == APP
    assert (APP / "studio.py").is_file()
    assert (PACKAGE / "desktop").resolve() == DESKTOP
    desktop = configparser.ConfigParser(interpolation=None)
    desktop.read(DESKTOP / f"{ID}.desktop")
    entry = desktop["Desktop Entry"]
    assert (entry["Name"], entry["Exec"], entry["Icon"]) == ("mDeveloper", "mdeveloper", ID)
    assert "Development" in entry["Categories"].split(";")
    assert {"Arduino", "ESP32", "Pico", "STM32", "PlatformIO"} <= set(entry["Keywords"].split(";"))
    # The initial file URL gives a Chromium app its Wayland ID.
    page = "/usr/share/mfruit-mdeveloper/app/web/static/open.html"
    assert entry["StartupWMClass"] == "chrome-_" + page.replace("/", "_") + "-Default"
    assert (PACKAGE / "debian/links").read_text().startswith("usr/share/mfruit-mdeveloper/mdeveloper usr/bin/mdeveloper\n")
    assert not list((PACKAGE / "debian").glob("*.service"))


@pytest.fixture
def desktop(tmp_path):
    root = tmp_path / "mDeveloper"
    subprocess.run(["python3", DESKTOP / "stage.py", root], check=True)
    assert not (root / "app/lcd/ui.py").exists()
    assert (root / "app/ai/mcp_server.py").is_file()
    # Use a short runtime path for the AI bridge's Unix socket.
    with tempfile.TemporaryDirectory() as runtime:
        env = {"HOME": str(tmp_path), "PATH": f"{tmp_path}:/usr/bin:/bin",
               "XDG_RUNTIME_DIR": runtime, "XDG_DATA_HOME": str(tmp_path / "data"),
               "DBUS_SESSION_BUS_ADDRESS": "unix:path=/nonexistent"}
        yield root / "mdeveloper", env


def test_version_does_not_start_anything(desktop, tmp_path):
    program, env = desktop
    version = (PACKAGE / "debian/changelog").read_text().split("(", 1)[1].split(")")[0]
    assert subprocess.check_output([program, "--version"], text=True, env=env) == f"mDeveloper {version}\n"
    result = subprocess.run([program], capture_output=True, text=True, env=env)
    assert result.returncode == 1 and "desktop" in result.stderr
    assert not (tmp_path / "data").exists()


@pytest.mark.skipif(os.geteuid() == 0, reason="mDeveloper runs as the desktop user")
@pytest.mark.parametrize("stop", ["close", "signal"])
def test_the_window_owns_the_server(desktop, tmp_path, stop):
    program, env = desktop
    env["WAYLAND_DISPLAY"] = "test"
    browser = tmp_path / "chromium"
    browser.write_text("""#!/usr/bin/python3
import json, os, sys, time
from pathlib import Path
home = Path(os.environ["HOME"])
(home / "args.tmp").write_text(json.dumps(sys.argv[1:]))
(home / "args.tmp").rename(home / "args")
while not (home / "close").exists():
    time.sleep(0.05)
""")
    browser.chmod(0o755)
    args = tmp_path / "args"
    with subprocess.Popen([program], env=env, stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True) as child:
        try:
            until = time.monotonic() + 15
            while not args.exists() and child.poll() is None and time.monotonic() < until:
                time.sleep(0.05)
            assert args.exists(), child.poll()
            flags = json.loads(args.read_text())
            assert not any("?t=" in flag or "--no-sandbox" in flag for flag in flags)
            # A profile thrown away at closing has no reason to open the keyring.
            assert "--password-store=basic" in flags
            start = urllib.parse.urlsplit(next(f[6:] for f in flags if f.startswith("--app=")))
            assert start.scheme == "file" and start.path.endswith("/app/web/static/open.html")
            login = Path(urllib.parse.unquote(urllib.parse.urlsplit(start.fragment).path))
            assert login.parent.stat().st_mode & 0o077 == 0
            profile = next(f.split("=", 1)[1] for f in flags if f.startswith("--user-data-dir="))
            assert Path(profile).parent == login.parent
            # Starting from search again cannot take the project's serial port.
            subprocess.run([program], env=env, timeout=8, check=True)
            port, token = re.search(r'http://127\.0\.0\.1:(\d+)/static/open.html#([\w-]+)', login.read_text()).groups()
            origin = f"http://127.0.0.1:{port}"
            client = urllib.request.build_opener(urllib.request.ProxyHandler({}),
                                                  urllib.request.HTTPCookieProcessor(http.cookiejar.CookieJar()))

            def fetch(path, body=None, **headers):
                request = urllib.request.Request(origin + path, headers={"X-mDeveloper": "1", **headers},
                                                 data=json.dumps(body).encode() if body else None)
                with client.open(request, timeout=5) as response:
                    return response.read().decode()

            with pytest.raises(urllib.error.HTTPError) as refused:
                fetch("/api/state")
            assert refused.value.code == 401
            assert "location.replace" in fetch("/static/open.js")
            page = fetch("/?t=" + token)
            assert "<title>mDeveloper</title>" in page
            assert "AI Engineer" in page and "Serial monitor" in page
            assert '"mDeveloper"' in fetch("/static/mfruit.js")
            assert json.loads(fetch("/manifest.webmanifest"))["name"] == "mDeveloper"
            assert page.index("/static/app.js") < page.index("/static/mobile.js") < page.index("/static/mfruit.js")
            assert "/static/mfruit.css" in page
            for asset in re.findall(r'(?:src|href)="(/static/[^"]+)"', page):
                if not asset.endswith(".png"):
                    assert fetch(asset), asset
            assert all(f'id="{family}"' in fetch("/static/boards.svg")
                       for family in ("esp32", "arduino", "pico", "stm32"))
            assert "CodeMirror" in fetch("/static/vendor/codemirror/codemirror.js")
            assert "xterm" in fetch("/static/vendor/xterm/xterm.js")
            state = json.loads(fetch("/api/state"))
            assert state["web"]["urls"] == [origin + "/"] and not state["web"]["lan"]
            assert state["session"]["role"] == "admin"
            for header in ({"Origin": "https://example.org"}, {"Host": "example.org"}):
                with pytest.raises(urllib.error.HTTPError) as refused:
                    fetch("/api/settings", {"values": {"web.port": 9000}}, **header)
                assert refused.value.code == 403
            result = json.loads(fetch("/api/settings", {"values": {"web.lan": True}}))
            assert "web.lan" in result["errors"]
            assert not json.loads(fetch("/api/state"))["web"]["lan"]
            assert {"esp32", "arduino", "pico", "stm32"} <= json.loads(fetch("/api/boards"))["platforms"].keys()
            created = json.loads(fetch("/api/projects/create", {"name": "Blink", "board_id": "uno",
                                                                 "toolchain": "arduino-cli"}))
            assert created["project"]["name"] == "Blink"
            if stop == "signal":
                child.terminate()
            else:
                (tmp_path / "close").touch()
            out, err = child.communicate(timeout=12)
            assert child.returncode == 0, err
            assert token not in out + err
        finally:
            if child.poll() is None:
                child.terminate()
                child.wait(timeout=12)
    assert not login.parent.exists()
    with socket.socket() as sock:
        assert sock.connect_ex(("127.0.0.1", int(port))) != 0
    assert not json.loads((tmp_path / "data/mdeveloper/web-sessions.json").read_text())["sessions"]
    assert list((tmp_path / "mdeveloper-projects").rglob("*.ino"))
