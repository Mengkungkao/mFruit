"""mfruitos-wifi-keepalive (platform/system): one ping to the router every 30
seconds while the computer is on Wi-Fi, so that the router does not forget it.

Which routers it finds is tested by platform/system/tests/test-wifi.c. Here
the program runs, with the loopback device standing for the Wi-Fi one and
this computer for the router, and the kernel's own count of the pings that
arrived (/proc/net/snmp) says what it sent. It needs Linux to let this user
ping (net.ipv4.ping_group_range), as Debian's linux-sysctl-defaults and
Docker do; elsewhere, with nothing of the computer's own network touched:

    unshare -rn sh -c 'sysctl -qw net.ipv4.ping_group_range="0 0" &&
        ip link set lo up && python3 -m pytest tests/test_wifi_keepalive.py'
"""

import configparser
import os
import re
import signal
import socket
import subprocess
import time

import pytest

from test_system import PACKAGE, SYSTEM, build  # noqa: F401 (a fixture)

HEADER = "Iface\tDestination\tGateway \tFlags\tRefCnt\tUse\tMetric\tMask\t\tMTU\tWindow\tIRTT\n"
LOOPBACK = "lo\t00000000\t{:08X}\t0003\t0\t0\t600\t00000000\t0\t0\t0\n".format(
    int.from_bytes(socket.inet_aton("127.0.0.1"), "little"))


def may_ping():
    try:
        socket.socket(socket.AF_INET, socket.SOCK_DGRAM, socket.IPPROTO_ICMP).close()
    except PermissionError:
        return False
    return True


needs_ping = pytest.mark.skipif(not may_ping(), reason="Linux does not let this user ping")


def pings():
    """The echo requests that arrived, as the kernel counts them."""
    with open("/proc/net/snmp") as snmp:
        names, values = [line.split() for line in snmp if line.startswith("Icmp:")]
    return int(values[names.index("InEchos")])


class Keepalive:
    def __init__(self, program, folder, interval="0.2"):
        self.routes = folder / "route"
        self.devices = folder / "net"
        self.log = folder / "log"
        (self.devices / "lo" / "phy80211").mkdir(parents=True)
        self.routes.write_text(HEADER + LOOPBACK)
        self.program, self.interval, self.process = program, interval, None

    def start(self):
        env = dict(os.environ, MFRUITOS_WIFI_ROUTES=str(self.routes), MFRUITOS_WIFI_DEVICES=str(self.devices))
        with open(self.log, "w") as log:
            self.process = subprocess.Popen([str(self.program), f"--interval={self.interval}"], env=env, stdout=log,
                                            stderr=log)

    def stop(self):
        if self.process and self.process.poll() is None:
            self.process.terminate()
            self.process.wait(5)


@pytest.fixture
def program(build):  # noqa: F811
    return build / "mfruitos-wifi-keepalive"


@pytest.fixture
def keepalive(program, tmp_path):
    keepalive = Keepalive(program, tmp_path)
    yield keepalive
    keepalive.stop()


def until(check, seconds=5):
    deadline = time.monotonic() + seconds
    while not check():
        assert time.monotonic() < deadline, "it did not happen"
        time.sleep(0.02)


@needs_ping
def test_pings_the_router_again_and_again(keepalive):
    before = pings()
    keepalive.start()
    until(lambda: pings() >= before + 5)
    # One each time, not a stream of them.
    start, count = time.monotonic(), pings()
    time.sleep(1)
    assert pings() - count <= (time.monotonic() - start) / 0.2 + 1
    assert keepalive.log.read_text() == "keeping the connection of lo to 127.0.0.1\n"


@needs_ping
def test_nothing_is_sent_without_wifi_and_it_goes_on_with_it(keepalive):
    keepalive.routes.write_text(HEADER)
    before = pings()
    keepalive.start()
    time.sleep(0.8)
    assert pings() == before
    # Joined, then off again.
    keepalive.routes.write_text(HEADER + LOOPBACK)
    until(lambda: pings() >= before + 2)
    keepalive.routes.write_text(HEADER)
    until(lambda: "not on Wi-Fi" in keepalive.log.read_text())
    count = pings()
    time.sleep(0.8)
    assert pings() == count
    assert keepalive.process.poll() is None


@needs_ping
def test_a_cable_is_left_alone(keepalive):
    (keepalive.devices / "lo" / "phy80211").rmdir()
    before = pings()
    keepalive.start()
    time.sleep(0.8)
    assert pings() == before


@needs_ping
def test_a_message_that_cannot_be_sent_does_not_end_it(keepalive):
    # A device that has gone since the routes were read.
    (keepalive.devices / "wlan9" / "phy80211").mkdir(parents=True)
    keepalive.routes.write_text(HEADER + LOOPBACK.replace("lo\t", "wlan9\t"))
    before = pings()
    keepalive.start()
    time.sleep(0.6)
    assert keepalive.process.poll() is None
    # It goes out on its own device or not at all.
    assert pings() == before
    keepalive.routes.write_text(HEADER + LOOPBACK)
    until(lambda: pings() >= before + 2)


@needs_ping
def test_stops_at_once_when_asked(keepalive, program):
    keepalive.interval = "30"
    before = pings()
    keepalive.start()
    # The first is sent at the start, not half a minute later.
    until(lambda: pings() > before)
    started = time.monotonic()
    keepalive.process.send_signal(signal.SIGTERM)
    keepalive.process.wait(5)
    assert time.monotonic() - started < 1


def test_options(program):
    changelog = (PACKAGE / "debian" / "changelog").read_text()
    version = re.match(r"mfruitos-system \((\S+)\) ", changelog).group(1)
    shown = subprocess.run([str(program), "--version"], capture_output=True, text=True, timeout=5)
    assert shown.stdout == f"mfruitos-wifi-keepalive {version}\n"
    for wrong in ("--interval=0", "--interval=-1", "--interval=soon", "--interval=", "--interval=nan",
                  "--interval=1e99", "--other", "word"):
        result = subprocess.run([str(program), wrong], capture_output=True, text=True, timeout=5)
        assert (result.returncode, result.stdout) == (2, ""), wrong
        assert "usage: mfruitos-wifi-keepalive" in result.stderr, wrong


def test_unit_has_no_rights_and_starts_with_the_computer():
    unit = configparser.ConfigParser(strict=False, interpolation=None)
    unit.optionxform = str
    unit.read(SYSTEM / "mfruitos-wifi-keepalive.service")
    service = unit["Service"]
    # Its own 30 seconds: nothing in the unit changes them.
    assert service["ExecStart"] == "/usr/libexec/mfruitos-wifi-keepalive"
    assert service["DynamicUser"] == "yes"
    assert service["CapabilityBoundingSet"] == ""
    assert service["NoNewPrivileges"] == "yes"
    assert service["RestrictAddressFamilies"] == "AF_INET"
    assert unit["Install"]["WantedBy"] == "multi-user.target"
    source = (SYSTEM / "src" / "keepalive.c").read_text()
    assert "#define DEFAULT_INTERVAL 30.0" in source


def test_package_depends_on_what_lets_it_ping():
    control = (PACKAGE / "debian" / "control").read_text()
    depends = re.search(r"^Depends: (.*?)^\w", control, re.M | re.S).group(1)
    assert "linux-sysctl-defaults" in depends
