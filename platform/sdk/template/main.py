#!/usr/bin/python3
"""What the app does. Main.qml is its window.

mfruit-app tells it where things are:

    MFRUIT_APP_DIR    this folder. Write nothing here: an update replaces it.
    MFRUIT_APP_DATA   the folder for what the app is to remember.
"""

import json
import os
import signal
import sys
from pathlib import Path

from PySide6.QtCore import Property, QObject, Signal, Slot
from PySide6.QtGui import QGuiApplication
from PySide6.QtQml import QQmlApplicationEngine

HERE = Path(__file__).resolve().parent
DATA = Path(os.environ["MFRUIT_APP_DATA"])


class Counter(QObject):
    """A number that is still there the next time. Put your own things here:
    the window can read a Property, call a Slot and hear a Signal."""

    changed = Signal()

    def __init__(self, parent=None):
        super().__init__(parent)
        self._file = DATA / "count.json"
        try:
            self._count = int(json.loads(self._file.read_text())["count"])
        except (OSError, ValueError, KeyError, TypeError):
            self._count = 0  # the first time, or the file is damaged

    @Property(int, notify=changed)
    def count(self):
        return self._count

    @Slot()
    def add(self):
        self._count += 1
        # Written beside it first: a power cut leaves the old file or the new one.
        new = self._file.with_suffix(".new")
        new.write_text(json.dumps({"count": self._count}))
        new.replace(self._file)
        self.changed.emit()


def load():
    """Opens the window."""
    app = QGuiApplication(sys.argv[:1])
    # The dock shows the app's own icon for a window with its ID.
    app.setDesktopFileName(os.environ["MFRUIT_APP_ID"])
    manifest = json.loads((HERE / "manifest.json").read_text())

    engine = QQmlApplicationEngine()
    engine.setInitialProperties({"title": manifest["name"], "counter": Counter(engine)})
    engine.load(HERE / "Main.qml")
    if not engine.rootObjects():
        sys.exit("Main.qml could not be opened")
    return app, engine


def main():
    signal.signal(signal.SIGINT, signal.SIG_DFL)  # Ctrl+C in a terminal
    app, engine = load()
    status = app.exec()
    del engine  # the window goes before what it shows
    sys.exit(status)


if __name__ == "__main__":
    main()
