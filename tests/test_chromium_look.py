"""How Chromium looks on mFruit OS (packages/mfruitos-desktop/chromium): the
file that Chromium's own launcher reads, which fits it to the screen and
changes the look once for somebody who used Chromium before, and the settings
that a new person starts with."""
import json
import os
import subprocess
from pathlib import Path

import pytest

PKG = Path(__file__).resolve().parents[1] / "packages" / "mfruitos-desktop"
LOOK = PKG / "chromium" / "mfruitos-look"
CHANGE = PKG / "chromium" / "chromium-look"

TOUCH = "--top-chrome-touch-ui=enabled"
NARROW = "--force-device-scale-factor=0.9"


def screen(root, name, mode, status="connected", enabled="enabled"):
    folder = root / "sys/class/drm" / f"card1-{name}"
    folder.mkdir(parents=True)
    (folder / "status").write_text(status + "\n")
    (folder / "enabled").write_text(enabled + "\n")
    (folder / "modes").write_text(mode + "\n640x480\n" if mode else "")


def inputs(root, touch):
    (root / "proc/bus/input").mkdir(parents=True)
    (root / "proc/bus/input/devices").write_text(
        'N: Name="A mouse"\nB: PROP=0\nB: EV=17\n\n'
        + ('N: Name="Goodix Capacitive TouchScreen"\nB: PROP=2\nB: EV=b\n' if touch else ""))


def start(root, home, flags="--before"):
    """Chromium's launcher sources the file, in Debian's sh."""
    done = subprocess.run(
        ["sh", "-euc", f'CHROMIUM_FLAGS="{flags}"; file=x; . "$1"; echo "$CHROMIUM_FLAGS"; echo "$file"', "sh", LOOK],
        env={"PATH": os.environ["PATH"], "HOME": str(home), "MFRUITOS_CHROMIUM_ROOT": str(root),
             "MFRUITOS_CHROMIUM_LOOK": str(CHANGE)}, capture_output=True, text=True, timeout=20)
    assert done.returncode == 0 and done.stderr == "", done
    flags, file = done.stdout.splitlines()
    assert file == "x"  # the launcher's own variables are left alone
    return flags.split()


@pytest.mark.parametrize("name,mode", [("DSI-1", "480x640"), ("DSI-1", "640x480"), ("DSI-2", "800x480"),
                                       ("HDMI-A-1", "1024x600"), ("DSI-1", "720x1280")])
def test_bigger_controls_on_a_small_touch_screen(tmp_path, name, mode):
    """Upright or on its side, built in or on a cable. Chromium's window is at
    least 500 of its pixels wide, which a narrower screen has with this."""
    inputs(tmp_path, touch=True)
    screen(tmp_path, name, mode)
    screen(tmp_path, "HDMI-A-2", "", "disconnected", "disabled")
    narrow = [NARROW] if min(map(int, mode.split("x"))) < 500 else []
    assert start(tmp_path, tmp_path) == ["--before", TOUCH, *narrow]


def test_usual_controls_on_a_monitor(tmp_path):
    inputs(tmp_path, touch=True)
    screen(tmp_path, "HDMI-A-1", "1920x1080")
    assert start(tmp_path, tmp_path) == ["--before"]


def test_usual_controls_with_a_monitor_beside_the_small_screen(tmp_path):
    inputs(tmp_path, touch=True)
    screen(tmp_path, "DSI-1", "480x640")
    screen(tmp_path, "HDMI-A-1", "1920x1080")
    assert start(tmp_path, tmp_path) == ["--before"]


def test_a_monitor_that_is_off_does_not_count(tmp_path):
    inputs(tmp_path, touch=True)
    screen(tmp_path, "DSI-1", "480x640")
    screen(tmp_path, "HDMI-A-1", "1920x1080", enabled="disabled")
    assert start(tmp_path, tmp_path) == ["--before", TOUCH, NARROW]


def test_usual_controls_without_touch(tmp_path):
    inputs(tmp_path, touch=False)
    screen(tmp_path, "DSI-1", "480x640")
    assert start(tmp_path, tmp_path) == ["--before", NARROW]


def test_usual_controls_where_nothing_is_known(tmp_path):
    assert start(tmp_path, tmp_path) == ["--before"]


@pytest.fixture
def profile(tmp_path):
    """Somebody who used Chromium before, with two profiles."""
    folder = tmp_path / ".config" / "chromium"
    for name in ("Default", "Profile 1"):
        (folder / name).mkdir(parents=True)
        file = folder / name / "Preferences"
        file.write_text(json.dumps({
            "browser": {"custom_chrome_frame": False, "window_placement": {"left": 3}},
            "bookmark_bar": {"show_on_all_tabs": True}, "homepage": "https://example.org/é",
            "extensions": {"theme": {"system_theme": 1}}}))
        file.chmod(0o600)
    return folder


def prefs(folder, name="Default"):
    return json.loads((folder / name / "Preferences").read_text())


def test_the_look_is_changed_once(tmp_path, profile):
    start(tmp_path, tmp_path)
    for name in ("Default", "Profile 1"):
        assert prefs(profile, name) == {
            "browser": {"custom_chrome_frame": True, "window_placement": {"left": 3}},
            "bookmark_bar": {"show_on_all_tabs": False}, "homepage": "https://example.org/é",
            "extensions": {"theme": {"system_theme": 1}}}
        assert (profile / name / "Preferences").stat().st_mode & 0o777 == 0o600
    assert sorted(p.name for p in (profile / "Default").iterdir()) == ["Preferences"]
    # What the person changes after that stays.
    changed = prefs(profile)
    changed["bookmark_bar"]["show_on_all_tabs"] = True
    (profile / "Default" / "Preferences").write_text(json.dumps(changed))
    start(tmp_path, tmp_path)
    assert prefs(profile) == changed


def test_not_while_chromium_runs(tmp_path, profile):
    """It would write its settings over ours when it closes."""
    before = prefs(profile)
    (profile / "SingletonLock").symlink_to(f"{os.uname().nodename}-{os.getpid()}")
    start(tmp_path, tmp_path)
    assert prefs(profile) == before
    # It crashed: the lock is of a process that is gone.
    (profile / "SingletonLock").unlink()
    gone = subprocess.Popen(["true"])
    gone.wait()
    (profile / "SingletonLock").symlink_to(f"{os.uname().nodename}-{gone.pid}")
    start(tmp_path, tmp_path)
    assert prefs(profile)["browser"]["custom_chrome_frame"] is True


@pytest.mark.parametrize("text", ["", "{not json", "[]"])
def test_settings_that_cannot_be_read_stay(tmp_path, profile, text):
    (profile / "Default" / "Preferences").write_text(text)
    start(tmp_path, tmp_path)
    assert (profile / "Default" / "Preferences").read_text() == text
    assert prefs(profile, "Profile 1")["browser"]["custom_chrome_frame"] is True


def test_the_title_bar_follows_the_screen(tmp_path, profile):
    """On a small screen the status bar has the window's buttons."""
    small, monitor = tmp_path / "small", tmp_path / "monitor"
    for root, name, mode in ((small, "DSI-1", "480x640"), (monitor, "HDMI-A-1", "1920x1080")):
        inputs(root, touch=True)
        screen(root, name, mode)
    start(small, tmp_path)
    assert prefs(profile)["browser"]["custom_chrome_frame"] is False
    assert prefs(profile)["bookmark_bar"]["show_on_all_tabs"] is False
    changed = prefs(profile)
    changed["bookmark_bar"]["show_on_all_tabs"] = True
    (profile / "Default" / "Preferences").write_text(json.dumps(changed))
    start(monitor, tmp_path)
    assert prefs(profile)["browser"]["custom_chrome_frame"] is True
    assert prefs(profile)["bookmark_bar"]["show_on_all_tabs"] is True  # the person's own
    # "Use system title bar", chosen by the person, stays on any screen.
    changed["browser"]["custom_chrome_frame"] = False
    (profile / "Default" / "Preferences").write_text(json.dumps(changed))
    for root in (small, monitor, small, monitor):
        start(root, tmp_path)
        assert prefs(profile)["browser"]["custom_chrome_frame"] is False


def test_a_new_person_has_nothing_to_change(tmp_path):
    """Chromium's first start takes master_preferences; a folder of ours
    there must not make it look like a second one. What they change then
    stays."""
    start(tmp_path, tmp_path)
    folder = tmp_path / ".config" / "chromium"
    assert not folder.exists()
    (folder / "Default").mkdir(parents=True)
    own = {"browser": {"custom_chrome_frame": True}, "bookmark_bar": {"show_on_all_tabs": True}}
    (folder / "Default" / "Preferences").write_text(json.dumps(own))
    start(tmp_path, tmp_path)
    assert prefs(folder) == own


def test_what_a_new_person_starts_with():
    """Raspberry Pi's file (rpi-chromium-mods) with the mFruit look: its
    search engine and its extensions stay."""
    ours = json.loads((PKG / "chromium" / "master_preferences").read_text())
    assert ours["browser"]["custom_chrome_frame"] is True
    assert ours["bookmark_bar"]["show_on_all_tabs"] is False
    assert ours["extensions"]["theme"] == {"id": "", "system_theme": 1, "use_system": True}
    assert "first_run_tabs" not in ours
    assert ours["initial_extensions"]["list"] == ["ddkjiahejlhfcafbddmgiahcphecmpfh", "aleakchihdccplidncghkekgioiakgal"]
    assert ours["default_search_provider_data"]["template_url_data"]["url"].startswith("https://duckduckgo.com/")


def test_raspberry_pis_file_is_moved_aside_and_comes_back():
    """Both packages have a file of that name: dpkg would refuse ours."""
    preinst, postrm = ((PKG / "debian" / name).read_text() for name in ("preinst", "postrm"))
    for script, action in ((preinst, "--add"), (postrm, "--remove")):
        assert action in script and "--package mfruitos-desktop" in script and "--rename" in script
        assert "--divert /etc/chromium/master_preferences.raspberrypi" in script
        assert "#DEBHELPER#" in script and "set -e" in script
        assert subprocess.run(["sh", "-n"], input=script, text=True).returncode == 0
