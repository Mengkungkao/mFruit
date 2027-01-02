"""Two screens on the installed desktop: the same picture on both
(Duplicate), a desktop across both (Extend), and one of them alone. First
what the compositor does with them, then the shell: the home screen on both,
choosing in Control Centre, the question afterwards, a screen that is pulled
out, and the main screen.

tests/session/run.sh runs this after tests/test_session_dpkg.py, in the same
container, with a labwc of its own that has two headless screens. Their
pictures are taken one at a time, as each screen would show them (onescreen).

wlr-randr turns no screen on here while the shell runs: a headless screen has
no sizes of its own, and wlroots 0.20 ends labwc when one is turned on, with
a program there that knew it before (the shell) and one that came while it
was off (wlr-randr). A monitor has its sizes.
"""

import contextlib
import os
import re
import time
from pathlib import Path

import pytest

# The person, their session bus and the stand-ins are test_session_dpkg's
# fixtures, made afresh for this file.
from test_session_dpkg import (  # noqa: F401
    CABLE,
    HEADLESS,
    LAYER_SURFACE,
    MARKER_ICON,
    OUT,
    QML_ERROR,
    WINDOW_PROBE,
    WINDOW_PROBE_COLOUR,
    add_probe_apps,
    as_person,
    as_user,
    built_in_screens,
    call_shell,
    count,
    layer_requests,
    person,
    press,
    run,
    session_bus,
    session_bus_environment,
    since,
    start_shell,
    status,
    stop,
    wait_for,
    wait_for_socket,
    wait_in_log,
    wlr_randr,
    write_as,
)
from onescreen import one_screen, write_png
from qmltools import close_to

pytestmark = [
    pytest.mark.skipif(os.environ.get("MFRUITOS_SESSION_TEST") != "1",
                       reason="needs the packages installed: run tests/session/run.sh"),
    pytest.mark.skipif(os.environ.get("MFRUITOS_SESSION_TEST") == "1" and os.geteuid() != 0,
                       reason="makes a user: needs root"),
]

ONE, TWO = "HEADLESS-1", "HEADLESS-2"
# Super+F10: the window in front, as one that is larger than the first screen,
# on the second.
LARGE = (1600, 900)
TO_THE_SECOND = f"""    <keybind key="W-F10">
      <action name="UnMaximize"/>
      <action name="MoveToOutput" output="{TWO}"/>
      <action name="ResizeTo" width="{LARGE[0]}" height="{LARGE[1]}"/>
      <action name="AutoPlace"/>
    </keybind>
"""


@pytest.fixture(scope="module")
def desk(person, session_bus):  # noqa: F811
    """mfruitos-session with two screens of 1280 by 720, side by side."""
    entry, runtime = person
    OUT.mkdir(parents=True, exist_ok=True)
    write_as(entry, ".config/labwc/rc.xml",
             CABLE.format(screen=TWO).replace("  </keyboard>", TO_THE_SECOND + "  </keyboard>"))
    log_path = OUT / "two-labwc.log"
    # To labwc's rules both are built-in ones: apps open in full screen.
    with built_in_screens(), open(log_path, "w") as log:
        labwc = as_user(entry, runtime, ["mfruitos-session"],
                        {**HEADLESS, "WLR_HEADLESS_OUTPUTS": "2", **session_bus_environment(runtime)}, log)
        try:
            yield entry, runtime, wait_for_socket(runtime, labwc, log_path)
        finally:
            stop(labwc)


def picture(desk, screen, name):
    """What one screen shows, in its own pixels."""
    _, runtime, display = desk
    shot = one_screen(runtime / display, screen)
    write_png(OUT / f"two-{name}-{screen[-1]}.png", shot)
    return shot


def at_one_place(desk):
    """Both at 0,0. labwc leaves the first where it is, as it is there; then
    it moves it aside for the second, as it had chosen the place itself. So
    twice: the shell and Settings do so in one go."""
    for _ in range(2):
        wlr_randr(desk, "--output", ONE, "--pos", "0,0", "--output", TWO, "--pos", "0,0")


@contextlib.contextmanager
def probe(desk, name):
    """An app's window, in full screen."""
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
    at_one_place(desk)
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
    at_one_place(desk)
    with probe(desk, "only"):
        for off, left in ((ONE, TWO), (TWO, ONE)):
            wlr_randr(desk, "--output", off, "--off")
            time.sleep(1)
            assert share(picture(desk, left, "only"), WINDOW_PROBE_COLOUR) > 0.5, left
            wlr_randr(desk, "--output", off, "--on", "--pos", "0,0")
            at_one_place(desk)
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


# The shell ---------------------------------------------------------------------

@pytest.fixture(scope="module")
def two_shell(desk, status):  # noqa: F811
    """mfruit-shell on both screens, side by side, where labwc puts them by
    itself, as after a login. To the shell the first is a built-in one."""
    entry, runtime, display = desk
    add_probe_apps(entry)
    kept = [Path(entry.pw_dir) / ".config" / "mfruitos" / name for name in ("displays.conf", "main-screen")]
    for path in kept:
        path.unlink(missing_ok=True)
    wlr_randr(desk, "--output", ONE, "--off", "--output", TWO, "--off")
    wlr_randr(desk, "--output", ONE, "--on", "--pos", "0,0")
    wlr_randr(desk, "--output", TWO, "--on", "--pos", "1280,0")
    log_path = OUT / "two-shell.log"
    process, log = start_shell(entry, runtime, display, status, log_path, {"MFRUIT_SHELL_BUILT_IN": ONE})
    try:
        for screen in (ONE, TWO):
            wait_in_log(log_path, 0, f"mfruit-shell: in place on {screen}")
        time.sleep(1)
        yield process, log_path
    finally:
        stop(process)
        log.close()
        for path in kept:
            path.unlink(missing_ok=True)


def end(log_path):
    return len(log_path.read_text(errors="replace"))


def screens_on(desk):
    """The screens that are on, as labwc says."""
    said = re.split(r"^(?=\S)", wlr_randr(desk), flags=re.M)
    return sorted(part.split()[0] for part in said if "Enabled: yes" in part)


def bar_height(log_path, screen):
    """What the status bar on this screen keeps free: more on a built-in
    screen, for fingers, than on a monitor. The shell names the screen once
    the bar's surface is made."""
    text = log_path.read_text(errors="replace")
    until = text.rindex(f"mfruit-shell: status bar on {screen}\n")
    made = list(re.finditer(r'get_layer_surface\(new id zwlr_layer_surface_v1[@#](\d+), [^"]*"mfruit-shell-status-bar"\)',
                            text[:until]))[-1]
    heights = re.findall(rf"zwlr_layer_surface_v1[@#]{made.group(1)}\.set_exclusive_zone\((-?\d+)\)", text[made.end():])
    return int(heights[-1])


def icons(desk, log_path, screen, name):
    """How much of Marker Pen's icon a screen shows: it is on the home
    screen."""
    width, height, rows = picture(desk, screen, name)
    return count(rows, MARKER_ICON, 24, 0, width, bar_height(log_path, screen), height)


def both(desk, name):
    """The picture that both screens show. They are taken one after the
    other, and the clock or the question's seconds may change in between."""
    for _ in range(8):
        one, two = picture(desk, ONE, name), picture(desk, TWO, name)
        if one == two:
            return one
        time.sleep(0.3)
    raise AssertionError(f"the screens differ: {OUT}/two-{name}-*.png")


def arrange(desk, log_path, steps):
    """Super+P, then along the pictures from the one in use, and Space; and
    waits for the question. Where the log was before."""
    start = end(log_path)
    press(desk, "-M", "logo", "-k", "p", "-m", "logo")
    wait_in_log(log_path, start, "control centre: shown in")
    time.sleep(0.5)
    press(desk, *["-k", "Right" if steps > 0 else "Left"] * abs(steps), "-k", "space")
    wait_in_log(log_path, start, "displays: question open on")
    # Enter says Keep once a second has gone by.
    time.sleep(1.6)
    return start


def keep(desk, log_path, start):
    press(desk, "-k", "Return")
    wait_in_log(log_path, start, "display: kept")
    wait_in_log(log_path, start, "displays: question closed")
    time.sleep(1)


def saved(desk):
    path = Path(desk[0].pw_dir) / ".config" / "mfruitos" / "displays.conf"
    return path.read_text() if path.exists() else ""


def test_the_main_screen_comes_in_first(two_shell):
    """The other screen's windows are made once the main one is in place, so
    that one does not wait for them after login."""
    _, log_path = two_shell
    log = log_path.read_text(errors="replace")
    places = [log.index(f"mfruit-shell: {what}") for what in
              (f"background on {ONE}", f"in place on {ONE}", f"background on {TWO}", f"in place on {TWO}")]
    assert places == sorted(places), places


def test_the_home_screen_is_on_both(desk, two_shell):
    _, log_path = two_shell
    log = log_path.read_text(errors="replace")
    for screen in (ONE, TWO):
        for part in ("background", "status bar", "dock", "home screen"):
            assert log.count(f"mfruit-shell: {part} on {screen}") == 1, (part, screen)
        assert icons(desk, log_path, screen, "home") > 400, screen
    assert QML_ERROR.findall(log) == []


def test_each_screens_dock_goes_by_its_own_windows(desk, two_shell):
    """An app in full screen covers one screen: its dock waits at the edge.
    On the other, which shows the home screen, the dock stays as it is, and
    none waits at the edge there to come up over it."""
    _, log_path = two_shell
    bar = max(bar_height(log_path, screen) for screen in (ONE, TWO))
    before = {screen: picture(desk, screen, "docks-before") for screen in (ONE, TWO)}
    start = end(log_path)
    with probe(desk, "docks-app"):
        log = wait_in_log(log_path, start, "mfruit-shell: dock hidden on ")
        here = re.findall(r"dock hidden on (\S+)", log)
        assert len(here) == 1, log[-3000:]
        other = TWO if here[0] == ONE else ONE
        assert f"on {other}" not in "".join(re.findall(r"mfruit-shell: dock .*", since(log_path, start)))
        assert share(picture(desk, here[0], "docks"), WINDOW_PROBE_COLOUR) > 0.5
        width, height, rows = picture(desk, other, "docks")
        then = before[other][2]
        changed = sum(not close_to(now, old, 8) for y in range(bar, height) for now, old in zip(rows[y], then[y]))
        assert changed < 0.01 * width * height, changed
    wait_in_log(log_path, start, f"mfruit-shell: dock at rest on {here[0]}")
    assert QML_ERROR.findall(since(log_path, start)) == []


def test_super_p_shows_the_same_on_both(desk, two_shell):
    """Duplicate, chosen in Control Centre and kept: the desktop, an app and
    the question are the same on both, and drawn once. The other screen has
    the status bar's room, so that an app stays under the bar."""
    _, log_path = two_shell
    bar = bar_height(log_path, ONE)
    assert bar > bar_height(log_path, TWO)
    start = end(log_path)
    press(desk, "-M", "logo", "-k", "p", "-m", "logo")
    wait_in_log(log_path, start, "control centre: shown in")
    time.sleep(0.5)
    picture(desk, ONE, "super-p")
    # Escape goes back from the page, and once more closes Control Centre.
    press(desk, "-k", "Escape")
    time.sleep(0.5)
    assert "control centre: closed" not in since(log_path, start)
    press(desk, "-k", "Escape")
    wait_in_log(log_path, start, "control centre: closed")

    start = arrange(desk, log_path, 1)
    log = since(log_path, start)
    assert "display: arranging duplicate" in log
    assert f"mfruit-shell: {TWO} shows the same as {ONE}" in log
    both(desk, "question")
    assert saved(desk) == ""
    keep(desk, log_path, start)
    assert len(re.findall(r"position 0,0", saved(desk).split("}")[0])) == 2, saved(desk)

    log = since(log_path, start)
    assert ("1", "mfruit-shell-mirror") in LAYER_SURFACE.findall(log)
    # And the bar is still the built-in screen's, though it is on both.
    assert bar_height(log_path, ONE) == bar
    assert layer_requests(log, "set_exclusive_zone")["mfruit-shell-mirror"] == bar
    width, height, rows = both(desk, "same")
    assert count(rows, MARKER_ICON, 24, 0, width, bar, height) > 400
    with probe(desk, "same-app"):
        width, height, rows = both(desk, "same-app")
        assert share((width, height, rows), WINDOW_PROBE_COLOUR) > 0.5
        assert count(rows, WINDOW_PROBE_COLOUR, 8, 0, width, 0, bar) == 0
    assert QML_ERROR.findall(since(log_path, start)) == []


def test_with_no_answer_they_go_back(desk, two_shell):
    _, log_path = two_shell
    before = saved(desk)
    start = arrange(desk, log_path, -1)
    assert "display: arranging extend" in since(log_path, start)
    for screen in (ONE, TWO):
        picture(desk, screen, "extend-question")
    wait_in_log(log_path, start, "display: back to how it was", 30)
    wait_in_log(log_path, start, "displays: question closed")
    time.sleep(1.5)
    width, height, rows = both(desk, "back")
    assert count(rows, MARKER_ICON, 24, 0, width, bar_height(log_path, ONE), height) > 400
    assert saved(desk) == before


def test_only_the_second(desk, two_shell):
    """The question comes up on the screen that is left."""
    _, log_path = two_shell
    start = arrange(desk, log_path, 2)
    log = since(log_path, start)
    assert f"display: arranging only:{TWO}" in log
    assert re.findall(r"displays: question open on (\S+)", log)[-1] == TWO
    assert screens_on(desk) == [TWO]
    picture(desk, TWO, "only-question")
    keep(desk, log_path, start)
    assert screens_on(desk) == [TWO]
    assert icons(desk, log_path, TWO, "only-home") > 400


def test_the_other_turns_on_when_the_only_one_is_pulled_out(desk, two_shell):
    process, log_path = two_shell
    start = end(log_path)
    press(desk, "-M", "logo", "-k", "F11", "-m", "logo")
    wait_in_log(log_path, start, "display: no screen is on: turning on what is connected", 10)
    wait_in_log(log_path, start, f"mfruit-shell: in place on {ONE}", 10)
    time.sleep(1)
    assert screens_on(desk) == [ONE]
    assert icons(desk, log_path, ONE, "left") > 400
    assert process.poll() is None

    # Another one is pushed in, larger: the desktop goes on, on that one too.
    start = end(log_path)
    press(desk, "-M", "logo", "-k", "F12", "-m", "logo")
    wait_in_log(log_path, start, f"mfruit-shell: in place on {TWO}", 10)
    time.sleep(1)
    assert screens_on(desk) == [ONE, TWO]
    for screen in (ONE, TWO):
        assert icons(desk, log_path, screen, "another") > 400, screen
    # Neither kept its picture through all of it for want of a surface.
    assert "for placeholder screen" not in log_path.read_text(errors="replace")
    assert QML_ERROR.findall(log_path.read_text(errors="replace")) == []


def pull_out(desk, log_path):
    """The second screen's cable."""
    start = end(log_path)
    press(desk, "-M", "logo", "-k", "F11", "-m", "logo")
    assert wait_for(lambda: screens_on(desk) == [ONE], 10), screens_on(desk)
    return start


def push_in(desk, log_path):
    start = end(log_path)
    press(desk, "-M", "logo", "-k", "F12", "-m", "logo")
    wait_in_log(log_path, start, f"mfruit-shell: in place on {TWO}", 10)
    time.sleep(1)
    assert screens_on(desk) == [ONE, TWO]


def test_a_window_fills_the_built_in_screen_it_comes_to(desk, two_shell):
    """An app in a window on the monitor, when the monitor is pulled out: the
    compositor puts it on the built-in screen at the size it had, where its
    right and its bottom were cut off. The shell has it fill that screen."""
    _, log_path = two_shell
    bar = bar_height(log_path, ONE)
    with probe(desk, "comes-back"):
        press(desk, "-M", "logo", "-k", "F10", "-m", "logo")
        time.sleep(1.5)
        # Larger than the other screen, with the desktop around it.
        on_monitor = share(picture(desk, TWO, "on-the-monitor"), WINDOW_PROBE_COLOUR)
        assert 0.5 < on_monitor < 0.8, on_monitor
        app_log = OUT / "two-comes-back.log"
        mark = end(app_log)
        start = pull_out(desk, log_path)
        wait_in_log(log_path, start, f"came to {ONE} and fills it", 10)
        assert wait_for(lambda: f".configure(1280, {720 - bar}," in since(app_log, mark), 5), since(app_log, mark)[-3000:]
        time.sleep(1)
        width, height, rows = picture(desk, ONE, "comes-back")
        # To every edge, under the status bar.
        for x, y in ((3, bar + 3), (width - 4, bar + 3), (3, height - 4), (width - 4, height - 4)):
            assert close_to(rows[y][x], WINDOW_PROBE_COLOUR), (x, y, rows[y][x])
    push_in(desk, log_path)
    assert QML_ERROR.findall(since(log_path, start)) == []


def test_the_file_manager_leaves_the_desktop_alone(desk, two_shell):
    """Raspberry Pi's PCManFM draws a desktop of its own on every screen when
    one comes or goes while it is open. The home screen stays over it."""
    entry, runtime, display = desk
    _, log_path = two_shell
    done = as_person(entry, runtime, display, "xdg-user-dirs-update")
    assert done.returncode == 0, done.stderr
    app_log = OUT / "two-file-manager.log"
    with open(app_log, "w") as log:
        process = as_user(entry, runtime, ["pcmanfm"],
                          {"WAYLAND_DISPLAY": display, "WAYLAND_DEBUG": "client",
                           **session_bus_environment(runtime)}, log)
        try:
            assert wait_for(lambda: "pcmanfm (" in log_path.read_text(errors="replace")[-20000:], 20)
            time.sleep(1)
            pull_out(desk, log_path)
            time.sleep(1.5)
            push_in(desk, log_path)
            time.sleep(2)
            print("its own desktop:", LAYER_SURFACE.findall(app_log.read_text(errors="replace")))
            assert process.poll() is None
            for screen in (ONE, TWO):
                picture(desk, screen, "file-manager")
            # Every window out of the way.
            press(desk, "-M", "logo", "-k", "d", "-m", "logo")
            time.sleep(1.5)
            for screen in (ONE, TWO):
                assert icons(desk, log_path, screen, "under-the-file-manager") > 400, screen
            press(desk, "-M", "logo", "-k", "d", "-m", "logo")
            time.sleep(0.5)
        finally:
            stop(process)
            run("pkill", "-u", entry.pw_name, "-x", "pcmanfm", check=False)
    time.sleep(1)


def test_the_main_screen_has_control_centre(desk, two_shell):
    """The main screen is the second one, by the file that Settings writes:
    Control Centre dims that one, and leaves the other."""
    _, log_path = two_shell
    bar = max(bar_height(log_path, screen) for screen in (ONE, TWO))

    def changed(screen, before):
        """How much of it under the bar, where the clock is."""
        width, height, rows = picture(desk, screen, "main")
        pairs = [(now, then) for y in range(bar, height) for now, then in zip(rows[y], before[2][y])]
        return sum(not close_to(now, then, 8) for now, then in pairs) / len(pairs)

    entry = desk[0]
    write_as(entry, ".config/mfruitos/main-screen", TWO + "\n")
    time.sleep(1)
    one, two = picture(desk, ONE, "main"), picture(desk, TWO, "main")
    start = end(log_path)
    call_shell(desk, "ToggleControlCentre")
    wait_in_log(log_path, start, "control centre: shown in")
    time.sleep(0.5)
    assert changed(ONE, one) < 0.01
    assert changed(TWO, two) > 0.9
    call_shell(desk, "ToggleControlCentre")
    wait_in_log(log_path, start, "control centre: closed")


def test_settings_shows_both(desk, two_shell, status):  # noqa: F811
    """Settings' Display page with two screens, for its picture."""
    entry, runtime, display = desk
    log_path = OUT / "two-settings.log"
    with open(log_path, "w") as log:
        process = as_user(entry, runtime, ["mfruit-settings", "display"],
                          {"WAYLAND_DISPLAY": display, "QT_QPA_PLATFORM": "wayland", "QT_QUICK_BACKEND": "software",
                           "QT_LOGGING_RULES": "mfruit.settings.debug=true", **session_bus_environment(runtime),
                           **status.environment()}, log)
        try:
            for line in ("showing display", f"display: {ONE} 1280 × 720", f"display: {TWO} 1920 × 1080"):
                wait_in_log(log_path, 0, f"mfruit.settings: {line}", 15)
            time.sleep(2)
            for screen in (ONE, TWO):
                picture(desk, screen, "settings")
            assert process.poll() is None
            assert not re.search(r"qml: |\.qml:\d+", log_path.read_text(errors="replace"))
        finally:
            stop(process)
