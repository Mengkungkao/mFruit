#!/usr/bin/python3
"""An LED and a button on the Raspberry Pi's pins, with GPIO Zero. Main.qml is
the window; docs/apps/hello-hardware.md says how to wire it."""

import os
import signal
import sys
from pathlib import Path

from PySide6.QtCore import Property, QObject, QTimer, Signal, Slot
from PySide6.QtGui import QGuiApplication
from PySide6.QtQml import QQmlApplicationEngine

HERE = Path(__file__).resolve().parent
LED_PIN, BUTTON_PIN = 17, 27


class Hardware(QObject):
    """What is on the pins, for the window."""

    changed = Signal()
    # GPIO Zero calls from a thread of its own, and a window may only be changed
    # from the main one. A signal brings the news across.
    _heard = Signal(bool)

    def __init__(self, parent=None):
        super().__init__(parent)
        self._mode, self._brightness, self._pressed = "off", 1.0, False
        self._problems = []
        self._led = self._take(LED_PIN, lambda zero: zero.PWMLED(LED_PIN))
        # Between the pin and ground: the Pi holds the pin high, a press pulls it low.
        self._button = self._take(BUTTON_PIN, lambda zero: zero.Button(BUTTON_PIN))
        self._heard.connect(self._set_pressed)
        if self._button:
            self._button.when_pressed = lambda: self._heard.emit(True)
            self._button.when_released = lambda: self._heard.emit(False)
            self._pressed = self._button.is_pressed

    def _take(self, pin, make):
        """The device, or None when it cannot be had, such as when another
        program has the pin."""
        try:
            import gpiozero

            return make(gpiozero)
        except Exception as error:  # each way to the pins has errors of its own
            self._problems.append(f"GPIO{pin} cannot be used: {error}")
            return None

    @Property(str, constant=True)
    def problem(self):
        return "\n".join(self._problems)

    @Slot(str, result=bool)
    def works(self, name):
        return {"led": self._led, "button": self._button}[name] is not None

    @Property(bool, notify=changed)
    def pressed(self):
        return self._pressed

    @Property(str, notify=changed)
    def mode(self):
        return self._mode

    @Slot(str)
    def set_mode(self, mode):
        self._mode = mode
        self._show()

    @Slot(float)
    def set_brightness(self, brightness):
        self._brightness = brightness
        self._show()

    def _show(self):
        if self._led and self._mode == "blink":
            self._led.blink(on_time=0.5, off_time=0.5)
        elif self._led:
            self._led.value = self._brightness if self._mode == "on" else 0
        self.changed.emit()

    @Slot(bool)
    def _set_pressed(self, pressed):
        self._pressed = pressed
        self.changed.emit()

    @Slot()
    def close(self):
        """Lets go of the pins, for the next program. The LED goes off."""
        for device in (self._led, self._button):
            if device:
                device.close()
        self._led = self._button = None


def load():
    """Opens the window."""
    app = QGuiApplication(sys.argv[:1])
    app.setDesktopFileName(os.environ["MFRUIT_APP_ID"])
    engine = QQmlApplicationEngine()
    hardware = Hardware(engine)
    app.aboutToQuit.connect(hardware.close)
    engine.setInitialProperties({"hardware": hardware})
    engine.load(HERE / "Main.qml")
    if not engine.rootObjects():
        sys.exit("Main.qml could not be opened")
    return app, engine


def main():
    # GPIO Zero's way to the pins leaves small files in the folder it runs in.
    os.chdir(os.environ["MFRUIT_APP_DATA"])
    app, engine = load()
    # Ctrl+C, and being asked to stop, close the app as its window does. Python
    # hears of them only when it runs, so the timer wakes it now and then.
    for number in (signal.SIGINT, signal.SIGTERM):
        signal.signal(number, lambda *_: app.quit())
    awake = QTimer(interval=500)
    awake.timeout.connect(lambda: None)
    awake.start()
    status = app.exec()
    del engine  # the window goes before what it shows
    sys.exit(status)


if __name__ == "__main__":
    main()
