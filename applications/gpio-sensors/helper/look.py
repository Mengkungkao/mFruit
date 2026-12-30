"""Looking at the pins without touching them: Raspberry Pi's pinctrl says what
each does and whether it is high or low, and the kernel (libgpiod) says who has
it. Neither claims a pin, or changes one."""

import os
import re
import subprocess
import threading

PINCTRL = "/usr/bin/pinctrl"

# "17: ip    pd | lo // GPIO17 = input"
_LINE = re.compile(r"^\s*(\d+):\s+(\w+)\s.*\|\s+(\S+)\s+//\s.*\s=\s+(.*?)\s*$", re.M)
_MODES = {"ip": "input", "op": "output", "no": "none"}
_LEVELS = {"hi": 1, "lo": 0}


class Lines:
    """Which program or driver has a pin. The pins are found by their names, on
    whichever chip has them: chips have other numbers on other boards."""

    def __init__(self):
        self._lines = {}
        try:
            import gpiod
        except ImportError:
            return
        seen = set()
        for entry in sorted(os.listdir("/dev")):
            path = os.path.realpath(os.path.join("/dev", entry))
            if not entry.startswith("gpiochip") or path in seen:
                continue
            seen.add(path)
            try:
                chip = gpiod.Chip(path)
                for offset in range(chip.get_info().num_lines):
                    name = re.fullmatch(r"GPIO(\d+)", chip.get_line_info(offset).name or "")
                    if name:
                        self._lines.setdefault(int(name[1]), (chip, offset))
            except OSError:
                continue

    def user(self, gpio):
        """Who has it, "" when nobody has."""
        if gpio not in self._lines:
            return ""
        chip, offset = self._lines[gpio]
        try:
            info = chip.get_line_info(offset)
        except OSError:
            return ""
        return (info.consumer or "kernel") if info.used else ""


class Look:
    """Says how the pins are, and then what changes."""

    def __init__(self, say, lines, every=0.2):
        self._say = say
        self._lines = lines
        self._every = every
        self._lock = threading.Lock()
        self._last = {}
        self._stop = None
        # The pins this program has itself: nobody else has those.
        self.held = set()

    def read(self, gpios):
        """{gpio: {"level", "mode", "function", "user"}}, as they are now."""
        done = subprocess.run([PINCTRL, "get", ",".join(map(str, gpios))], capture_output=True, text=True, timeout=5,
                              check=True)
        pins = {}
        for gpio, mode, level, function in _LINE.findall(done.stdout):
            gpio = int(gpio)
            if gpio in gpios:
                mode = _MODES.get(mode, "other")
                pins[gpio] = {"level": _LEVELS.get(level), "mode": mode,
                              "function": function if mode == "other" else "",
                              "user": "" if gpio in self.held else self._lines.user(gpio)}
        return pins

    def free(self, gpio):
        """Whether nothing has the pin, neither a program nor a bus."""
        pin = self.read([gpio]).get(gpio)
        return pin is not None and pin["user"] == "" and pin["mode"] != "other"

    def watch(self, gpios):
        """Says how these pins are, and goes on with what changes; none stops."""
        if self._stop is not None:
            self._stop.set()
            self._stop = None
        with self._lock:
            self._last = {}
        if gpios:
            self._stop = threading.Event()
            threading.Thread(target=self._run, args=(list(gpios), self._stop), daemon=True).start()

    def edge(self, gpio, level):
        """A pin of ours changed: said now, not at the next look."""
        with self._lock:
            pin = self._last.get(gpio)
            if pin is not None and pin["level"] != level:
                pin = self._last[gpio] = {**pin, "level": level}
                self._say("pins", pins={gpio: pin})

    def _run(self, gpios, stop):
        failed = False
        while not stop.is_set():
            try:
                pins = self.read(gpios)
                failed = False
            except (OSError, subprocess.SubprocessError) as error:
                if not failed and not stop.is_set():
                    self._say("look-failed", detail=str(error))
                failed = True
                pins = {}
            with self._lock:
                changed = {gpio: pin for gpio, pin in pins.items() if self._last.get(gpio) != pin}
                if changed and not stop.is_set():
                    self._last.update(changed)
                    self._say("pins", pins=changed)
            stop.wait(self._every)
