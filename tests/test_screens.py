"""mfruitos-screens (platform/system): a screen on HDMI that is connected and
does not say what it is, asked again and then set up again.

What it asks and when is tested by platform/system/tests/test-screens.c,
against a kernel made for the test. Here the program runs on a folder like
/sys/class/drm, whose files only keep what is written to them.
"""

import configparser
import os
import signal
import subprocess
import time

import pytest

from test_system import PACKAGE, SYSTEM, build  # noqa: F401 (a fixture)

PORT = "card1-HDMI-A-1"


@pytest.fixture
def program(build):  # noqa: F811
    return build / "mfruitos-screens"


@pytest.fixture
def screens(tmp_path):
    """The folder of the ports, with a screen that is silent on the first."""
    for name, status in ((PORT, "connected\n"), ("card1-HDMI-A-2", "disconnected\n")):
        port = tmp_path / "drm" / name
        port.mkdir(parents=True)
        (port / "status").write_text(status)
        (port / "edid").write_bytes(b"")
    (tmp_path / "cmdline").write_text("console=tty1 quiet\n")
    return tmp_path / "drm"


def start(program, screens, *options):
    env = dict(os.environ, MFRUITOS_SCREENS_DRM=str(screens),
               MFRUITOS_SCREENS_CMDLINE=str(screens.parent / "cmdline"),
               MFRUITOS_SCREENS_LET_GO=str(screens.parent / "let-go"),
               MFRUITOS_SCREENS_GAVE_UP=str(screens.parent / "gave-up"),
               MFRUITOS_SCREENS_USED=str(screens.parent / "used-"))
    return subprocess.Popen([str(program), *options], env=env, stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
                            text=True)


def until(true, seconds=10):
    end = time.monotonic() + seconds
    while not true():
        assert time.monotonic() < end, "it did not happen"
        time.sleep(0.005)


def test_it_ends_at_once_when_every_screen_is_all_right(program, screens):
    (screens / PORT / "edid").write_bytes(b"details")
    process = start(program, screens)
    assert process.communicate(timeout=2)[0] == ""
    assert process.returncode == 0
    assert (screens / PORT / "status").read_text() == "connected\n"


def test_a_screen_that_nobody_uses_is_set_up_again(program, screens):
    (screens / PORT / "edid").write_bytes(b"details")
    (screens / PORT / "enabled").write_text("disabled\n")
    process = start(program, screens, "--pace=0.02")
    # The file keeps the word, which is no "connected": the screen has gone.
    assert process.communicate(timeout=5)[0] == (
        f"{PORT}: a screen is there and none is in use: setting it up again\n")
    assert process.returncode == 0
    assert (screens / PORT / "status").read_text() == "detect"
    assert not (screens.parent / "gave-up").exists()
    # Given up before, and not in use still: left alone.
    (screens / PORT / "status").write_text("connected\n")
    (screens.parent / "gave-up").touch()
    assert start(program, screens).communicate(timeout=2)[0] == ""
    # In use: the next time counts again.
    (screens / PORT / "enabled").write_text("enabled\n")
    assert start(program, screens).communicate(timeout=2)[0] == ""
    assert not (screens.parent / "gave-up").exists()


def test_a_screen_that_was_turned_off_is_left_off(program, screens):
    """As when the desktop rests, and the monitor says a word."""
    noted = screens.parent / f"used-{PORT}"
    (screens / PORT / "edid").write_bytes(b"details")
    (screens / PORT / "enabled").write_text("enabled\n")
    assert start(program, screens).communicate(timeout=2)[0] == ""
    assert noted.exists()
    (screens / PORT / "enabled").write_text("disabled\n")
    assert start(program, screens, "--pace=0.02").communicate(timeout=2)[0] == ""
    assert (screens / PORT / "status").read_text() == "connected\n"
    # Pulled out: the next one starts afresh.
    (screens / PORT / "status").write_text("disconnected\n")
    assert start(program, screens).communicate(timeout=2)[0] == ""
    assert not noted.exists()


def test_a_port_forced_on_is_let_go_once_a_screen_has_answered(program, screens):
    (screens / PORT / "edid").write_bytes(b"details")
    (screens.parent / "cmdline").write_text("video=HDMI-A-1:1920x1080@60D quiet\n")
    kept = screens.parent / "let-go"
    process = start(program, screens)
    assert process.communicate(timeout=2)[0] == f"{PORT}: no longer forced on: on while something is plugged in\n"
    assert process.returncode == 0
    assert (screens / PORT / "status").read_text() == "detect"
    assert (screens / "card1-HDMI-A-2" / "status").read_text() == "disconnected\n"
    assert kept.exists()
    # Until the next start of the computer.
    (screens / PORT / "status").write_text("connected\n")
    assert start(program, screens).communicate(timeout=2)[0] == ""
    assert (screens / PORT / "status").read_text() == "connected\n"


def test_being_stopped_does_not_leave_a_screen_off(program, screens):
    status = screens / PORT / "status"
    process = start(program, screens, "--pace=0.5")
    # The file is no longer "connected" once the word is in it, which is how
    # an answer looks: the screen goes, for half a second.
    until(lambda: status.read_text() == "off")
    process.send_signal(signal.SIGTERM)
    log = process.communicate(timeout=5)[0]
    assert process.returncode == -signal.SIGTERM
    assert status.read_text() == "detect"
    assert log == (f"{PORT}: a screen is connected and does not say what it is: asking again\n"
                   f"{PORT}: the screen answered: setting it up again\n")


def test_it_can_be_stopped_while_it_waits(program, screens):
    process = start(program, screens)
    assert process.stdout.readline().endswith("asking again\n")
    process.terminate()
    assert process.wait(1) == -signal.SIGTERM
    assert (screens / PORT / "status").read_text() == "connected\n"


@pytest.mark.skipif(os.geteuid() == 0, reason="root may write to every file")
def test_it_says_when_it_may_not_write(program, screens):
    (screens / PORT / "status").chmod(0o444)
    process = start(program, screens, "--pace=0.01")
    log = process.communicate(timeout=5)[0]
    assert process.returncode == 1
    assert f'{PORT}: cannot write "detect" to its status: Permission denied\n' in log


def test_options(program):
    version = (PACKAGE / "debian" / "changelog").read_text().split("(")[1].split(")")[0]
    shown = subprocess.run([str(program), "--version"], capture_output=True, text=True, check=True).stdout
    assert shown == f"mfruitos-screens {version}\n"
    for wrong in ("--pace=0", "--pace=2", "--pace=x", "--pace=", "now"):
        result = subprocess.run([str(program), wrong], capture_output=True, text=True)
        assert (result.returncode, result.stdout) == (2, ""), wrong
        assert result.stderr.startswith("usage: mfruitos-screens ")


def test_the_service_has_only_what_it_needs():
    unit = configparser.ConfigParser(strict=False, interpolation=None)
    unit.optionxform = str
    unit.read(SYSTEM / "mfruitos-screens.service")
    service = unit["Service"]
    assert service["ExecStart"] == "/usr/libexec/mfruitos-screens"
    # Root, for the kernel's file, and nothing of root's rights.
    assert "User" not in service
    assert service["CapabilityBoundingSet"] == ""
    assert service["RestrictAddressFamilies"] == "none"
    assert service["ProtectSystem"] == "strict"
    for setting in ("NoNewPrivileges", "ProtectHome", "PrivateTmp", "PrivateDevices"):
        assert service[setting] == "yes", setting
    # With this the kernel's file could not be written.
    assert "ProtectKernelTunables" not in service
    assert unit["Unit"]["StartLimitIntervalSec"] == "0"
    # Where it writes down that the ports were let go, until the next start.
    assert (service["RuntimeDirectory"], service["RuntimeDirectoryPreserve"]) == ("mfruitos-screens", "yes")


def test_udev_starts_it_when_a_screen_comes_or_goes():
    rules = [line for line in (SYSTEM / "60-mfruitos-screens.rules").read_text().splitlines()
             if line and not line.startswith("#")]
    assert rules == ['ACTION=="change", SUBSYSTEM=="drm", ENV{HOTPLUG}=="1", '
                     'RUN+="/usr/bin/systemctl --no-block start mfruitos-screens.service"']
