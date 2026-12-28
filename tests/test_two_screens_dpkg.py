"""Two screens on the installed desktop: the same picture on both
(Duplicate), a desktop across both (Extend), and one of them alone.

tests/session/run.sh runs this after tests/test_session_dpkg.py, in the same
container, with a labwc of its own that has two headless screens. Their
pictures are taken one at a time, as each screen would show them.
"""

import contextlib
import os
import re
import time

import pytest

# The person, their session bus and the stand-ins are test_session_dpkg's
# fixtures, made afresh for this file.
from test_session_dpkg import (  # noqa: F401
    HEADLESS,
    OUT,
    WINDOW_PROBE,
    WINDOW_PROBE_COLOUR,
    as_user,
    person,
    run,
    session_bus,
    session_bus_environment,
    stop,
    wait_for,
    wait_for_socket,
    wlr_randr,
)
from qmltools import close_to, read_png

pytestmark = [
    pytest.mark.skipif(os.environ.get("MFRUITOS_SESSION_TEST") != "1",
                       reason="needs the packages installed: run tests/session/run.sh"),
    pytest.mark.skipif(os.environ.get("MFRUITOS_SESSION_TEST") == "1" and os.geteuid() != 0,
                       reason="makes a user: needs root"),
]

ONE, TWO = "HEADLESS-1", "HEADLESS-2"


@pytest.fixture(scope="module")
def desk(person, session_bus):  # noqa: F811
    """mfruitos-session with two screens of 1280 by 720, side by side."""
    entry, runtime = person
    OUT.mkdir(parents=True, exist_ok=True)
    log_path = OUT / "two-labwc.log"
    with open(log_path, "w") as log:
        labwc = as_user(entry, runtime, ["mfruitos-session"],
                        {**HEADLESS, "WLR_HEADLESS_OUTPUTS": "2", **session_bus_environment(runtime)}, log)
        try:
            yield entry, runtime, wait_for_socket(runtime, labwc, log_path)
        finally:
            stop(labwc)


def picture(desk, screen, name):
    """What one screen shows, in its own pixels."""
    _, runtime, display = desk
    path = OUT / f"two-{name}-{screen[-1]}.png"
    env = dict(os.environ, XDG_RUNTIME_DIR=str(runtime), WAYLAND_DISPLAY=display)
    result = run("grim", "-o", screen, str(path), env=env, check=False)
    assert result.returncode == 0, result.stderr
    return read_png(path)


@contextlib.contextmanager
def probe(desk, name):
    """An app's window, which opens maximised."""
    entry, runtime, display = desk
    log_path = OUT / f"two-{name}.log"
    with open(log_path, "w") as log:
        process = as_user(entry, runtime, ["/usr/lib/qt6/bin/qml", str(WINDOW_PROBE)],
                          {"WAYLAND_DISPLAY": display, "WAYLAND_DEBUG": "1", "QT_QPA_PLATFORM": "wayland",
                           "QT_QUICK_BACKEND": "software"}, log)
        try:
            assert wait_for(lambda: re.search(r"xdg_toplevel[@#]\d+\.configure\([1-9]",
                                              log_path.read_text(errors="replace"))), log_path.read_text()
            time.sleep(1.5)
            yield process
        finally:
            stop(process)
    time.sleep(0.5)


def share(shot, colour):
    """How much of a picture is of one colour."""
    width, height, rows = shot
    return sum(close_to(pixel, colour) for row in rows for pixel in row) / (width * height)


def alike(small, large):
    """How much of the smaller picture the larger one shows at the same
    place, drawn in more pixels: letters and edges come out a little
    different."""
    width, height, rows = small
    large_width, large_height, large_rows = large
    same = 0
    for y in range(height):
        row = large_rows[min(large_height - 1, int((y + 0.5) * large_height / height))]
        for x in range(width):
            same += close_to(rows[y][x], row[min(large_width - 1, int((x + 0.5) * large_width / width))], 24)
    return same / (width * height)


def test_side_by_side_each_shows_its_own_part(desk):
    with probe(desk, "extend"):
        one, two = picture(desk, ONE, "extend"), picture(desk, TWO, "extend")
    assert sorted(share(shot, WINDOW_PROBE_COLOUR) > 0.5 for shot in (one, two)) == [False, True]


def test_at_one_place_both_show_the_same(desk):
    wlr_randr(desk, "--output", ONE, "--pos", "0,0", "--output", TWO, "--pos", "0,0")
    with probe(desk, "duplicate"):
        one, two = picture(desk, ONE, "duplicate"), picture(desk, TWO, "duplicate")
    assert one[:2] == two[:2] == (1280, 720)
    assert share(one, WINDOW_PROBE_COLOUR) > 0.5
    assert one == two


def test_a_screen_with_more_pixels_shows_the_same_sharper(desk):
    wlr_randr(desk, "--output", ONE, "--pos", "0,0",
              "--output", TWO, "--custom-mode", "1920x1080@60Hz", "--scale", "1.5", "--pos", "0,0")
    try:
        with probe(desk, "sharper"):
            one, two = picture(desk, ONE, "sharper"), picture(desk, TWO, "sharper")
        assert (one[:2], two[:2]) == ((1280, 720), (1920, 1080))
        assert share(one, WINDOW_PROBE_COLOUR) > 0.5
        assert alike(one, two) > 0.97, alike(one, two)
    finally:
        wlr_randr(desk, "--output", TWO, "--custom-mode", "1280x720@60Hz", "--scale", "1", "--pos", "0,0")


def test_the_window_stays_when_either_screen_goes(desk):
    """Turned off, as "only" the other one: what was on it is on the other."""
    wlr_randr(desk, "--output", ONE, "--pos", "0,0", "--output", TWO, "--pos", "0,0")
    with probe(desk, "only"):
        for off, left in ((ONE, TWO), (TWO, ONE)):
            wlr_randr(desk, "--output", off, "--off")
            time.sleep(1)
            assert share(picture(desk, left, "only"), WINDOW_PROBE_COLOUR) > 0.5, left
            wlr_randr(desk, "--output", off, "--on", "--pos", "0,0")
            time.sleep(1)
            assert picture(desk, ONE, "again") == picture(desk, TWO, "again")


def test_from_two_side_by_side_to_one(desk):
    """A window on the second screen comes to the first when only that one
    stays on."""
    wlr_randr(desk, "--output", ONE, "--pos", "1280,0", "--output", TWO, "--pos", "0,0")
    with probe(desk, "moves"):
        on = ONE if share(picture(desk, ONE, "moves"), WINDOW_PROBE_COLOUR) > 0.5 else TWO
        left = TWO if on == ONE else ONE
        wlr_randr(desk, "--output", on, "--off", "--output", left, "--pos", "0,0")
        time.sleep(1)
        assert share(picture(desk, left, "moved"), WINDOW_PROBE_COLOUR) > 0.5
        wlr_randr(desk, "--output", on, "--on", "--pos", "1280,0")
