#!/usr/bin/env python3
"""Raspberry Pi settings through raspi-config.

Every read and every change goes through `raspi-config nonint`, Raspberry Pi's
own non-interactive interface, so mFruit OS changes the same files in the same
way as Raspberry Pi OS. This module knows no board, file or device path:
raspi-config does.

    from raspi import RaspiConfig
    pi = RaspiConfig()
    pi.i2c()                      # True when I2C is on
    change = pi.set_i2c(True)     # needs root
    print(change.message())       # "I2C: off -> on. Restart the computer ..."

raspi-config's own convention, which this module hides: a get_* function prints
0 when a setting is on and 1 when it is off, and a do_* function takes 0 to
turn a setting on and 1 to turn it off.

I2C, SPI, the serial port, the camera, the boot mode and the hostname take
effect after a restart. A Change says so in `reboot` and in its message.

The folder is called platform/, which is also the name of a module in Python's
standard library, so import this file as `raspi`, with platform/pi on the
path, or run it as a command: see main() and README.md.
"""

import argparse
import os
import re
import subprocess
import sys
from dataclasses import dataclass

# raspi-config can install a VNC server from the network, so allow it time.
TIMEOUT = 900

REBOOT_NOTE = "Restart the computer for this to take effect."
BLUETOOTH_NOTE = (
    "Bluetooth and the serial port can share a UART. raspi-config leaves "
    "Bluetooth on, so where Bluetooth uses the full UART the serial port gets "
    "the mini UART. Giving the serial port the full UART instead "
    "(dtoverlay=disable-bt in config.txt) turns Bluetooth off."
)

# The boot modes raspi-config's do_boot_behaviour takes.
BOOT_MODES = {
    "console": "B1",
    "console-autologin": "B2",
    "desktop": "B3",
    "desktop-autologin": "B4",
}
SERIAL_MODES = ("off", "port", "console")

HOSTNAME = re.compile(r"[A-Za-z0-9]([A-Za-z0-9-]{0,61}[A-Za-z0-9])?")
COUNTRY = re.compile(r"[A-Z]{2}")


class RaspiConfigError(RuntimeError):
    """raspi-config failed, is missing, or did not do what it was asked."""


@dataclass(frozen=True)
class Change:
    """What a set_* call did.

    before and after are the values read back from raspi-config. reboot is
    True when the change takes effect only after a restart. notes are things
    the person making the change should know.
    """

    setting: str
    before: object
    after: object
    reboot: bool = False
    notes: tuple = ()

    @property
    def changed(self):
        return self.before != self.after

    def message(self):
        if self.changed:
            parts = [f"{self.setting}: {show(self.before)} -> {show(self.after)}."]
            if self.reboot:
                parts.append(REBOOT_NOTE)
        else:
            parts = [f"{self.setting}: already {show(self.after)}."]
        parts.extend(self.notes)
        return " ".join(parts)


def show(value):
    if value is True:
        return "on"
    if value is False:
        return "off"
    if value is None:
        return "not set"
    return str(value)


class RaspiConfig:
    """Reads and changes Raspberry Pi settings with `raspi-config nonint`.

    command is the raspi-config command line, for example
    ("sudo", "raspi-config"); run runs it and is replaced in tests. Changes
    need root: unless check_root is False, a set_* call made by another user
    fails before it runs anything.
    """

    def __init__(self, command=("raspi-config",), run=subprocess.run, check_root=True):
        self.command = tuple(command)
        self._run = run
        self._check_root = check_root

    # raspi-config -------------------------------------------------------

    def _call(self, *args):
        argv = [*self.command, "nonint", *args]
        try:
            # No standard input and no terminal: where raspi-config would
            # show a whiptail dialog, the dialog fails instead of waiting.
            return self._run(argv, stdin=subprocess.DEVNULL, capture_output=True,
                             text=True, timeout=TIMEOUT, start_new_session=True)
        except FileNotFoundError as error:
            raise RaspiConfigError(f"{self.command[0]} is not installed") from error
        except subprocess.TimeoutExpired as error:
            raise RaspiConfigError(f"raspi-config nonint {' '.join(args)} did not finish "
                                   f"in {TIMEOUT} seconds") from error

    def _get(self, function):
        done = self._call(function)
        if done.returncode != 0:
            raise RaspiConfigError(failure(function, (), done))
        return done.stdout.strip()

    def _flag(self, function):
        out = self._get(function)
        if out not in ("0", "1"):
            raise RaspiConfigError(f"raspi-config nonint {function} printed {out!r}, not 0 or 1")
        return out == "0"

    def _do(self, function, *values):
        if self._check_root and os.geteuid() != 0:
            raise PermissionError(f"changing settings with raspi-config needs root "
                                  f"(raspi-config nonint {function})")
        done = self._call(function, *values)
        if done.returncode != 0:
            raise RaspiConfigError(failure(function, values, done))

    def _set_flag(self, setting, function, on, reboot=False, notes=()):
        on = bool(on)
        before = self._flag("get_" + function)
        if before != on:
            self._do("do_" + function, "0" if on else "1")
        after = self._flag("get_" + function)
        if after != on:
            raise RaspiConfigError(f"raspi-config ran, but {setting} is still {show(after)}")
        return Change(setting, before, after, reboot=reboot and before != after,
                      notes=tuple(notes))

    # Reading -------------------------------------------------------------

    def i2c(self):
        return self._flag("get_i2c")

    def spi(self):
        return self._flag("get_spi")

    def serial(self):
        """"off", "port" (the serial port on, no login on it) or "console"
        (the port on, with a login shell on it). A console in cmdline.txt
        with the port off counts as off: there is no port to log in on, as
        on a fresh Raspberry Pi OS."""
        if not self._flag("get_serial_hw"):
            return "off"
        return "console" if self._flag("get_serial_cons") else "port"

    def camera(self):
        return self._flag("get_camera")

    def ssh(self):
        return self._flag("get_ssh")

    def vnc(self):
        return self._flag("get_vnc")

    def wifi_country(self):
        """The two-letter Wi-Fi country code, or None when none is set."""
        done = self._call("get_wifi_country")
        code = done.stdout.strip()
        if done.returncode == 1 and not code:
            return None
        if done.returncode != 0:
            raise RaspiConfigError(failure("get_wifi_country", (), done))
        return code

    def hostname(self):
        return self._get("get_hostname")

    def boot(self):
        """One of BOOT_MODES: console or desktop, with or without autologin."""
        mode = "console" if self._flag("get_boot_cli") else "desktop"
        if self._flag("get_autologin"):
            mode += "-autologin"
        return mode

    def read(self, name):
        """One setting by its name in SETTINGS, such as "wifi-country"."""
        return getattr(self, name.replace("-", "_"))()

    def status(self):
        """Every setting, as {name: value}. A setting raspi-config cannot read
        has a RaspiConfigError as its value."""
        values = {}
        for name in SETTINGS:
            try:
                values[name] = self.read(name)
            except RaspiConfigError as error:
                values[name] = error
        return values

    # Changing --------------------------------------------------------------

    def set_i2c(self, on):
        return self._set_flag("I2C", "i2c", on, reboot=True)

    def set_spi(self, on):
        return self._set_flag("SPI", "spi", on, reboot=True)

    def set_serial(self, mode):
        """mode is "off", "port" or "console", as serial() returns."""
        if mode not in SERIAL_MODES:
            raise ValueError(f"serial mode must be one of {', '.join(SERIAL_MODES)}, not {mode!r}")
        before = self.serial()
        if before != mode:
            console = mode == "console"
            port = mode != "off"
            # As raspi-config's own menu does: the console first, then the port.
            if self._flag("get_serial_cons") != console:
                self._do("do_serial_cons", "0" if console else "1")
            if self._flag("get_serial_hw") != port:
                self._do("do_serial_hw", "0" if port else "1")
        after = self.serial()
        if after != mode:
            raise RaspiConfigError(f"raspi-config ran, but the serial port is still {after}")
        notes = (BLUETOOTH_NOTE,) if mode != "off" else ()
        return Change("Serial port", before, after, reboot=before != after, notes=notes)

    def set_camera(self, on):
        """Whether the firmware looks for a camera at boot (camera_auto_detect)."""
        return self._set_flag("Camera detection", "camera", on, reboot=True)

    def set_ssh(self, on):
        return self._set_flag("SSH", "ssh", on)

    def set_vnc(self, on):
        """Turning VNC on can install a VNC server, as raspi-config does."""
        return self._set_flag("VNC", "vnc", on)

    def set_wifi_country(self, code):
        code = str(code).upper()
        if not COUNTRY.fullmatch(code):
            raise ValueError(f"a Wi-Fi country is a two-letter ISO 3166 code, not {code!r}")
        before = self.wifi_country()
        if before != code:
            try:
                self._do("do_wifi_country", code)
            except RaspiConfigError as error:
                raise RaspiConfigError(f"raspi-config did not take {code} as a Wi-Fi country: "
                                       f"{error}") from error
        after = self.wifi_country()
        if after != code:
            raise RaspiConfigError(f"raspi-config ran, but the Wi-Fi country is {show(after)}")
        return Change("Wi-Fi country", before, after)

    def set_hostname(self, name):
        # raspi-config itself checks nothing in nonint mode, and writes the
        # name into /etc/hosts with sed.
        if not HOSTNAME.fullmatch(name):
            raise ValueError(f"{name!r} is not a hostname: use 1 to 63 letters, digits and "
                             f"hyphens, not starting or ending with a hyphen")
        before = self.hostname()
        if before != name:
            self._do("do_hostname", name)
        after = self.hostname()
        if after != name:
            raise RaspiConfigError(f"raspi-config ran, but the hostname is {after!r}")
        return Change("Hostname", before, after, reboot=before != after)

    def set_boot(self, mode):
        """mode is one of BOOT_MODES, as boot() returns."""
        if mode not in BOOT_MODES:
            raise ValueError(f"boot mode must be one of {', '.join(BOOT_MODES)}, not {mode!r}")
        before = self.boot()
        if before != mode:
            try:
                self._do("do_boot_behaviour", BOOT_MODES[mode])
            except RaspiConfigError as error:
                if mode.startswith("desktop"):
                    raise RaspiConfigError(f"{str(error).rstrip('.')}. raspi-config boots to a "
                                           f"desktop only when LightDM is installed") from error
                raise
        after = self.boot()
        if after != mode:
            raise RaspiConfigError(f"raspi-config ran, but the system boots to {after}")
        return Change("Boot", before, after, reboot=before != after)


def failure(function, values, done):
    detail = (done.stderr or done.stdout or "").strip()
    text = f"raspi-config nonint {' '.join([function, *values])} failed with exit status {done.returncode}"
    return f"{text}: {detail}" if detail else text


# Command line ----------------------------------------------------------------

SETTINGS = {
    # name: (argument help, what to do with the argument)
    "i2c": ("on|off", lambda pi, v: pi.set_i2c(on_off(v))),
    "spi": ("on|off", lambda pi, v: pi.set_spi(on_off(v))),
    "serial": ("|".join(SERIAL_MODES), lambda pi, v: pi.set_serial(v)),
    "camera": ("on|off", lambda pi, v: pi.set_camera(on_off(v))),
    "ssh": ("on|off", lambda pi, v: pi.set_ssh(on_off(v))),
    "vnc": ("on|off", lambda pi, v: pi.set_vnc(on_off(v))),
    "wifi-country": ("CODE", lambda pi, v: pi.set_wifi_country(v)),
    "hostname": ("NAME", lambda pi, v: pi.set_hostname(v)),
    "boot": ("|".join(BOOT_MODES), lambda pi, v: pi.set_boot(v)),
}

EPILOG = """\
Without a value, prints the setting. With one, changes it, which needs root.
I2C, SPI, the serial port, the camera, the boot mode and the hostname take
effect after a restart. "status" prints every setting as name=value, in the
form the commands take.

serial: "port" turns the serial port on; "console" also puts a login shell on
it. Bluetooth and the serial port can share a UART: see README.md.
"""


def on_off(value):
    if value not in ("on", "off"):
        raise ValueError(f"expected on or off, not {value!r}")
    return value == "on"


def main(argv=None, pi=None):
    parser = argparse.ArgumentParser(
        prog="raspi.py", description="Raspberry Pi settings through raspi-config nonint.",
        epilog=EPILOG, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("setting", choices=["status", *SETTINGS],
                        help="status, or the setting to read or change")
    parser.add_argument("value", nargs="?", help="the new value: " + "; ".join(
        f"{name} {arg}" for name, (arg, _) in SETTINGS.items()))
    args = parser.parse_args(argv)
    pi = pi or RaspiConfig()

    try:
        if args.setting == "status":
            if args.value is not None:
                parser.error("status takes no value")
            failed = False
            for name, value in pi.status().items():
                if isinstance(value, RaspiConfigError):
                    failed = True
                    print(f"{name}=unknown ({value})")
                else:
                    print(f"{name}={status_value(value)}")
            return 1 if failed else 0
        if args.value is None:
            print(status_value(pi.read(args.setting)))
            return 0
        print(SETTINGS[args.setting][1](pi, args.value).message())
        return 0
    except ValueError as error:
        parser.error(str(error))
    except (RaspiConfigError, PermissionError) as error:
        print(f"raspi.py: {error}", file=sys.stderr)
        return 1


def status_value(value):
    return "none" if value is None else show(value)


if __name__ == "__main__":
    sys.exit(main())
