"""Serial over the chip's own USB port in mDeveloper. An ESP32-C3 or -S3 that is
plugged in by that port prints nothing there unless its program is built for it.
The board is made of files, as the kernel shows it in /sys."""

import sys
from pathlib import Path
from types import SimpleNamespace

import pytest

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "applications/mdeveloper"))

from app.studio import Studio  # noqa: E402
from app.web import server  # noqa: E402

ESP32_USB = ("303a", "1001")
BRIDGE = ("10c4", "ea60")


def plug_in(folder, usb):
    device = folder / "sys/devices/usb1/1-1"
    tty = device / "1-1:1.0/tty/ttyACM0"
    tty.mkdir(parents=True)
    (device / "idVendor").write_text(usb[0] + "\n")
    (device / "idProduct").write_text(usb[1] + "\n")
    (tty / "device").symlink_to(device / "1-1:1.0")
    (folder / "sys/class/tty/ttyACM0").symlink_to(tty)
    (folder / "dev/ttyACM0").touch()


@pytest.fixture
def studio(tmp_path, monkeypatch):
    """studio(usb ID) has one board connected, or none."""
    monkeypatch.setenv("HOME", str(tmp_path))
    started = []

    def start(usb=None):
        sysfs, dev = tmp_path / "sys", tmp_path / "dev"
        dev.mkdir()
        (sysfs / "class/tty").mkdir(parents=True)
        if usb:
            plug_in(tmp_path, usb)
        it = Studio(data_dir=str(tmp_path / "data"), sysfs=str(sysfs), devroot=str(dev))
        it.devices.scan()
        assert len(it.devices.list()) == (1 if usb else 0)
        started.append(it)
        return it
    yield start
    for it in started:
        it.stop()


def api(studio, method, path, body=None):
    handler = SimpleNamespace(web=SimpleNamespace(studio=studio), session=None, _body=lambda: body or {})
    return server.route(method, "/api/" + path, {}, handler)


def create(studio, board="esp32-c3", toolchain="arduino-cli", **more):
    body = {"name": "Blink", "board_id": board, "toolchain": toolchain, **more}
    project = api(studio, "POST", "projects/create", body)["project"]
    return studio.project(project["id"])


def test_a_board_on_its_own_usb_port_gets_serial_there(studio):
    it = studio(ESP32_USB)
    assert api(it, "GET", "boards/defaults")["usb_serial"] is True
    project = create(it)
    assert project.usb_cdc_on_boot
    assert project.fqbn() == "esp32:esp32:esp32c3:CDCOnBoot=cdc"
    assert "CDCOnBoot=cdc" in (Path(project.path) / "sketch.yaml").read_text()


@pytest.mark.parametrize("usb", [None, BRIDGE])
def test_any_other_connection_keeps_the_uart(studio, usb):
    it = studio(usb)
    assert api(it, "GET", "boards/defaults")["usb_serial"] is False
    assert create(it).fqbn() == "esp32:esp32:esp32c3"


def test_plugged_in_while_the_project_is_being_made(studio, tmp_path):
    """The New Project window asks when it opens. The board that counts is the one
    that is there when the project is created."""
    it = studio()
    assert api(it, "GET", "boards/defaults")["usb_serial"] is False
    plug_in(tmp_path, ESP32_USB)
    it.devices.scan()
    assert create(it).usb_cdc_on_boot


def test_what_was_chosen_comes_first(studio):
    assert create(studio(ESP32_USB), usb_cdc_on_boot=False).fqbn() == "esp32:esp32:esp32c3"


@pytest.mark.parametrize("board, toolchain", [("esp32-devkit", "arduino-cli"), ("uno", "arduino-cli"), ("esp32-c3", "esp-idf")])
def test_only_where_the_board_and_the_tool_have_it(studio, board, toolchain):
    assert not create(studio(ESP32_USB), board, toolchain).usb_cdc_on_boot


def test_the_project_says_when_serial_goes_elsewhere(studio):
    """What the Serial Monitor asks before it shows nothing."""
    it = studio(ESP32_USB)
    project = create(it, usb_cdc_on_boot=False)
    def off():
        return api(it, "GET", f"project/{project.id}/usb-serial")["off"]
    assert off() is True
    api(it, "POST", f"project/{project.id}/board", {"id": "usb_cdc_on_boot", "value": "1"})
    assert off() is False
    assert it.project(project.id).fqbn().endswith("CDCOnBoot=cdc")
