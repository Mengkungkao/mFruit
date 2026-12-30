"""The pins this program has, with GPIO Zero on lgpio."""

import os
import threading

import programs


def _patient(factory):
    """GPIO Zero reserves a pin under a lock, and a device asks for it again when
    Python clears it up, which can be while another one is being made. With its
    own lock that would wait for itself for ever."""
    factory._res_lock = threading.RLock()
    return factory


def make_factory():
    """GPIO Zero's way to the pins. It finds the board's chip itself."""
    if os.environ.get("GPIOZERO_PIN_FACTORY") == "mock":
        from gpiozero.pins.mock import MockFactory, MockPWMPin

        return _patient(MockFactory(pin_class=MockPWMPin))

    import lgpio
    from gpiozero.pins.lgpio import LGPIOFactory

    class Factory(LGPIOFactory):
        """GPIO Zero keeps a pin that was closed claimed until the program
        ends, and nothing else could have it. This one can let go of a pin."""

        def let_go(self, gpio):
            for _, info in self.board_info.find_pin(f"GPIO{gpio}"):
                if self.pins.pop(info, None) is not None:
                    lgpio.gpio_free(self._handle, gpio)

    return _patient(Factory())


class Pins:
    def __init__(self, say, look, factory):
        self._say = say
        self.look = look
        self._factory = factory
        # What this program has: {gpio: (kind, device)}.
        self._devices = {}

    def output(self, gpio, on):
        """Whether it could."""
        led = self._device(gpio, "led")
        if led is not None:
            led.on() if on else led.off()
            self._did(gpio, "output", programs.output(gpio, on), on=on)
        return led is not None

    def blink(self, gpio, on_time, off_time):
        if min(on_time, off_time) <= 0:
            raise ValueError("a time that is not more than 0")
        led = self._device(gpio, "led")
        if led is not None:
            led.blink(on_time=on_time, off_time=off_time)
            self._did(gpio, "blink", programs.blink(gpio, on_time, off_time), on_time=on_time, off_time=off_time)

    def pwm(self, gpio, value):
        if not 0 <= value <= 1:
            raise ValueError("a value that is not from 0 to 1")
        led = self._device(gpio, "pwm")
        if led is not None:
            led.value = value
            self._did(gpio, "pwm", programs.pwm(gpio, value), value=value)

    def input(self, gpio, pull):
        if pull not in ("up", "down", "none"):
            raise ValueError("a pull that is not up, down or none")
        pin = self._device(gpio, f"input-{pull}")
        if pin is not None:
            self._did(gpio, "input", programs.digital_input(gpio, pull), pull=pull)

    def release(self, gpio):
        self._let_go(gpio)
        self._say("released", gpio=gpio)

    def close(self):
        """Lets go of every pin, which switches it off."""
        for gpio in list(self._devices):
            self._let_go(gpio)
        self._factory.close()

    def _did(self, gpio, kind, program, **more):
        self._say("pin", gpio=gpio, **{"as": kind}, **more, file=program[0], program=program[1])

    def _device(self, gpio, kind):
        """The pin as this kind of device; None, once that is said, when
        something else has it."""
        if gpio in self._devices:
            known, device = self._devices[gpio]
            if known == kind:
                return device
            self._let_go(gpio)
        elif not self.look.free(gpio):
            self._say("refused", gpio=gpio, why="busy")
            return None
        self.look.held.add(gpio)
        try:
            device = self._make(gpio, kind)
        except Exception as error:
            # Taken a moment ago, or no pin at all.
            self.look.held.discard(gpio)
            self._free(gpio)
            if "busy" in str(error).lower():
                self._say("refused", gpio=gpio, why="busy")
            else:
                self._say("refused", gpio=gpio, why="error", detail=str(error))
            return None
        self._devices[gpio] = (kind, device)
        return device

    def _make(self, gpio, kind):
        from gpiozero import LED, PWMLED, DigitalInputDevice

        if kind == "led":
            return LED(gpio, pin_factory=self._factory)
        if kind == "pwm":
            return PWMLED(gpio, pin_factory=self._factory)
        if kind == "input-none":
            pin = DigitalInputDevice(gpio, pull_up=None, active_state=True, pin_factory=self._factory)
        else:
            pin = DigitalInputDevice(gpio, pull_up=kind == "input-up", pin_factory=self._factory)
        # Pulled up, it is active when it is low.
        active = 0 if kind == "input-up" else 1
        pin.when_activated = lambda: self.look.edge(gpio, active)
        pin.when_deactivated = lambda: self.look.edge(gpio, 1 - active)
        return pin

    def _let_go(self, gpio):
        if gpio in self._devices:
            _, device = self._devices.pop(gpio)
            device.close()
            self._free(gpio)
            self.look.held.discard(gpio)

    def _free(self, gpio):
        if hasattr(self._factory, "let_go"):
            self._factory.let_go(gpio)
