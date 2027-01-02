"""Tests for the sums of tests/device/browser-speed/measure.py, which compares
two browsers on a Pi, and that it and its page agree on what they measure. The
measuring itself needs the Pi: tests/device/browser-speed.sh.
"""

import importlib.util
import re
import xml.etree.ElementTree as ElementTree
from pathlib import Path

import pytest

REPO = Path(__file__).resolve().parent.parent
FOLDER = REPO / "tests/device/browser-speed"


@pytest.fixture(scope="module")
def measure():
    spec = importlib.util.spec_from_file_location("browser_measure", FOLDER / "measure.py")
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return module


def test_memory_that_is_left(measure):
    assert measure.available("MemTotal: 4000000 kB\nMemFree: 1 kB\nMemAvailable:    2048000 kB\n") == 2000
    with pytest.raises(ValueError):
        measure.available("MemTotal: 4000000 kB\n")


def test_how_busy_it_was(measure):
    before = {"time": 10.0, "idle": 100.0, "gpu": 1.0}
    after = {"time": 14.0, "idle": 112.0, "gpu": 2.0}
    assert measure.shares(before, after, 4) == pytest.approx((25, 25))


def test_time_of_the_graphics_chip(measure):
    text = "queue\ttimestamp\tjobs\truntime\nbin\t9\t10\t1000\nrender\t9\t10\t2500000000\n"
    assert measure.gpu(text) == pytest.approx(2.5)
    assert measure.gpu("") == 0


def test_a_picture_is_svg(measure):
    first, second = measure.picture(0), measure.picture(1)
    assert ElementTree.fromstring(first).tag.endswith("svg")
    assert first != second


def test_the_page_tells_what_is_printed(measure):
    page = (FOLDER / "page.html").read_text()
    parts = set(re.findall(r'await (?:draw|work)\("(\w+)"', page))
    assert parts == {"scroll", "sheet", "code", "layout"}
    drawn = {"frames": 200, "seconds": 4, "slow": 20, "busy": 30, "gpu": 40}
    got = {"browser": "webkit", "ready": 1.5, "memory": 300, "scroll": drawn, "sheet": drawn,
           "code": {"took": 1200}, "layout": {"took": 800}}
    line = measure.line(got)
    assert line.split()[:6] == ["webkit", "1.5", "s", "50.0", "20", "ms"]
    assert line.count("50.0") == 2 and "1.20 s" in line and "300 MB" in line


def test_chromium_has_a_profile_of_its_own(measure):
    command = measure.command("chromium", "http://127.0.0.1:1/", "/tmp/x")
    assert "--user-data-dir=/tmp/x" in command
    # It never asks for the saved passwords.
    assert "--password-store=basic" in command
    with pytest.raises(SystemExit):
        measure.command("other", "http://127.0.0.1:1/", "/tmp/x")
