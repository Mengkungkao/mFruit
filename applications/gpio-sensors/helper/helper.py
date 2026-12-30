"""The helper of GPIO & Sensors (mfruit-gpio), which starts it: it drives the
pins with GPIO Zero, looks at them, scans I2C and reads sensors. They talk in
lines of JSON, one object a line: the app tells it what to do on its standard
input ({"do": "output", "gpio": 17, "on": true}), and it says what happened on
its standard output ({"event": "pin", ...}). The README lists them.

It runs as the person, and ends when its standard input does: however the app
ends, the pins it switched on go off."""

import json
import os
import signal
import sys
import tempfile
import threading

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))


def own_folder():
    """lgpio leaves small files in the folder it runs in."""
    folder = os.path.join(os.environ.get("XDG_RUNTIME_DIR") or tempfile.gettempdir(), f"mfruit-gpio-{os.getuid()}")
    os.makedirs(folder, mode=0o700, exist_ok=True)
    os.chdir(folder)
    os.environ["LG_WD"] = folder


class Voice:
    """Says events on the standard output, from any thread."""

    def __init__(self, stream):
        self._stream = stream
        self._lock = threading.Lock()

    def __call__(self, event, **more):
        line = json.dumps({"event": event, **more}, ensure_ascii=False)
        with self._lock:
            try:
                self._stream.write(line + "\n")
                self._stream.flush()
            except (OSError, ValueError):
                # The app is gone, and the standard input ends as well.
                pass


class Helper:
    def __init__(self, say):
        import i2c
        import look
        import pins
        import rule

        # For tests: where pinctrl and i2cdetect are.
        tools = os.environ.get("MFRUIT_GPIO_TOOLS")
        if tools:
            look.PINCTRL = os.path.join(tools, "pinctrl")
            i2c.I2CDETECT = os.path.join(tools, "i2cdetect")
        self._say = say
        self._scan = i2c.scan
        self._scanning = None
        self._reader = i2c.Reader(say)
        self._look = look.Look(say, look.Lines())
        self._pins = pins.Pins(say, self._look, pins.make_factory())
        self._rule = rule.Rule(say, self._pins, self._reader)
        self._sensor = None

    def do(self, line):
        what = line.pop("do")
        if what == "watch":
            self._look.watch([int(gpio) for gpio in line["gpios"]])
        elif what in ("output", "blink", "pwm", "input", "release"):
            with self._rule.lock:
                self._rule.taken(line.get("gpio"))
                getattr(self._pins, what)(**line)
        elif what == "rule":
            if line.get("gpio") is None:
                self._rule.end()
            else:
                self._rule.begin(int(line["value"]), bool(line["above"]), float(line["limit"]), int(line["gpio"]))
        elif what == "scan":
            if self._scanning is None or not self._scanning.is_alive():
                self._scanning = threading.Thread(target=self._scan, args=(self._say, int(line["bus"])), daemon=True)
                self._scanning.start()
        elif what == "sensor":
            if line.get("address") is None:
                self._reader.stop()
            else:
                sensor = int(line["bus"]), int(line["address"])
                if sensor != self._sensor:
                    # The rule was for another one.
                    self._rule.end()
                    self._sensor = sensor
                self._reader.start(*sensor)
        elif what == "calibrate":
            self._reader.calibrate()
        else:
            raise ValueError(f"nothing it can do: {what}")

    def close(self):
        # Before the pins, or a reading could switch one on again.
        self._rule.end()
        self._pins.close()
        self._look.watch([])


def main():
    signal.signal(signal.SIGTERM, lambda *_: sys.exit(0))
    signal.signal(signal.SIGINT, lambda *_: sys.exit(0))
    say = Voice(sys.stdout)
    own_folder()
    try:
        helper = Helper(say)
    except Exception as error:
        say("failed", detail=f"{type(error).__name__}: {error}")
        return 1
    try:
        say("ready")
        for text in sys.stdin:
            try:
                helper.do(json.loads(text))
            except Exception as error:
                # One line that makes no sense does not end the others.
                say("error", detail=f"{type(error).__name__}: {error}", line=text.strip())
    finally:
        helper.close()
    return 0


if __name__ == "__main__":
    code = 1
    try:
        code = main()
    except SystemExit as end:
        code = end.code
    # The threads that read and watch do not hold it up.
    os._exit(code or 0)
