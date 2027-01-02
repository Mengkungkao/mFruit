#!/usr/bin/env python3
"""Measures the Whisplay HAT Plus's screen and touch. tests/device/
whisplay-speed.sh copies this to the Pi and runs it there, as the person who
is logged in to the desktop; it changes nothing and needs no root.

    measure.py screen <output> <refresh rate> [<seconds>]
    measure.py touch <output> <name of the input device> [<seconds>]

screen: how many pictures a second a Qt window gets through labwc, and what
that costs, drawn by the graphics chip and then by the processor.
touch: how many reports a second come while a finger moves.
"""
import glob
import os
import select
import struct
import subprocess
import sys
import time
from pathlib import Path

HERE = Path(__file__).resolve().parent
SCENES = ["still", "small", "pages", "sheet", "blur"]
TICKS = os.sysconf("SC_CLK_TCK")
EVENT = struct.Struct("llHHi")


def cpu_idle(text):
    """Seconds all cores together had nothing to do, from /proc/stat. Its
    other numbers are samples at every tick: work that always falls between
    two ticks, as a window's 62 pictures a second can, is missing in them."""
    idle, iowait = map(int, text.splitlines()[0].split()[4:6])
    return (idle + iowait) / TICKS


def clock(text):
    """Cycles so far, in thousands, from cpufreq's time_in_state."""
    return sum(int(speed) * int(ticks) for speed, ticks in map(str.split, text.splitlines())) / 100


def cpu_process(text):
    """Seconds of work of a process, from /proc/<pid>/stat. Its name may have
    spaces and brackets, so the fields are counted from the last bracket."""
    fields = text[text.rindex(")") + 2:].split()
    return (int(fields[11]) + int(fields[12])) / TICKS


def gpu(text):
    """Seconds of drawing, from the v3d driver's gpu_stats."""
    for line in text.splitlines():
        fields = line.split()
        if fields and fields[0] == "render":
            return int(fields[3]) / 1e9
    return 0.0


def values(line):
    """{"frames": 300.0, ...} from "end pages frames=300 seconds=5.0"."""
    return {key: float(value) for key, value in (word.split("=") for word in line.split()[2:])}


def process(name):
    for path in glob.glob("/proc/[0-9]*/comm"):
        try:
            if Path(path).read_text().strip() == name and os.stat(path).st_uid == os.getuid():
                return int(path.split("/")[2])
        except OSError:
            pass
    sys.exit(f"{name} does not run: log in to the desktop on the Pi first")


def sample(app, labwc):
    now = {"time": time.monotonic(), "idle": cpu_idle(Path("/proc/stat").read_text())}
    for name, pid in (("app", app), ("labwc", labwc)):
        now[name] = cpu_process(Path(f"/proc/{pid}/stat").read_text())
    stats = glob.glob("/sys/bus/platform/drivers/v3d/*/gpu_stats")
    speeds = Path("/sys/devices/system/cpu/cpufreq/policy0/stats/time_in_state")
    now["clock"] = clock(speeds.read_text()) if speeds.exists() else 0.0
    now["gpu"] = gpu(Path(stats[0]).read_text()) if stats else 0.0
    return now


def session():
    """What a program needs to open a window on the desktop from SSH."""
    run = f"/run/user/{os.getuid()}"
    sockets = [path for path in sorted(glob.glob(f"{run}/wayland-*")) if not path.endswith(".lock")]
    if not sockets:
        sys.exit("labwc has no Wayland socket")
    return dict(os.environ, XDG_RUNTIME_DIR=run, WAYLAND_DISPLAY=os.path.basename(sockets[0]),
                QT_QPA_PLATFORM="wayland", QT_FORCE_STDERR_LOGGING="1", QT_MESSAGE_PATTERN="%{message}")


def screen(output, refresh, seconds):
    labwc = process("labwc")
    print(f"{'drawn by':<10}{'scene':<8}{'pictures/s':>11}{'of ' + str(refresh):>10}"
          f"{'slowest 1%':>12}{'app':>7}{'labwc':>7}{'Pi':>7}{'graphics':>10}{'clock':>10}", flush=True)
    for backend in ("graphics", "processor"):
        env = session()
        # Without the graphics chip Qt Quick has no effects, so no blur.
        scenes = SCENES
        if backend == "processor":
            env["QT_QUICK_BACKEND"] = "software"
            scenes = [scene for scene in SCENES if scene != "blur"]
        app = subprocess.Popen(["qml6", str(HERE / "Speed.qml"), "--", output, str(seconds), *scenes],
                               env=env, stdin=subprocess.DEVNULL, stdout=subprocess.DEVNULL,
                               stderr=subprocess.PIPE, text=True)
        done = False
        try:
            for line in app.stderr:
                word = line.split(" ", 2)[0].strip()
                if word == "start":
                    _, _, size, name = line.split()
                    if name != output:
                        sys.exit(f"the window is on {name}, not on {output}")
                    before = sample(app.pid, labwc)
                elif word == "end":
                    after = sample(app.pid, labwc)
                    took = after["time"] - before["time"]
                    share = {key: 100 * (after[key] - before[key]) / took for key in ("app", "labwc", "gpu")}
                    share["all"] = 100 - 100 * (after["idle"] - before["idle"]) / took / os.cpu_count()
                    speed = (after["clock"] - before["clock"]) / took / 1000
                    got = values(line)
                    rate = got["frames"] / got["seconds"]
                    scene = line.split()[1]
                    slow = f"{got['slow']:.0f} ms" if scene != "still" else "-"
                    if scene != "still" and not got["frames"]:
                        sys.exit("the window gets no pictures: wake and unlock the Pi's screen first")
                    print(f"{backend:<10}{scene:<8}{rate:>11.1f}{100 * rate / refresh:>9.0f}%"
                          f"{slow:>12}{share['app']:>6.0f}%{share['labwc']:>6.0f}%"
                          f"{share['all']:>6.0f}%{share['gpu']:>9.0f}%{speed:>6.0f} MHz", flush=True)
                elif word == "done":
                    done = True
                else:
                    print("  " + line.rstrip(), file=sys.stderr)
        finally:
            app.terminate()
            app.wait()
        if not done:
            sys.exit("the window closed before the end")
    print(f"The window was {size}. app and labwc: of one core. Pi: of all its cores. "
          "graphics: how much of the time the chip draws. "
          "clock: the processor's average speed.")


def touch(output, name, seconds):
    for path in glob.glob("/sys/class/input/event*/device/name"):
        if Path(path).read_text().strip() == name:
            device = "/dev/input/" + path.split("/")[4]
            break
    else:
        sys.exit(f"no input device {name}")
    app = subprocess.Popen(["qml6", str(HERE / "Touch.qml"), "--", output], env=session(),
                           stdin=subprocess.DEVNULL, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    times = []
    try:
        with open(device, "rb", buffering=0) as events:
            end = time.monotonic() + 45
            while time.monotonic() < end:
                if not select.select([events], [], [], 0.5)[0]:
                    continue
                if not times:
                    end = time.monotonic() + seconds
                data = events.read(EVENT.size * 64)
                for at in range(0, len(data), EVENT.size):
                    sec, usec, kind, code, _value = EVENT.unpack_from(data, at)
                    if kind == 0 and code == 0:
                        times.append(sec + usec / 1e6)
    finally:
        app.terminate()
        app.wait()
    gaps = sorted(b - a for a, b in zip(times, times[1:]))
    if len(gaps) < 20:
        sys.exit(f"{len(times)} reports are too few: no finger moved on the screen")
    middle = gaps[len(gaps) // 2]
    print(f"{len(times)} reports; {1 / middle:.0f} a second while the finger moves, "
          f"the slowest 1% after {1000 * gaps[int(len(gaps) * 0.99)]:.0f} ms")


if __name__ == "__main__":
    args = sys.argv[1:]
    if args[:1] == ["screen"] and len(args) in (3, 4):
        screen(args[1], float(args[2]), int(args[3]) if len(args) == 4 else 5)
    elif args[:1] == ["touch"] and len(args) in (3, 4):
        touch(args[1], args[2], int(args[3]) if len(args) == 4 else 5)
    else:
        sys.exit(__doc__)
