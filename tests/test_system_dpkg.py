"""mfruitos-system, installed with apt on Raspberry Pi OS Lite, on a real
system bus with the real polkit and raspi-config: the task's check, that a
user who is not an administrator gets a password prompt and an
administrator succeeds.

tests/session/run.sh runs this in a container made from the official image,
as root, after tests/session/inside.sh has installed the packages. There is
no systemd there: the test starts the system bus itself (dbus-daemon
--system, with Raspberry Pi OS's configuration and the package's policy),
and D-Bus starts polkitd and mfruitos-system, as root, through its launch
helper. Two users are made: an administrator (in the group sudo) and a
person who is not. The password prompt is pkttyagent's, polkit's agent for
a terminal, in a terminal of the test's own (a pty), as someone working over
SSH would see it.

With no logind there is no session at the screen, so everyone counts as
logged in from elsewhere: an administrator types their own password, which
at the screen org.mfruitos.system1.rules lets them skip (tests/device/
system.sh checks that on a Pi).
"""

import json
import os
import pty
import re
import select
import shutil
import signal
import subprocess
import textwrap
import time
import tomllib
from pathlib import Path

import pytest

REPO = Path(__file__).resolve().parent.parent
NAME = "org.mfruitos.System1"
PATH = "/org/mfruitos/System1"
SETTINGS = "org.mfruitos.System1.Settings"
POWER = "org.mfruitos.System1.Power"
PEOPLE = "org.mfruitos.System1.People"
SOCKET = Path("/run/dbus/system_bus_socket")
ADMIN, ADMIN_PASSWORD = "mfruit-admin", "admin-Pa55word"
PERSON, PERSON_PASSWORD = "mfruit-person", "person-Pa55word"

pytestmark = [
    pytest.mark.skipif(os.environ.get("MFRUITOS_SESSION_TEST") != "1",
                       reason="needs the packages installed: run tests/session/run.sh"),
    pytest.mark.skipif(os.environ.get("MFRUITOS_SESSION_TEST") == "1" and os.geteuid() != 0,
                       reason="starts the system bus and makes users: needs root"),
]


def run(*args, **kw):
    kw.setdefault("check", True)
    return subprocess.run(args, capture_output=True, text=True, **kw)


def test_files_and_dependencies():
    files = set(run("dpkg", "-L", "mfruitos-system").stdout.split())
    for path in ("/usr/libexec/mfruitos-system",
                 "/usr/share/dbus-1/interfaces/org.mfruitos.System1.Settings.xml",
                 "/usr/share/dbus-1/interfaces/org.mfruitos.System1.Power.xml",
                 "/usr/share/dbus-1/interfaces/org.mfruitos.System1.Storage.xml",
                 "/usr/share/dbus-1/interfaces/org.mfruitos.System1.Passcode.xml",
                 "/usr/share/dbus-1/interfaces/org.mfruitos.System1.People.xml",
                 "/usr/libexec/mfruitos-passcode",
                 "/usr/share/dbus-1/system-services/org.mfruitos.System1.service",
                 "/usr/share/dbus-1/system.d/org.mfruitos.System1.conf",
                 "/etc/dbus-1/system.d/mfruitos-packagekit.conf",
                 "/usr/lib/systemd/system/mfruitos-system.service",
                 "/usr/libexec/mfruitos-wifi-keepalive",
                 "/usr/lib/systemd/system/mfruitos-wifi-keepalive.service",
                 "/usr/libexec/mfruitos-screens",
                 "/usr/lib/systemd/system/mfruitos-screens.service",
                 "/usr/lib/udev/rules.d/60-mfruitos-screens.rules",
                 "/usr/libexec/mfruitos-light",
                 "/usr/lib/systemd/system/mfruitos-light.service",
                 "/usr/lib/systemd/system/mfruitos-waits.service",
                 "/usr/lib/systemd/system/mfruitos-waits.path",
                 "/usr/lib/udev/rules.d/70-mfruitos-whisplay.rules",
                 "/usr/share/dbus-1/interfaces/org.mfruitos.Light1.Warnings.xml",
                 "/usr/share/dbus-1/system.d/org.mfruitos.Light1.conf",
                 "/usr/share/polkit-1/actions/org.mfruitos.light1.policy",
                 "/usr/share/polkit-1/actions/org.mfruitos.system1.policy",
                 "/usr/share/polkit-1/rules.d/org.mfruitos.system1.rules",
                 "/usr/share/polkit-1/rules.d/org.mfruitos.packages.rules"):
        assert path in files, path
    assert Path("/usr/libexec/mfruitos-system").read_bytes()[:4] == b"\x7fELF"
    depends = run("dpkg-query", "-W", "-f", "${Depends}", "mfruitos-system").stdout
    for package in ("polkitd", "raspi-config", "libglib2.0-0"):
        assert package in depends, depends
    assert "python" not in depends
    version = run("dpkg-query", "-W", "-f", "${Version}", "mfruitos-system").stdout.strip()
    assert run("/usr/libexec/mfruitos-system", "--version").stdout.strip() == f"mfruitos-system {version}"


def test_the_wifi_connection_is_kept_from_the_installation_on(tmp_path):
    unit = "mfruitos-wifi-keepalive.service"
    assert Path(f"/etc/systemd/system/multi-user.target.wants/{unit}").is_symlink()
    # D-Bus starts the other service: it is not turned on.
    assert not Path("/etc/systemd/system/multi-user.target.wants/mfruitos-system.service").exists()
    verified = run("systemd-analyze", "verify", "--man=no", f"/usr/lib/systemd/system/{unit}", check=False)
    assert verified.returncode == 0 and unit not in verified.stderr, verified.stdout + verified.stderr
    # What lets it ping without any rights came with it.
    allowed = [line for path in Path("/usr/lib/sysctl.d").glob("*.conf") for line in path.read_text().splitlines()
               if "net.ipv4.ping_group_range" in line and not line.startswith("#")]
    assert allowed == ["-net.ipv4.ping_group_range = 0 2147483647"]

    # As nobody, with the loopback device standing for the Wi-Fi one.
    (tmp_path / "net" / "lo" / "phy80211").mkdir(parents=True)
    (tmp_path / "route").write_text("Iface\tDestination\tGateway\tFlags\tRefCnt\tUse\tMetric\tMask\n"
                                    "lo\t00000000\t0100007F\t0003\t0\t0\t600\t00000000\n")
    for folder in (tmp_path, *tmp_path.parents[:2]):
        folder.chmod(0o755)

    def pings():
        names, values = [line.split() for line in Path("/proc/net/snmp").read_text().splitlines()
                         if line.startswith("Icmp:")]
        return int(values[names.index("InEchos")])

    before = pings()
    result = run("runuser", "-u", "nobody", "--", "env", f"MFRUITOS_WIFI_ROUTES={tmp_path / 'route'}",
                 f"MFRUITOS_WIFI_DEVICES={tmp_path / 'net'}", "timeout", "2",
                 "/usr/libexec/mfruitos-wifi-keepalive", "--interval=0.2", check=False)
    assert result.returncode == 124, result.stderr  # timeout ended it
    assert result.stderr == "keeping the connection of lo to 127.0.0.1\n"
    assert 5 <= pings() - before <= 11


def test_a_screen_that_comes_back_is_looked_after(tmp_path):
    unit = "mfruitos-screens.service"
    assert Path(f"/etc/systemd/system/multi-user.target.wants/{unit}").is_symlink()
    verified = run("systemd-analyze", "verify", "--man=no", f"/usr/lib/systemd/system/{unit}", check=False)
    assert verified.returncode == 0 and unit not in verified.stderr, verified.stdout + verified.stderr
    if shutil.which("udevadm"):
        verified = run("udevadm", "verify", "/usr/lib/udev/rules.d/60-mfruitos-screens.rules", check=False)
        assert verified.returncode == 0, verified.stdout + verified.stderr
    # Without a screen there is nothing to do.
    result = run("env", f"MFRUITOS_SCREENS_DRM={tmp_path}", "timeout", "2", "/usr/libexec/mfruitos-screens")
    assert result.stdout + result.stderr == ""


def test_waits_after_wrong_passwords_end():
    """The path unit is on, and starts the service while there is a wait."""
    wants = Path("/etc/systemd/system/paths.target.wants")
    assert (wants / "mfruitos-waits.path").is_symlink()
    assert not list(Path("/etc/systemd/system").glob("*.wants/mfruitos-waits.service"))
    for unit in ("mfruitos-waits.path", "mfruitos-waits.service"):
        verified = run("systemd-analyze", "verify", "--man=no", f"/usr/lib/systemd/system/{unit}", check=False)
        assert verified.returncode == 0 and "mfruitos-waits" not in verified.stderr, verified.stdout + verified.stderr
    # Without a wait the service ends at once.
    result = run("timeout", "5", "/usr/libexec/mfruitos-passcode", "waits")
    assert result.stdout + result.stderr == ""


def test_the_light_waits_for_the_hat():
    """Nothing runs without it: udev starts the service where it is."""
    unit = "mfruitos-light.service"
    assert not list(Path("/etc/systemd/system").glob(f"*.wants/{unit}"))
    verified = run("systemd-analyze", "verify", "--man=no", f"/usr/lib/systemd/system/{unit}", check=False)
    assert verified.returncode == 0 and unit not in verified.stderr, verified.stdout + verified.stderr
    if shutil.which("udevadm"):
        verified = run("udevadm", "verify", "/usr/lib/udev/rules.d/70-mfruitos-whisplay.rules", check=False)
        assert verified.returncode == 0, verified.stdout + verified.stderr


@pytest.fixture(scope="module")
def system_bus():
    """The system bus, as systemd's dbus.service would start it, with the
    two users and Raspberry Pi OS's config.txt and cmdline.txt."""
    # With full names, as people made by Raspberry Pi's first-boot setup
    # have: polkit's agent shows "Name (user)".
    for user, password, name, groups in ((ADMIN, ADMIN_PASSWORD, "mFruit Admin", ["-G", "sudo"]),
                                         (PERSON, PERSON_PASSWORD, "mFruit Person", [])):
        run("useradd", "--create-home", "--shell", "/bin/bash", "--comment", name, *groups, user)
        subprocess.run(["chpasswd"], input=f"{user}:{password}\n", text=True, check=True)
    # The image's root file system has no boot partition; raspi-config
    # writes I2C to config.txt there.
    firmware = Path("/boot/firmware")
    firmware.mkdir(parents=True, exist_ok=True)
    for name in ("config.txt", "cmdline.txt"):
        if not (firmware / name).exists():
            shutil.copy(REPO / "tests" / "fixtures" / "pi-gen-trixie" / name, firmware / name)
    SOCKET.parent.mkdir(parents=True, exist_ok=True)
    SOCKET.unlink(missing_ok=True)
    log = open(Path(os.environ.get("MFRUITOS_TEST_OUT", "/tmp")) / "system-bus.log", "w")
    daemon = subprocess.Popen(["dbus-daemon", "--system", "--nofork", "--nopidfile"], stdout=log, stderr=log)
    deadline = time.monotonic() + 10
    while not SOCKET.exists() and time.monotonic() < deadline:
        time.sleep(0.05)
    assert SOCKET.exists(), "the system bus did not start"
    before = {"timezone": Path("/etc/timezone").read_text() if Path("/etc/timezone").exists() else None,
              "localtime": os.readlink("/etc/localtime") if os.path.islink("/etc/localtime") else None}
    yield daemon
    # Put back what the tests changed.
    if before["localtime"] is not None:
        Path("/etc/localtime").unlink(missing_ok=True)
        os.symlink(before["localtime"], "/etc/localtime")
    if before["timezone"] is not None:
        Path("/etc/timezone").write_text(before["timezone"])
    for program in ("mfruitos-system", "polkitd", "pkttyagent", "packagekitd", "accounts-daemon"):
        subprocess.run(["pkill", "-x", program])
    daemon.terminate()
    daemon.wait(10)
    log.close()


def busctl(*args, user=None, interactive=True, check=True):
    """busctl --system call, as user (root by default), its reply as JSON;
    or, with check False, the finished process."""
    argv = ["busctl", "--system", "--json=short",
            f"--allow-interactive-authorization={'yes' if interactive else 'no'}", "call", NAME, PATH, *args]
    if user is not None:
        argv = ["runuser", "-u", user, "--", *argv]
    result = subprocess.run(argv, capture_output=True, text=True, timeout=120)
    if not check:
        return result
    assert result.returncode == 0, (args, result.stderr)
    return json.loads(result.stdout)["data"] if result.stdout.strip() else []


# A terminal with polkit's agent in it: the shell registers pkttyagent for
# itself, waits until it has, then becomes busctl, so that polkit finds the
# agent for busctl's process.
WITH_AGENT = textwrap.dedent("""
    fifo=$(mktemp -u)
    mkfifo "$fifo"
    pkttyagent --process $$ --notify-fd 3 3>"$fifo" &
    cat "$fifo" >/dev/null
    rm -f "$fifo"
    exec "$@"
""")


def with_agent(user, password, *args, timeout=120):
    """busctl --system call as user, in a terminal where pkttyagent asks
    for a password; answers the first password prompt with password (a
    choice of administrator with the first). Returns busctl's exit status
    and everything the terminal showed."""
    argv = ["busctl", "--system", "call", NAME, PATH, *args]
    pid, terminal = pty.fork()
    if pid == 0:
        os.execvp("runuser", ["runuser", "-u", user, "--", "sh", "-c", WITH_AGENT, "sh", *argv])
    shown = b""
    answered = False
    chose = False
    deadline = time.monotonic() + timeout
    status = None
    while status is None:
        if time.monotonic() > deadline:
            os.kill(pid, signal.SIGKILL)
            raise AssertionError(f"timed out; the terminal showed:\n{shown.decode(errors='replace')}")
        ready, _, _ = select.select([terminal], [], [], 0.1)
        if ready:
            try:
                shown += os.read(terminal, 4096)
            except OSError:
                pass  # the terminal closed
        last = shown.rstrip().rsplit(b"\n", 1)[-1]
        if not chose and last.startswith(b"Choose identity to authenticate as"):
            # " 2.  mFruit Admin (mfruit-admin)", or " 2.  mfruit-admin"
            # for someone with no full name: the test's administrator.
            choices = [m[1] for m in re.finditer(rb"^\s*(\d+)\.\s+(.*?)\s*$", shown, re.MULTILINE)
                       if m[2] == ADMIN.encode() or m[2].endswith(f"({ADMIN})".encode())]
            assert len(choices) == 1, f"no one {ADMIN} to choose from:\n{shown.decode(errors='replace')}"
            os.write(terminal, choices[0] + b"\n")
            chose = True
        elif not answered and last.endswith(b"Password:"):
            os.write(terminal, password.encode() + b"\n")
            answered = True
        done, wait_status = os.waitpid(pid, os.WNOHANG)
        if done:
            status = os.waitstatus_to_exitcode(wait_status)
    try:
        while select.select([terminal], [], [], 0.2)[0]:
            data = os.read(terminal, 4096)
            if not data:
                break
            shown += data
    except OSError:
        pass
    os.close(terminal)
    # pkttyagent outlives busctl, as it was its child.
    subprocess.run(["pkill", "-u", user, "-x", "pkttyagent"])
    return status, shown.decode(errors="replace").replace("\r\n", "\n")


def zone():
    return busctl(SETTINGS, "Get", "s", "timezone")[0]["data"]


def test_only_root_may_own_the_name(system_bus):
    own = subprocess.run(["runuser", "-u", PERSON, "--", "busctl", "--system", "call", "org.freedesktop.DBus",
                          "/org/freedesktop/DBus", "org.freedesktop.DBus", "RequestName", "su", NAME, "0"],
                         capture_output=True, text=True, timeout=30)
    assert own.returncode != 0 and "denied" in own.stderr.lower(), own.stdout + own.stderr


def test_only_root_gives_packagekit_hints(system_bus):
    """The installed rule, with Raspberry Pi OS's configuration of the bus and
    the real PackageKit. The hint is a harmless one, for a transaction that is
    not there: who refuses the call is what counts."""
    def call(user, path, interface, *args):
        argv = ["busctl", "--system", "call", "org.freedesktop.PackageKit", path, interface, *args]
        if user:
            argv = ["runuser", "-u", user, "--", *argv]
        return subprocess.run(argv, capture_output=True, text=True, timeout=60)

    # PackageKit is there, and a person reaches it.
    made = call(PERSON, "/org/freedesktop/PackageKit", "org.freedesktop.PackageKit", "CreateTransaction")
    assert made.returncode == 0, made.stderr
    transaction = ("/1_none", "org.freedesktop.PackageKit.Transaction")
    hints = (*transaction, "SetHints", "as", "1", "background=false")
    # busctl's words for the bus's refusal.
    refused = "Access denied"
    for user in (PERSON, ADMIN):
        result = call(user, *hints)
        assert result.returncode != 0 and refused in result.stderr, (user, result.stdout + result.stderr)
        # Any other call gets through, to be told that there is none.
        result = call(user, *transaction, "Cancel")
        assert result.returncode != 0 and refused not in result.stderr, (user, result.stdout + result.stderr)
    result = call(None, *hints)
    assert refused not in result.stderr, result.stderr


def test_anyone_may_read(system_bus):
    began = time.monotonic()
    values, errors = busctl(SETTINGS, "GetAll", user=PERSON)
    print(f"GetAll as {PERSON}, with D-Bus starting the service: {(time.monotonic() - began) * 1000:.0f} ms; "
          f"unreadable here: {errors}")
    values = {k: v["data"] for k, v in values.items()}
    assert values["timezone"] and values["hostname"]
    assert values["i2c"] is False
    # D-Bus started it as root.
    owner = run("busctl", "--system", "status", NAME).stdout
    assert "UID=0" in owner, owner


def test_polkit_knows_the_actions(system_bus):
    actions = run("pkaction").stdout.split()
    for action in ("set-hostname", "set-timezone", "set-time", "set-keyboard", "raspberry-pi", "power"):
        assert f"org.mfruitos.system1.{action}" in actions, actions
    details = run("pkaction", "--action-id", "org.mfruitos.system1.set-timezone", "--verbose").stdout
    assert "implicit any:      auth_admin_keep" in details, details
    assert "implicit active:   auth_admin_keep" in details, details


def test_a_person_who_is_not_an_administrator_gets_a_password_prompt(system_bus):
    before = zone()
    new = "Australia/Sydney" if before != "Australia/Sydney" else "Europe/London"
    # Without an agent there is no one to ask.
    result = busctl(SETTINGS, "Set", "sv", "timezone", "s", new, user=PERSON, interactive=False, check=False)
    assert result.returncode != 0
    assert "org.mfruitos.system1.set-timezone needs a password" in result.stderr, result.stderr

    # With one: a prompt for an administrator's password. Their own does
    # not do.
    status, shown = with_agent(PERSON, PERSON_PASSWORD, SETTINGS, "Set", "sv", "timezone", "s", new)
    print(shown)
    assert "==== AUTHENTICATING FOR org.mfruitos.system1.set-timezone ====" in shown
    assert "A password is needed to change the time zone." in shown
    assert f"({ADMIN})" in shown and "Password:" in shown
    # The service answers org.freedesktop.DBus.Error.AccessDenied, "polkit
    # does not allow ...", which busctl, as systemd's tools do, shows as
    # "Access denied".
    assert "AUTHENTICATION FAILED" in shown
    assert status != 0 and "Call failed: Access denied" in shown, shown
    assert zone() == before

    # An administrator's password, typed for them, does.
    status, shown = with_agent(PERSON, ADMIN_PASSWORD, SETTINGS, "Set", "sv", "timezone", "s", new)
    print(shown)
    assert status == 0, shown
    assert "b false" in shown
    assert zone() == new
    assert Path("/etc/timezone").read_text().strip() == new


def test_an_administrator_succeeds(system_bus):
    before = zone()
    new = "Pacific/Auckland" if before != "Pacific/Auckland" else "Europe/London"
    status, shown = with_agent(ADMIN, ADMIN_PASSWORD, SETTINGS, "Set", "sv", "timezone", "s", new)
    print(shown)
    assert status == 0, shown
    # Not at the screen (there is no logind here), so they typed their own.
    assert f"({ADMIN})" in shown and "Password:" in shown
    assert zone() == new
    assert os.readlink("/etc/localtime").endswith(f"zoneinfo/{new}")


def test_wrong_values_ask_no_one(system_bus):
    result = busctl(SETTINGS, "Set", "sv", "hostname", "s", "bad;name", user=PERSON, check=False)
    assert result.returncode != 0 and "is not a hostname" in result.stderr


def test_root_needs_no_password_and_restart_needed(system_bus):
    # I2C with the real raspi-config, which writes config.txt.
    assert busctl(SETTINGS, "Set", "sv", "i2c", "b", "true") == [True]
    config = Path("/boot/firmware/config.txt").read_text()
    assert "\ndtparam=i2c_arm=on" in config, config
    restart = run("busctl", "--system", "--json=short", "get-property", NAME, PATH, POWER, "RestartNeeded").stdout
    assert json.loads(restart)["data"] == ["i2c"]
    assert busctl(SETTINGS, "Set", "sv", "i2c", "b", "false") == [False]
    restart = run("busctl", "--system", "--json=short", "get-property", NAME, PATH, POWER, "RestartNeeded").stdout
    assert json.loads(restart)["data"] == []
    assert "\ndtparam=i2c_arm=on" not in Path("/boot/firmware/config.txt").read_text()


def test_automatic_login_with_the_real_raspi_config(system_bus):
    # raspi-config writes the text login's drop-in for the person named, not
    # for whoever asked, and the login screen reads the same file.
    dropin = Path("/etc/systemd/system/getty@tty1.service.d/autologin.conf")
    assert not dropin.exists()
    assert busctl(SETTINGS, "Get", "s", "autologin")[0]["data"] == ""
    try:
        assert busctl(SETTINGS, "Set", "sv", "autologin", "s", PERSON) == [False]
        assert f"--autologin {PERSON} " in dropin.read_text(), dropin.read_text()
        assert busctl(SETTINGS, "Get", "s", "autologin")[0]["data"] == PERSON
        shown = subprocess.run(["/usr/libexec/mfruitos-greeter/start-greetd"], capture_output=True, text=True, timeout=30,
                               env={"PATH": os.environ["PATH"], "MFRUITOS_GREETD": "/bin/echo"})
        assert shown.stdout.split() == ["--config", "/run/mfruitos-greeter/greetd.toml"], shown
        config = tomllib.loads(Path("/run/mfruitos-greeter/greetd.toml").read_text())
        assert config["initial_session"] == {"command": "mfruitos-session", "user": PERSON}
        refused = busctl(SETTINGS, "Set", "sv", "autologin", "s", "root", check=False)
        assert refused.returncode != 0 and "is not a person who can log in" in refused.stderr, refused.stderr
    finally:
        assert busctl(SETTINGS, "Set", "sv", "autologin", "s", "") == [False]
    assert not dropin.exists()


@pytest.fixture
def logind(system_bus, tmp_path):
    """A stand-in for logind, which needs systemd: whoever is in the folder's
    logged-in.json is logged in."""
    (tmp_path / "logged-in.json").write_text("[]")
    with open(tmp_path / "logind.log", "w") as log:
        process = subprocess.Popen(["python3", str(REPO / "tests" / "fakepolkit.py"), str(tmp_path),
                                    "org.freedesktop.login1"], stdout=log, stderr=log)
        try:
            deadline = time.monotonic() + 10
            while run("busctl", "--system", "status", "org.freedesktop.login1", check=False).returncode != 0:
                assert time.monotonic() < deadline, (tmp_path / "logind.log").read_text()
                time.sleep(0.1)
            yield tmp_path
        finally:
            process.terminate()
            process.wait(10)


def password_is(login, password):
    """As PAM has it: the login screen's question, asked by another person."""
    return subprocess.run(["runuser", "-u", PERSON, "--", "su", "-c", "true", login], input=password + "\n",
                          capture_output=True, text=True, timeout=30).returncode == 0


def test_people_with_the_real_accountsservice(logind):
    """Somebody is added, changed and deleted, by AccountsService and the
    computer's own useradd, usermod and userdel."""
    def listed():
        return {login: (uid, name, administrator, here)
                for uid, login, name, administrator, here in busctl(PEOPLE, "List", user=PERSON)[0]}

    first = listed()
    assert first[ADMIN][1:] == ("mFruit Admin", True, False) and first[PERSON][1:] == ("mFruit Person", False, False)

    # Who is not an administrator needs one's password, every time.
    arguments = ("Add", "sssb", "zoe", "Zoë O'Brien", "first-Pa55word", "false")
    result = busctl(PEOPLE, *arguments, user=PERSON, interactive=False, check=False)
    assert result.returncode != 0 and "org.mfruitos.system1.users needs a password" in result.stderr, result.stderr
    status, shown = with_agent(PERSON, PERSON_PASSWORD, PEOPLE, *arguments)
    assert status != 0 and "AUTHENTICATION FAILED" in shown, shown
    assert listed() == first
    status, shown = with_agent(PERSON, ADMIN_PASSWORD, PEOPLE, *arguments)
    assert status == 0, shown
    uid, name, administrator, here = listed()["zoe"]
    try:
        assert (name, administrator, here) == ("Zoë O'Brien", False, False)
        home = Path("/home/zoe")
        # Nobody else reads their files, and the desktop's devices are theirs.
        assert home.stat().st_uid == uid and home.stat().st_mode & 0o007 == 0, oct(home.stat().st_mode)
        groups = run("id", "-nG", "zoe").stdout.split()
        assert {"audio", "video", "netdev"} <= set(groups) and "sudo" not in groups, groups
        assert password_is("zoe", "first-Pa55word") and not password_is("zoe", "another")

        busctl(PEOPLE, "SetName", "us", str(uid), "Zoë")
        busctl(PEOPLE, "SetAdministrator", "ub", str(uid), "true")
        busctl(PEOPLE, "SetPassword", "us", str(uid), "second-Pa55word")
        assert listed()["zoe"] == (uid, "Zoë", True, False)
        assert "sudo" in run("id", "-nG", "zoe").stdout.split()
        assert password_is("zoe", "second-Pa55word") and not password_is("zoe", "first-Pa55word")
        busctl(PEOPLE, "SetAdministrator", "ub", str(uid), "false")
        assert "sudo" not in run("id", "-nG", "zoe").stdout.split()

        # Not while they are logged in.
        (logind / "logged-in.json").write_text(json.dumps([uid]))
        refused = busctl(PEOPLE, "Delete", "ub", str(uid), "true", check=False)
        assert refused.returncode != 0 and "zoe is logged in" in refused.stderr, refused.stderr
        (logind / "logged-in.json").write_text("[]")

        # Their files stay, for an administrator only.
        (home / "letter.txt").write_text("Dear Ada")
        assert busctl(PEOPLE, "Delete", "ub", str(uid), "true") == ["/home/zoe"]
        assert listed() == first
        assert (home / "letter.txt").read_text() == "Dear Ada"
        assert home.stat().st_uid == 0 and home.stat().st_mode & 0o777 == 0o700
        # The next person of that name does not get them.
        refused = busctl(PEOPLE, *arguments, check=False)
        assert refused.returncode != 0 and "zoe" not in listed(), refused.stderr

        # Or their files go too.
        uid = busctl(PEOPLE, "Add", "sssb", "ben", "Ben", "third-Pa55word", "true")[0]
        assert listed()["ben"] == (uid, "Ben", True, False) and Path("/home/ben").is_dir()
        assert busctl(PEOPLE, "Delete", "ub", str(uid), "false") == [""]
        assert listed() == first and not Path("/home/ben").exists()
    finally:
        for login in ("zoe", "ben"):
            run("userdel", "--force", "--remove", login, check=False)
            shutil.rmtree(Path("/home") / login, ignore_errors=True)
