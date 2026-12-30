"""One pin that goes with a sensor: on while a value is above, or below, a
number."""

import threading

import programs
import sensors


class Rule:
    def __init__(self, say, pins, reader):
        self._say = say
        self._pins = pins
        self._reader = reader
        self._when = None
        self._on = False
        # The sensor is read in a thread of its own. Whoever drives pins has this.
        self.lock = threading.RLock()
        reader.heard = self._judge
        reader.lost = self._lost

    def begin(self, value, above, limit, gpio):
        """The pin is this rule's from now on; the next reading says whether it
        goes on."""
        with self.lock:
            self.end()
            if self._reader.name is None:
                self._say("rule-ended", why="error")
                return
            known = sensors.SENSORS[self._reader.name].values
            if not 0 <= value < len(known):
                raise ValueError("no such value")
            # Off again only five steps of the last digit further: a value that
            # trembles at the number does not make the pin flicker.
            apart = 5 / 10 ** known[value].decimals
            back = round(limit - apart if above else limit + apart, known[value].decimals)
            if not self._pins.output(gpio, False):
                self._say("rule-ended", why="busy")
                return
            self._when = programs.When(value, above, limit, back, gpio)
            self._on = False
            self._tell()

    def end(self, why="asked"):
        """Lets go of the pin, which switches it off."""
        with self.lock:
            if self._when is not None:
                gpio, self._when = self._when.gpio, None
                self._pins.release(gpio)
                self._say("rule-ended", why=why)

    def taken(self, gpio):
        """The person does something else with this pin."""
        with self.lock:
            if self._when is not None and self._when.gpio == gpio:
                self._when = None
                self._say("rule-ended", why="pin")

    def _judge(self, reading):
        with self.lock:
            when = self._when
            if when is None or when.value >= len(reading):
                return
            number = reading[when.value]
            # Up to where it stays as it is.
            edge = when.back if self._on else when.limit
            self._switch(number > edge if when.above else number < edge)

    def _lost(self):
        """Nobody knows what the sensor would say: off."""
        with self.lock:
            if self._when is not None:
                self._switch(False)

    def _switch(self, on):
        if on != self._on:
            self._on = on
            self._pins.output(self._when.gpio, on)
            self._tell()

    def _tell(self):
        file, program = self._reader.program(self._when)
        self._say("rule", **self._when._asdict(), on=self._on, file=file, program=program)
