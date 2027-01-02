"""Tests for the sums of tests/device/whisplay-speed/measure.py, which
measures the Whisplay HAT Plus's screen on a Pi. The measuring itself needs
the HAT: tests/device/whisplay-speed.sh.
"""

import importlib.util
import re
from pathlib import Path

import pytest

REPO = Path(__file__).resolve().parent.parent
FOLDER = REPO / "tests/device/whisplay-speed"


@pytest.fixture(scope="module")
def measure():
    spec = importlib.util.spec_from_file_location("measure", FOLDER / "measure.py")
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return module


def test_a_process_with_brackets_in_its_name(measure):
    fields = ["S", "1", "1", "1", "0", "-1", "4194304", "9", "0", "0", "0", "250", "50", "0", "0"]
    line = "42 (a (strange) name) " + " ".join(fields)
    assert measure.cpu_process(line) == pytest.approx(300 / measure.TICKS)


def test_waiting_is_not_work(measure):
    text = "cpu  100 20 30 99999 5000 3 2 1 0 0\ncpu0 1 2 3 4 5 6 7 8 0 0\n"
    assert measure.cpu_idle(text) == pytest.approx(104999 / measure.TICKS)


def test_the_average_speed(measure):
    # Half of two seconds at 600 MHz and half at 1800 MHz; in kHz and 10 ms.
    before, after = "600000 500\n1800000 100\n", "600000 600\n1800000 200\n"
    assert (measure.clock(after) - measure.clock(before)) / 2 / 1000 == pytest.approx(1200)


def test_the_graphics_chips_drawing_time(measure):
    # As the Pi 4B gave it on 2027-01-02.
    text = ("queue\ttimestamp\tjobs\truntime\n"
            "bin\t8034465162553\t144756\t5474349058\n"
            "render\t8034465162553\t144756\t110950521344\n")
    assert measure.gpu(text) == pytest.approx(110.950521344)


def test_the_windows_line(measure):
    line = "end pages frames=355 seconds=5.002 median=14 slow=28\n"
    assert measure.values(line) == {"frames": 355, "seconds": 5.002, "median": 14, "slow": 28}


def test_the_window_has_every_scene(measure):
    qml = (FOLDER / "Speed.qml").read_text()
    assert set(re.findall(r'window\.scene [!=]== "(\w+)"', qml)) == set(measure.SCENES)


def test_the_profile_says_what_the_script_asks_for():
    script = (REPO / "tests/device/whisplay-speed.sh").read_text()
    profile = (REPO / "hardware/profiles/whisplay-hat-plus/hat.conf").read_text()
    for section, key in re.findall(r"fact (\w+) (\w+)\)", script):
        part = profile.split(f"[{section}]\n")[1].split("\n[")[0]
        assert re.search(rf"^{key}=\S", part, re.M), (section, key)
