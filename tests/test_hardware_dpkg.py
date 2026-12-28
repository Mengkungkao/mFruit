"""mfruitos-hardware as installed on Raspberry Pi OS Lite, in the session
test's container (tests/session/run.sh). The service itself is tested by
test_hardware.py."""

import os
import subprocess
from pathlib import Path

import pytest

from test_hardware import BOARD, NAME, PATH, PROPERTIES, SERIAL, Bus, write

pytestmark = pytest.mark.skipif(os.environ.get("MFRUITOS_SESSION_TEST") != "1",
                                reason="runs in tests/session/run.sh's container")

PROGRAM = Path("/usr/libexec/mfruitos-hardware")
UNIT = Path("/usr/lib/systemd/user/mfruitos-hardware.service")


def test_the_desktop_session_starts_it():
    wants = Path("/etc/systemd/user/mfruitos-session.target.wants/mfruitos-hardware.service")
    assert wants.is_symlink() and wants.resolve() == UNIT
    # systemd takes the unit as it is.
    result = subprocess.run(["systemd-analyze", "verify", "--user", "--man=no", str(UNIT)],
                            capture_output=True, text=True, env={**os.environ, "XDG_RUNTIME_DIR": "/tmp"})
    assert "mfruitos-hardware.service" not in result.stderr, result.stderr


def test_the_installed_service_answers(tmp_path):
    """With the facts about boards it was installed with."""
    write(tmp_path / "root/proc/device-tree/model", "Raspberry Pi 4 Model B Rev 1.5\0")
    write(tmp_path / "root/proc/device-tree/compatible", "raspberrypi,4-model-b\0brcm,bcm2711\0")
    bus = Bus(tmp_path / "bus", {NAME: PROGRAM},
              env={"PATH": os.environ["PATH"], "MFRUITOS_HARDWARE_ROOT": str(tmp_path / "root")})
    try:
        def call(interface, method, parameters=None):
            return bus.call(NAME, PATH, interface, method, parameters)

        [pins] = call(BOARD, "GetHeader")
        assert len(pins) == 40
        from gi.repository import GLib
        assert call(PROPERTIES, "Get", GLib.Variant("(ss)", (BOARD, "Profile"))) == ("raspberry-pi-4",)
        assert call(PROPERTIES, "Get", GLib.Variant("(ss)", (SERIAL, "Devices"))) == ([],)
        assert "cannot read" not in bus.log.read_text()
    finally:
        bus.close()
    assert Path("/usr/share/mfruitos/hardware/board.svg").is_file()
