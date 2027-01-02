#!/usr/bin/env python3
"""Compares WebKitGTK with Chromium on a Pi. tests/device/browser-speed.sh
copies this to the Pi and runs it there, as the person who is logged in to the
desktop; it changes nothing and needs no root.

    measure.py [<browser> ...]

Opens page.html full screen in each browser in turn: webkit, chromium; each
twice if none is named. A browser can have settings for its environment:
webkit,GSK_RENDERER=ngl.
"""
import glob
import json
import os
import queue
import signal
import subprocess
import sys
import tempfile
import threading
import time
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path

HERE = Path(__file__).resolve().parent
TICKS = os.sysconf("SC_CLK_TCK")
# Not the same one first each time: the first finds less in the disk's cache.
TURNS = ["webkit", "chromium", "chromium", "webkit"]
LONGEST = 60


def cpu_idle(text):
    """Seconds all cores together had nothing to do, from /proc/stat."""
    idle, iowait = map(int, text.splitlines()[0].split()[4:6])
    return (idle + iowait) / TICKS


def available(text):
    """Megabytes that programs can still have, from /proc/meminfo."""
    for line in text.splitlines():
        if line.startswith("MemAvailable:"):
            return int(line.split()[1]) / 1024
    raise ValueError("no MemAvailable")


def gpu(text):
    """Seconds of drawing, from the v3d driver's gpu_stats."""
    for line in text.splitlines():
        fields = line.split()
        if fields and fields[0] == "render":
            return int(fields[3]) / 1e9
    return 0.0


def memory():
    return available(Path("/proc/meminfo").read_text())


def sample():
    stats = glob.glob("/sys/bus/platform/drivers/v3d/*/gpu_stats")
    return {"time": time.monotonic(), "idle": cpu_idle(Path("/proc/stat").read_text()),
            "gpu": gpu(Path(stats[0]).read_text()) if stats else 0.0}


def shares(before, after, cores):
    """How busy all cores and the graphics chip were in between, in percent."""
    took = after["time"] - before["time"]
    return (100 - 100 * (after["idle"] - before["idle"]) / took / cores,
            100 * (after["gpu"] - before["gpu"]) / took)


def picture(number):
    """A picture of its own for each story."""
    hills = "".join(f'<path d="M0 {90 + 25 * i} Q {100 + 37 * (number + i) % 200} {40 + 30 * i} 400 {100 + 20 * i} V200 H0Z" '
                    f'fill="hsl({(number * 31 + i * 12) % 360} 45% {70 - 12 * i}%)"/>' for i in range(4))
    return ('<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 400 200" width="800" height="400">'
            f'<rect width="400" height="200" fill="hsl({number * 31 % 360} 50% 85%)"/>{hills}</svg>').encode()


class Handler(BaseHTTPRequestHandler):
    def answer(self, kind, data):
        self.send_response(200)
        self.send_header("Content-Type", kind)
        self.send_header("Content-Length", str(len(data)))
        self.send_header("Cache-Control", "no-store")
        self.end_headers()
        self.wfile.write(data)

    def do_GET(self):
        if self.path == "/":
            self.answer("text/html; charset=utf-8", (HERE / "page.html").read_bytes())
        elif self.path.startswith("/picture/"):
            self.answer("image/svg+xml", picture(int(self.path[9:].removesuffix(".svg"))))
        else:
            self.send_error(404)

    def do_POST(self):
        facts = json.loads(self.rfile.read(int(self.headers["Content-Length"])))
        self.server.heard.put((self.path[1:], facts, sample()))
        self.answer("text/plain", b"")

    def log_message(self, *args):
        pass


def session():
    """What a program needs to open a window on the desktop from SSH."""
    run = os.environ.get("XDG_RUNTIME_DIR") or f"/run/user/{os.getuid()}"
    sockets = [path for path in sorted(glob.glob(f"{run}/wayland-*")) if not path.endswith(".lock")]
    if not sockets and "WAYLAND_DISPLAY" not in os.environ:
        sys.exit("the desktop has no Wayland socket: log in on the Pi first")
    env = {"WAYLAND_DISPLAY": os.path.basename(sockets[0]) if sockets else "",
           "DBUS_SESSION_BUS_ADDRESS": f"unix:path={run}/bus", **os.environ}
    # SSH says that it is a terminal, and then Chromium looks for X11.
    return {**env, "XDG_RUNTIME_DIR": run, "XDG_SESSION_TYPE": "wayland", "XDG_CURRENT_DESKTOP": "mFruit:wlroots"}


def command(browser, address, folder):
    if browser == "webkit":
        return [sys.executable, str(HERE / "window.py"), address, "full"]
    if browser == "chromium":
        # As the desktop starts it, with a profile of its own.
        return ["chromium", f"--user-data-dir={folder}", "--no-first-run", "--password-store=basic", "--kiosk", address]
    sys.exit(f"no browser {browser}")


def stop(program):
    """Ends the browser and all that it started."""
    program.terminate()
    try:
        program.wait(5)
    except subprocess.TimeoutExpired:
        pass
    try:
        os.killpg(program.pid, signal.SIGKILL)
    except ProcessLookupError:
        pass
    program.wait()


def measure(turn, port, heard):
    browser, *settings = turn.split(",")
    env = {**session(), **dict(setting.split("=", 1) for setting in settings)}
    got = {"browser": turn}
    parts = {}
    with tempfile.TemporaryDirectory(ignore_cleanup_errors=True) as folder, \
            open(Path(folder) / "messages", "w+") as messages:
        free = memory()
        started = time.monotonic()
        program = subprocess.Popen(command(browser, f"http://127.0.0.1:{port}/", folder), env=env, cwd=folder,
                                   stdin=subprocess.DEVNULL, stdout=messages, stderr=messages, start_new_session=True)
        try:
            while True:
                try:
                    what, facts, now = heard.get(timeout=max(0.1, started + LONGEST - time.monotonic()))
                except queue.Empty:
                    messages.seek(0)
                    print(messages.read()[-1500:], file=sys.stderr)
                    sys.exit(f"{turn}: nothing more came from the page after {list(got)}: "
                             "wake and unlock the Pi's screen first")
                name, _, part = what.partition("/")
                if name == "ready":
                    got["ready"] = now["time"] - started
                elif name == "facts":
                    got.update(facts)
                elif name == "start":
                    parts[part] = now
                elif name == "end":
                    busy, drawing = shares(parts[part], now, os.cpu_count())
                    got[part] = {**facts, "busy": busy, "gpu": drawing}
                elif name == "done":
                    got["memory"] = free - memory()
                    return got
        finally:
            stop(program)


def line(got):
    drawn = "".join(f"{got[part]['frames'] / got[part]['seconds']:>8.1f}{got[part]['slow']:>6.0f} ms"
                    f"{got[part]['busy']:>5.0f}%{got[part]['gpu']:>5.0f}%" for part in ("scroll", "sheet"))
    return (f"{got['browser']:<26}{got['ready']:>6.1f} s{drawn}{got['code']['took'] / 1000:>7.2f} s"
            f"{got['layout']['took'] / 1000:>7.2f} s{got['memory']:>6.0f} MB")


def main(turns):
    server = ThreadingHTTPServer(("127.0.0.1", 0), Handler)
    server.daemon_threads = True
    server.heard = queue.Queue()
    threading.Thread(target=server.serve_forever, daemon=True).start()
    print(f"{'':<26}{'':>8}{'scrolling: pictures/s,':>26}{'a sheet with blur:':>26}\n"
          f"{'browser':<26}{'opens':>8}" + f"{'slowest 1%, Pi, graphics':>26}" * 2 + f"{'code':>9}{'layout':>9}{'memory':>9}", flush=True)
    sizes = set()
    for turn in turns:
        got = measure(turn, server.server_port, server.heard)
        print(line(got), flush=True)
        sizes.add((got["width"], got["height"], got["ratio"]))
        notes = f"  {got['width']}x{got['height']} at {got['ratio']:g}, graphics: {got['graphics']}, video: {got['video']}"
        print(notes + ("" if got["streams"] else ", no streams"), flush=True)
        time.sleep(1)
    if len(sizes) > 1:
        print("The windows were not the same size, so the numbers do not compare.")


if __name__ == "__main__":
    if set(sys.argv[1:]) & {"-h", "--help"}:
        sys.exit(__doc__)
    main(sys.argv[1:] or TURNS)
