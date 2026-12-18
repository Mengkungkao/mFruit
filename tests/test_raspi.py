"""Unit tests for platform/pi/raspi.py, the raspi-config wrapper.

A stand-in replaces `raspi-config nonint`: it answers get_* calls from a
dictionary, as raspi-config does (0 for on, 1 for off), changes the
dictionary on do_* calls, and records every call. tests/conversion/
raspi-tools.sh runs the wrapper against the real raspi-config.
"""

import importlib.util
import subprocess
import sys
from pathlib import Path

import pytest

REPO = Path(__file__).resolve().parent.parent
SOURCE = REPO / "platform" / "pi" / "raspi.py"

# platform/ shares its name with a standard library module, so load the file
# itself rather than import platform.pi.
spec = importlib.util.spec_from_file_location("raspi", SOURCE)
raspi = importlib.util.module_from_spec(spec)
sys.modules["raspi"] = raspi
spec.loader.exec_module(raspi)


class FakeRaspiConfig:
    """Stands in for subprocess.run(["raspi-config", "nonint", ...])."""

    FLAGS = ["i2c", "spi", "serial_cons", "serial_hw", "camera", "ssh", "vnc", "boot_cli",
             "autologin"]

    def __init__(self, **state):
        self.state = {
            "i2c": False, "spi": False, "serial_cons": False, "serial_hw": False,
            "camera": True, "ssh": True, "vnc": False, "boot_cli": True, "autologin": False,
            "wifi_country": None, "hostname": "raspberrypi", "lightdm": False,
        }
        self.state.update(state)
        self.calls = []
        self.ignore = set()      # do_* functions that succeed but change nothing
        self.failures = {}       # function: (exit status, standard error)

    def done(self, argv, code=0, out="", err=""):
        return subprocess.CompletedProcess(argv, code, out, err)

    def __call__(self, argv, **options):
        self.calls.append(argv)
        self.options = options
        assert argv[:2] == ["raspi-config", "nonint"], argv
        function, *args = argv[2:]
        if function in self.failures:
            code, err = self.failures[function]
            return self.done(argv, code, "", err)
        verb, name = function.split("_", 1)
        if verb == "get":
            return self.get(argv, name)
        if function not in self.ignore:
            self.do(name, args)
        return self.done(argv)

    def get(self, argv, name):
        if name in self.FLAGS:
            return self.done(argv, out="0\n" if self.state[name] else "1\n")
        if name == "wifi_country":
            code = self.state["wifi_country"]
            return self.done(argv, 1) if code is None else self.done(argv, out=code + "\n")
        if name == "hostname":
            return self.done(argv, out=self.state["hostname"] + "\n")
        raise AssertionError(f"no such raspi-config function get_{name}")

    def do(self, name, args):
        if name in self.FLAGS:
            assert args in (["0"], ["1"]), args
            self.state[name] = args == ["0"]
        elif name == "wifi_country":
            self.state["wifi_country"] = args[0]
        elif name == "hostname":
            self.state["hostname"] = args[0]
        elif name == "boot_behaviour":
            (option,) = args
            if option in ("B3", "B4") and not self.state["lightdm"]:
                raise AssertionError("tests must set failures for this")
            self.state["boot_cli"] = option in ("B1", "B2")
            self.state["autologin"] = option in ("B2", "B4")
        else:
            raise AssertionError(f"no such raspi-config function do_{name}")

    def changes(self):
        """The do_* calls, without the command and nonint."""
        return [argv[2:] for argv in self.calls if argv[2].startswith("do_")]


@pytest.fixture
def fake():
    return FakeRaspiConfig()


@pytest.fixture
def pi(fake):
    return raspi.RaspiConfig(run=fake, check_root=False)


FLAGS = [
    # setting name in the wrapper, raspi-config function, needs a restart
    ("i2c", "i2c", True),
    ("spi", "spi", True),
    ("camera", "camera", True),
    ("ssh", "ssh", False),
    ("vnc", "vnc", False),
]


# Reading -----------------------------------------------------------------------


@pytest.mark.parametrize("name,function,_", FLAGS)
def test_raspi_config_prints_0_for_on(fake, pi, name, function, _):
    fake.state[function] = True
    assert getattr(pi, name)() is True
    fake.state[function] = False
    assert getattr(pi, name)() is False
    assert fake.calls[-1] == ["raspi-config", "nonint", f"get_{function}"]


def test_calls_have_no_input_and_no_terminal(fake, pi):
    # A whiptail dialog that raspi-config shows even in nonint mode then fails
    # instead of waiting for an answer nobody can give.
    pi.i2c()
    assert fake.options["stdin"] == subprocess.DEVNULL
    assert fake.options["start_new_session"] is True
    assert fake.options["timeout"] == raspi.TIMEOUT


@pytest.mark.parametrize("cons,hw,mode", [
    (False, False, "off"), (False, True, "port"), (True, True, "console"),
    # A fresh Raspberry Pi OS: console=serial0 in cmdline.txt, the port off.
    (True, False, "off"),
])
def test_serial_modes(fake, pi, cons, hw, mode):
    fake.state.update(serial_cons=cons, serial_hw=hw)
    assert pi.serial() == mode


def test_wifi_country(fake, pi):
    assert pi.wifi_country() is None
    fake.state["wifi_country"] = "AU"
    assert pi.wifi_country() == "AU"


@pytest.mark.parametrize("cli,autologin,mode", [
    (True, False, "console"), (True, True, "console-autologin"),
    (False, False, "desktop"), (False, True, "desktop-autologin"),
])
def test_boot_modes(fake, pi, cli, autologin, mode):
    fake.state.update(boot_cli=cli, autologin=autologin)
    assert pi.boot() == mode


def test_status_reads_every_setting(fake, pi):
    fake.state.update(i2c=True, wifi_country="NZ", hostname="mfruit")
    assert pi.status() == {
        "i2c": True, "spi": False, "serial": "off", "camera": True, "ssh": True,
        "vnc": False, "wifi-country": "NZ", "hostname": "mfruit", "boot": "console",
    }


def test_status_reports_a_setting_it_cannot_read(fake, pi):
    fake.failures["get_vnc"] = (1, "Failed to connect to bus")
    values = pi.status()
    assert isinstance(values["vnc"], raspi.RaspiConfigError)
    assert "Failed to connect to bus" in str(values["vnc"])
    assert values["i2c"] is False


def test_output_that_is_not_0_or_1_is_an_error(fake, pi):
    fake.get = lambda argv, name: fake.done(argv, out="yes\n")
    with pytest.raises(raspi.RaspiConfigError, match="not 0 or 1"):
        pi.i2c()


def test_missing_raspi_config():
    def missing(argv, **options):
        raise FileNotFoundError(argv[0])

    with pytest.raises(raspi.RaspiConfigError, match="raspi-config is not installed"):
        raspi.RaspiConfig(run=missing).i2c()


def test_a_hung_raspi_config_is_an_error():
    def hangs(argv, **options):
        raise subprocess.TimeoutExpired(argv, options["timeout"])

    with pytest.raises(raspi.RaspiConfigError, match="did not finish"):
        raspi.RaspiConfig(run=hangs).ssh()


def test_another_command_line(fake):
    calls = []

    def run(argv, **options):
        calls.append(argv)
        return fake(["raspi-config", *argv[2:]], **options)

    raspi.RaspiConfig(command=("sudo", "raspi-config"), run=run).ssh()
    assert calls == [["sudo", "raspi-config", "nonint", "get_ssh"]]


# Changing ----------------------------------------------------------------------


@pytest.mark.parametrize("name,function,reboot", FLAGS)
def test_turning_on_and_off(fake, pi, name, function, reboot):
    fake.state[function] = False
    change = getattr(pi, f"set_{name}")(True)
    assert fake.changes() == [[f"do_{function}", "0"]]
    assert (change.before, change.after, change.changed) == (False, True, True)
    assert change.reboot is reboot
    assert (raspi.REBOOT_NOTE in change.message()) is reboot

    change = getattr(pi, f"set_{name}")(False)
    assert fake.changes()[-1] == [f"do_{function}", "1"]
    assert (change.before, change.after) == (True, False)


@pytest.mark.parametrize("name,function,_", FLAGS)
def test_no_change_runs_nothing_and_needs_no_restart(fake, pi, name, function, _):
    fake.state[function] = True
    change = getattr(pi, f"set_{name}")(True)
    assert fake.changes() == []
    assert not change.changed and not change.reboot
    assert change.message().endswith("already on.")


def test_messages(fake, pi):
    assert pi.set_i2c(True).message() == "I2C: off -> on. " + raspi.REBOOT_NOTE
    assert pi.set_ssh(False).message() == "SSH: on -> off."
    assert pi.set_spi(False).message() == "SPI: already off."


def test_reboot_note_is_said(fake, pi):
    # The prompt's trap: I2C, SPI and serial changes need a reboot, and every
    # tool that toggles them says so.
    for change in (pi.set_i2c(True), pi.set_spi(True), pi.set_serial("port")):
        assert change.reboot
        assert "Restart the computer" in change.message()


@pytest.mark.parametrize("start,mode,calls", [
    ({}, "port", [["do_serial_hw", "0"]]),
    ({}, "console", [["do_serial_cons", "0"], ["do_serial_hw", "0"]]),
    ({"serial_cons": True, "serial_hw": True}, "port", [["do_serial_cons", "1"]]),
    ({"serial_cons": True, "serial_hw": True}, "off", [["do_serial_cons", "1"], ["do_serial_hw", "1"]]),
    ({"serial_hw": True}, "off", [["do_serial_hw", "1"]]),
    ({"serial_hw": True}, "port", []),
    ({"serial_cons": True}, "off", []),
    ({"serial_cons": True}, "port", [["do_serial_cons", "1"], ["do_serial_hw", "0"]]),
    ({"serial_cons": True}, "console", [["do_serial_hw", "0"]]),
])
def test_serial(fake, pi, start, mode, calls):
    fake.state.update(start)
    change = pi.set_serial(mode)
    assert fake.changes() == calls
    assert change.after == mode
    assert change.reboot is bool(calls)


def test_serial_on_warns_about_bluetooth(pi):
    assert raspi.BLUETOOTH_NOTE in pi.set_serial("port").message()
    assert raspi.BLUETOOTH_NOTE in pi.set_serial("console").message()
    assert raspi.BLUETOOTH_NOTE not in pi.set_serial("off").message()


def test_serial_mode_must_be_known(fake, pi):
    with pytest.raises(ValueError):
        pi.set_serial("on")
    assert fake.calls == []


def test_wifi_country(fake, pi):
    change = pi.set_wifi_country("au")
    assert fake.changes() == [["do_wifi_country", "AU"]]
    assert (change.before, change.after, change.reboot) == (None, "AU", False)
    assert change.message() == "Wi-Fi country: not set -> AU."


@pytest.mark.parametrize("code", ["", "A", "AUS", "1A", "A-"])
def test_wifi_country_must_be_two_letters(fake, pi, code):
    with pytest.raises(ValueError):
        pi.set_wifi_country(code)
    assert fake.calls == []


def test_wifi_country_raspi_config_does_not_know(fake, pi):
    # raspi-config checks the code against /usr/share/zoneinfo/iso3166.tab.
    fake.failures["do_wifi_country"] = (1, "")
    with pytest.raises(raspi.RaspiConfigError, match="did not take XX"):
        pi.set_wifi_country("XX")


@pytest.mark.parametrize("name", ["mfruit", "pi-4", "a", "A1", "x" * 63])
def test_hostname(fake, pi, name):
    change = pi.set_hostname(name)
    assert fake.changes() == [["do_hostname", name]]
    assert change.after == name
    assert change.reboot


@pytest.mark.parametrize("name", ["", "-pi", "pi-", "my pi", "pi.local", "pi/x", "pi&", "x" * 64, "pí"])
def test_hostname_must_be_one_valid_label(fake, pi, name):
    # raspi-config does not check in nonint mode, and puts the name into a
    # sed command.
    with pytest.raises(ValueError):
        pi.set_hostname(name)
    assert fake.calls == []


@pytest.mark.parametrize("mode,option", [
    ("console-autologin", "B2"), ("desktop", "B3"), ("desktop-autologin", "B4"),
])
def test_boot(fake, pi, mode, option):
    fake.state["lightdm"] = True
    change = pi.set_boot(mode)
    assert fake.changes() == [["do_boot_behaviour", option]]
    assert (change.before, change.after, change.reboot) == ("console", mode, True)


def test_boot_back_to_console(fake, pi):
    fake.state.update(boot_cli=False, autologin=True)
    pi.set_boot("console")
    assert fake.changes() == [["do_boot_behaviour", "B1"]]


def test_boot_to_desktop_needs_lightdm(fake, pi):
    # What raspi-config's whiptail says when it has no terminal to show its
    # "install lightdm" message on.
    fake.failures["do_boot_behaviour"] = (1, "TERM environment variable needs set.")
    with pytest.raises(raspi.RaspiConfigError) as error:
        pi.set_boot("desktop")
    assert str(error.value) == (
        "raspi-config nonint do_boot_behaviour B3 failed with exit status 1: TERM environment "
        "variable needs set. raspi-config boots to a desktop only when LightDM is installed")


def test_boot_mode_must_be_known(fake, pi):
    with pytest.raises(ValueError):
        pi.set_boot("graphical")
    assert fake.calls == []


@pytest.mark.parametrize("setter,value,function", [
    ("set_i2c", True, "do_i2c"),
    ("set_serial", "port", "do_serial_hw"),
    ("set_wifi_country", "AU", "do_wifi_country"),
    ("set_hostname", "mfruit", "do_hostname"),
    ("set_boot", "console-autologin", "do_boot_behaviour"),
])
def test_raspi_config_that_changes_nothing_is_an_error(fake, pi, setter, value, function):
    # For example, do_boot_behaviour B2 returns 0 but sets no autologin when it
    # cannot tell which user to log in.
    fake.ignore.add(function)
    with pytest.raises(raspi.RaspiConfigError, match="raspi-config ran, but"):
        getattr(pi, setter)(value)


def test_a_failing_raspi_config_is_an_error(fake, pi):
    fake.failures["do_spi"] = (2, "sed: cannot rename /boot/firmware/sedXYZ: Permission denied")
    with pytest.raises(raspi.RaspiConfigError) as error:
        pi.set_spi(True)
    assert "do_spi 0 failed with exit status 2" in str(error.value)
    assert "Permission denied" in str(error.value)


def test_changes_need_root(fake, monkeypatch):
    monkeypatch.setattr(raspi.os, "geteuid", lambda: 1000)
    pi = raspi.RaspiConfig(run=fake)
    assert pi.i2c() is False
    with pytest.raises(PermissionError, match="needs root"):
        pi.set_i2c(True)
    assert fake.changes() == []


# Command line ------------------------------------------------------------------


def cli(fake, capsys, *argv):
    code = raspi.main(list(argv), pi=raspi.RaspiConfig(run=fake, check_root=False))
    out, err = capsys.readouterr()
    return code, out, err


def test_cli_status(fake, capsys):
    fake.state.update(serial_cons=True, serial_hw=True, hostname="mfruit")
    code, out, _ = cli(fake, capsys, "status")
    assert code == 0
    assert out.splitlines() == [
        "i2c=off", "spi=off", "serial=console", "camera=on", "ssh=on", "vnc=off",
        "wifi-country=none", "hostname=mfruit", "boot=console",
    ]


def test_cli_status_values_are_what_the_commands_take(fake, capsys):
    # So that a saved status can be put back, as the device test does.
    fake.state.update(i2c=True, wifi_country="AU", boot_cli=False, autologin=True,
                      lightdm=True)
    _, out, _ = cli(fake, capsys, "status")
    saved = dict(line.split("=", 1) for line in out.splitlines())
    restored = FakeRaspiConfig()
    restored.state["lightdm"] = True
    for name, value in saved.items():
        if value != "none":
            assert cli(restored, capsys, name, value)[0] == 0
    assert restored.state == fake.state


def test_cli_status_with_a_setting_it_cannot_read(fake, capsys):
    fake.failures["get_vnc"] = (1, "Failed to connect to bus")
    code, out, _ = cli(fake, capsys, "status")
    assert code == 1
    assert "vnc=unknown (raspi-config nonint get_vnc failed with exit status 1: " \
           "Failed to connect to bus)" in out.splitlines()


def test_cli_reads_one_setting(fake, capsys):
    assert cli(fake, capsys, "camera") == (0, "on\n", "")
    assert fake.calls == [["raspi-config", "nonint", "get_camera"]]


def test_cli_change_says_to_restart(fake, capsys):
    code, out, _ = cli(fake, capsys, "spi", "on")
    assert code == 0
    assert out == "SPI: off -> on. Restart the computer for this to take effect.\n"


def test_cli_help_says_which_changes_need_a_restart(capsys):
    with pytest.raises(SystemExit):
        raspi.main(["--help"])
    out = capsys.readouterr().out
    assert "I2C, SPI, the serial port, the camera, the boot mode and the hostname take" in out
    assert "effect after a restart" in out


def test_cli_bad_value(fake, capsys):
    with pytest.raises(SystemExit) as exit:
        cli(fake, capsys, "i2c", "yes")
    assert exit.value.code == 2
    assert "expected on or off" in capsys.readouterr().err
    assert fake.calls == []


def test_cli_failure(fake, capsys):
    fake.failures["do_ssh"] = (1, "update-rc.d: error")
    code, out, err = cli(fake, capsys, "ssh", "off")
    assert code == 1
    assert out == ""
    assert err.startswith("raspi.py: raspi-config nonint do_ssh 1 failed")


def test_cli_runs_as_a_script():
    out = subprocess.run([sys.executable, str(SOURCE), "--help"], capture_output=True,
                         text=True, check=True).stdout
    assert out.startswith("usage: raspi.py")


def test_knows_no_board_or_device_path():
    # docs/AGENTS.md: board models and /dev paths belong in hardware/profiles/.
    # raspi-config knows the board; the wrapper does not need to.
    text = SOURCE.read_text()
    assert "/dev/" not in text
    for board in ("Pi 3", "Pi 4", "Pi 5", "Zero", "BCM", "bcm"):
        assert board not in text
