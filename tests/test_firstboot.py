"""mfruitos-firstboot and mfruitos-update: their scripts with stand-ins for
systemctl, vcgencmd and apt-get, and their systemd units. What they do at a
real boot is checked by tests/image/first-boot.sh, in a container made from
the image."""

import configparser
import os
import re
import shutil
import subprocess
from pathlib import Path

import pytest

TOP = Path(__file__).resolve().parent.parent
FIRSTBOOT = TOP / "packages" / "mfruitos-firstboot"
UPDATE = TOP / "packages" / "mfruitos-update"


def stand_in(bin_dir, name, script):
    path = bin_dir / name
    path.write_text("#!/bin/sh\n" + script)
    path.chmod(0o755)


def run(cmd, env, **kwargs):
    return subprocess.run(cmd, env=env, capture_output=True, text=True, **kwargs)


@pytest.fixture
def box(tmp_path):
    """A state folder and a PATH whose systemctl, vcgencmd and apt-get log
    their calls to calls.log."""
    bin_dir = tmp_path / "bin"
    bin_dir.mkdir()
    log = tmp_path / "calls.log"
    for name in ("systemctl",):
        stand_in(bin_dir, name, f'echo "{name} $*" >>"{log}"\n')
    env = dict(os.environ, PATH=f"{bin_dir}:{os.environ['PATH']}", MFRUITOS_STATE=str(tmp_path / "state"))
    return {"tmp": tmp_path, "bin": bin_dir, "log": log, "env": env, "state": tmp_path / "state"}


def calls(box):
    return box["log"].read_text().splitlines() if box["log"].exists() else []


# --- mfruitos-firstboot: the first-boot script --------------------------------


def test_firstboot_turns_on_the_update_check_and_leaves_the_welcome(box):
    r = run([str(FIRSTBOOT / "firstboot")], box["env"])
    assert r.returncode == 0, r.stderr
    assert "systemctl --no-reload enable mfruitos-update-check.timer" in calls(box)
    assert (box["state"] / "welcome").exists()
    assert (box["state"] / "firstboot-done").exists()
    assert not (box["state"] / "firstboot-done.new").exists()


def test_firstboot_runs_again_to_the_same_result(box):
    for _ in range(2):
        assert run([str(FIRSTBOOT / "firstboot")], box["env"]).returncode == 0
    assert sorted(p.name for p in box["state"].iterdir()) == ["firstboot-done", "welcome"]


def test_a_power_cut_before_the_end_leaves_it_to_run_again(box):
    """systemctl is cut off on the first try: no done mark, so the service
    runs it again at the next boot, and that run finishes the job."""
    stand_in(box["bin"], "systemctl", f'echo "systemctl $*" >>"{box["log"]}"; kill -9 $PPID\n')
    r = run([str(FIRSTBOOT / "firstboot")], box["env"])
    assert r.returncode != 0
    assert not (box["state"] / "firstboot-done").exists()

    stand_in(box["bin"], "systemctl", f'echo "systemctl $*" >>"{box["log"]}"\n')
    assert run([str(FIRSTBOOT / "firstboot")], box["env"]).returncode == 0
    assert (box["state"] / "firstboot-done").exists()
    assert calls(box).count("systemctl --no-reload enable mfruitos-update-check.timer") == 2


def test_a_half_written_done_mark_does_not_count(box):
    """A power cut while the mark is written can leave firstboot-done.new;
    only the renamed file stops the service."""
    box["state"].mkdir()
    (box["state"] / "firstboot-done.new").write_text("")
    unit = unit_file(FIRSTBOOT / "systemd" / "mfruitos-firstboot.service")
    assert unit["Unit"]["ConditionPathExists"] == "!/var/lib/mfruitos/firstboot-done"
    assert run([str(FIRSTBOOT / "firstboot")], box["env"]).returncode == 0
    assert sorted(p.name for p in box["state"].iterdir()) == ["firstboot-done", "welcome"]


def test_firstboot_stops_on_a_failed_step(box):
    stand_in(box["bin"], "systemctl", "exit 1\n")
    r = run([str(FIRSTBOOT / "firstboot")], box["env"])
    assert r.returncode != 0
    assert not (box["state"] / "firstboot-done").exists()


def test_firstboot_writes_the_mark_last():
    text = (FIRSTBOOT / "firstboot").read_text()
    body = text[text.index("set -eu"):]
    assert body.index("enable mfruitos-update-check.timer") < body.index("firstboot-done.new")
    assert body.index('touch "$state/welcome"') < body.index("firstboot-done.new")
    # The mark is renamed into place after a sync, and synced again.
    tail = body[body.index("firstboot-done.new"):]
    assert "mv -f" in tail and tail.rstrip().splitlines()[-2].strip() == "sync"


# --- mfruitos-firstboot: cloud-init off after the first boot ------------------

MARK = "# mfruitos-firstboot turned cloud-init off once it had set up the first boot."


@pytest.fixture
def cloud(box):
    """box, with a stand-in cloud-init whose status line and exit code the
    test sets, and an /etc/cloud of its own."""
    box["etc"] = box["tmp"] / "etc-cloud"
    box["env"]["MFRUITOS_CLOUD_ETC"] = str(box["etc"])
    box["off"] = box["etc"] / "cloud-init.disabled"

    def status(line, code):
        stand_in(box["bin"], "cloud-init",
                 f'echo "cloud-init $*" >>"{box["log"]}"\n'
                 f'[ "$1" = status ] || exit 9\n'
                 + (f'echo "{line}"\n' if line else "")
                 + f"exit {code}\n")

    box["status"] = status
    return box


def cloud_init_done(box):
    return run([str(FIRSTBOOT / "cloud-init-done")], box["env"])


@pytest.mark.parametrize("code", [0, 2], ids=["done", "done with warnings"])
def test_cloud_init_done_turns_it_off_when_it_is_done(cloud, code):
    cloud["status"]("status: done", code)
    r = cloud_init_done(cloud)
    assert r.returncode == 0, r.stderr
    assert "cloud-init status" in calls(cloud)
    text = cloud["off"].read_text()
    assert text.splitlines()[0] == MARK
    assert "Delete it" in text
    assert not cloud["off"].with_name("cloud-init.disabled.new").exists()
    assert "it is off from the next boot" in r.stdout


@pytest.mark.parametrize(
    "line, code",
    [
        ("status: error", 1),
        ("status: running", 0),
        ("status: not started", 0),
        ("status: disabled", 0),
        ("status: done", 1),
        ("", 127),
    ],
    ids=["error", "running", "not started", "disabled", "done but failing", "no cloud-init"],
)
def test_cloud_init_done_leaves_it_on_unless_it_is_done(cloud, line, code):
    cloud["status"](line, code)
    r = cloud_init_done(cloud)
    assert r.returncode == 0, r.stderr
    assert not cloud["etc"].exists() or not any(cloud["etc"].iterdir())
    assert "it stays on and runs again at the next boot" in r.stdout


def test_cloud_init_done_runs_again_to_the_same_result(cloud):
    cloud["status"]("status: done", 0)
    for _ in range(2):
        assert cloud_init_done(cloud).returncode == 0
    assert sorted(p.name for p in cloud["etc"].iterdir()) == ["cloud-init.disabled"]


def test_cloud_init_done_writes_the_switch_last():
    """The switch is written to a new file, flushed, then renamed: a power cut
    leaves at most cloud-init.disabled.new, which cloud-init ignores."""
    text = (FIRSTBOOT / "cloud-init-done").read_text()
    body = text[text.index("set -eu"):]
    assert body.index("cloud-init status") < body.index('"$off.new"')
    tail = body[body.index('cat >"$off.new"'):]
    assert tail.index("sync") < tail.index('mv -f "$off.new" "$off"')
    assert tail.rstrip().splitlines()[-2].strip() == "sync"


def test_purge_removes_only_the_switch_this_package_wrote():
    """postrm compares the first line with the one cloud-init-done writes."""
    postrm = (FIRSTBOOT / "debian" / "mfruitos-firstboot.postrm").read_text()
    assert f'= "{MARK}" ]' in postrm
    script = (FIRSTBOOT / "cloud-init-done").read_text()
    assert f"<<'EOF'\n{MARK}\n" in script


# --- the welcome in the login message -----------------------------------------


def test_welcome_shows_once(box):
    box["state"].mkdir()
    (box["state"] / "welcome").write_text("")
    script = str(FIRSTBOOT / "update-motd.d" / "15-mfruitos-welcome")
    first = run([script], box["env"])
    assert first.returncode == 0
    assert "Welcome to mFruit OS" in first.stdout
    assert "sudo apt full-upgrade" in first.stdout and "raspi-config" in first.stdout
    assert not (box["state"] / "welcome").exists()
    second = run([script], box["env"])
    assert second.returncode == 0 and second.stdout == ""


def test_no_welcome_without_the_mark(box):
    r = run([str(FIRSTBOOT / "update-motd.d" / "15-mfruitos-welcome")], box["env"])
    assert r.returncode == 0 and r.stdout == ""


# --- the power check ------------------------------------------------------------


@pytest.mark.parametrize(
    "value, expect",
    [
        ("0x0", ["no under-voltage or throttling since power-on"]),
        ("0x50000", ["now: none; since power-on: under-voltage, throttled", "power supply is too weak"]),
        ("0x50005", ["now: under-voltage, throttled; since power-on: under-voltage, throttled", "too weak"]),
        ("0x80000", ["now: none; since power-on: soft temperature limit"]),
        ("0x20002", ["now: CPU frequency capped; since power-on: CPU frequency capped"]),
    ],
)
def test_power_check_reads_get_throttled(box, value, expect):
    stand_in(box["bin"], "vcgencmd", f'[ "$1" = get_throttled ] && echo "throttled={value}"\n')
    r = run([str(FIRSTBOOT / "power-check")], box["env"])
    assert r.returncode == 0, r.stderr
    for text in expect:
        assert text in r.stdout
    if value != "0x0":
        assert r.stdout.startswith("<4>"), "a warning in the journal"
    if value in ("0x80000", "0x20002"):
        assert "too weak" not in r.stdout


def test_power_check_fails_on_odd_output(box):
    stand_in(box["bin"], "vcgencmd", 'echo "error=1 error_msg=\\"Command not registered\\""\n')
    r = run([str(FIRSTBOOT / "power-check")], box["env"])
    assert r.returncode == 1
    assert "unexpected output" in r.stdout


# --- mfruitos-update: the daily check and its line in the login message --------


SIMULATED = """Inst libfoo1 [1.0-1] (1.0-2 Debian:13.3/stable [arm64])
Inst foo [1.0-1] (1.0-2 Debian:13.3/stable [arm64])
Conf libfoo1 (1.0-2 Debian:13.3/stable [arm64])
Inst raspi-config [20261026+2] (20261201 Raspberry Pi Foundation:stable [all])
"""


def apt_stand_in(box, simulated, update_status=0):
    out = box["tmp"] / "simulated.txt"
    out.write_text(simulated)
    stand_in(
        box["bin"],
        "apt-get",
        f'echo "apt-get $*" >>"{box["log"]}"\n'
        f'case "$*" in *update*) exit {update_status} ;; *full-upgrade*) cat "{out}" ;; esac\n',
    )


def test_update_check_counts_the_upgrades(box):
    apt_stand_in(box, SIMULATED)
    r = run([str(UPDATE / "update-check")], box["env"])
    assert r.returncode == 0, r.stderr
    assert (box["state"] / "updates").read_text() == "3\n"
    assert calls(box)[0] == "apt-get update -qq"
    assert any("-s" in c.split() and "full-upgrade" in c for c in calls(box)), "a simulation only"
    assert not any(c.split()[1:] == ["upgrade"] or c.endswith(" install") for c in calls(box))


def test_update_check_writes_zero_when_up_to_date(box):
    apt_stand_in(box, "")
    assert run([str(UPDATE / "update-check")], box["env"]).returncode == 0
    assert (box["state"] / "updates").read_text() == "0\n"


def test_update_check_keeps_the_old_count_when_apt_fails(box):
    box["state"].mkdir()
    (box["state"] / "updates").write_text("7\n")
    apt_stand_in(box, SIMULATED, update_status=100)
    r = run([str(UPDATE / "update-check")], box["env"])
    assert r.returncode != 0
    assert (box["state"] / "updates").read_text() == "7\n"


def motd(box, count):
    box["state"].mkdir(exist_ok=True)
    if count is not None:
        (box["state"] / "updates").write_text(count)
    r = run([str(UPDATE / "update-motd.d" / "20-mfruitos-updates")], box["env"])
    assert r.returncode == 0, r.stderr
    return r.stdout


def test_motd_says_how_many_updates(box):
    assert motd(box, "3\n") == "3 updates are available. Install them with: sudo apt full-upgrade\n"


def test_motd_singular(box):
    assert motd(box, "1\n") == "1 update is available. Install it with: sudo apt full-upgrade\n"


@pytest.mark.parametrize("count", ["0\n", "", "x\n", None])
def test_motd_quiet_without_updates_or_a_count(box, count):
    assert motd(box, count) == ""


def test_apt_hook_removes_the_count_when_packages_change():
    # The hook removes the file that update-check writes and the motd reads.
    hook = (UPDATE / "apt.conf.d" / "50mfruitos-update").read_text()
    commands = re.findall(r'^DPkg::Post-Invoke \{ "([^"]*)"; \};$', hook, re.M)
    assert commands == ["rm -f /var/lib/mfruitos/updates"]
    for script in ("update-check", "update-motd.d/20-mfruitos-updates"):
        assert "${MFRUITOS_STATE:-/var/lib/mfruitos}" in (UPDATE / script).read_text(), script
    assert "count_file=${MFRUITOS_STATE:-/var/lib/mfruitos}/updates" in \
        (UPDATE / "update-motd.d/20-mfruitos-updates").read_text()


# --- the systemd units ------------------------------------------------------------


def unit_file(path):
    parser = configparser.ConfigParser(strict=True, interpolation=None)
    parser.optionxform = str
    parser.read_string(path.read_text())
    return parser


def test_firstboot_unit():
    unit = unit_file(FIRSTBOOT / "systemd" / "mfruitos-firstboot.service")
    assert unit["Service"]["Type"] == "oneshot"
    assert unit["Service"]["ExecStart"] == "/usr/lib/mfruitos/firstboot"
    assert unit["Unit"]["Before"] == "systemd-user-sessions.service"
    assert unit["Install"]["WantedBy"] == "multi-user.target"
    assert "TimeoutStartSec" in unit["Service"], "a hung first boot must not keep logins out for ever"


def test_cloud_init_done_unit():
    """Wanted by cloud-init.target, which runs only while cloud-init is on,
    after cloud-init's last stage, and never once the switch is there."""
    unit = unit_file(FIRSTBOOT / "systemd" / "mfruitos-cloud-init-done.service")
    assert unit["Service"]["Type"] == "oneshot"
    assert unit["Service"]["ExecStart"] == "/usr/lib/mfruitos/cloud-init-done"
    assert unit["Unit"]["After"] == "cloud-final.service"
    assert unit["Unit"]["ConditionPathExists"] == "!/etc/cloud/cloud-init.disabled"
    assert unit["Install"]["WantedBy"] == "cloud-init.target"
    assert "TimeoutStartSec" in unit["Service"]
    # Lintian calls cloud-init.target unusual, as it does for cloud-init's own
    # units; the override names this unit only.
    overrides = (FIRSTBOOT / "debian" / "mfruitos-firstboot.lintian-overrides").read_text()
    tags = [line for line in overrides.splitlines() if line and not line.startswith("#")]
    assert tags == ["mfruitos-firstboot: systemd-service-file-refers-to-unusual-wantedby-target cloud-init.target "
                    "[usr/lib/systemd/system/mfruitos-cloud-init-done.service]"]


def test_power_check_unit():
    unit = unit_file(FIRSTBOOT / "systemd" / "mfruitos-power-check.service")
    assert unit["Service"]["ExecStart"] == "/usr/lib/mfruitos/power-check"
    assert unit["Unit"]["ConditionPathExists"] == "/dev/vcio"
    assert unit["Install"]["WantedBy"] == "multi-user.target"


def test_update_check_units():
    service = unit_file(UPDATE / "systemd" / "mfruitos-update-check.service")
    timer = unit_file(UPDATE / "systemd" / "mfruitos-update-check.timer")
    assert service["Service"]["ExecStart"] == "/usr/lib/mfruitos/update-check"
    assert service["Service"]["Type"] == "oneshot"
    assert "network-online.target" in service["Unit"]["After"]
    assert timer["Timer"]["OnCalendar"] == "daily"
    assert timer["Timer"]["Persistent"] == "true"
    assert timer["Install"]["WantedBy"] == "timers.target"


def test_install_lists_every_file():
    """Each package's debian/install puts the scripts and units where the units
    and the scripts expect them."""
    for pkg, files in {
        FIRSTBOOT: {
            "firstboot": "usr/lib/mfruitos/",
            "power-check": "usr/lib/mfruitos/",
            "cloud-init-done": "usr/lib/mfruitos/",
            "update-motd.d/15-mfruitos-welcome": "etc/update-motd.d/",
            "systemd/mfruitos-firstboot.service": "usr/lib/systemd/system/",
            "systemd/mfruitos-power-check.service": "usr/lib/systemd/system/",
            "systemd/mfruitos-cloud-init-done.service": "usr/lib/systemd/system/",
        },
        UPDATE: {
            "update-check": "usr/lib/mfruitos/",
            "update-motd.d/20-mfruitos-updates": "etc/update-motd.d/",
            "apt.conf.d/50mfruitos-update": "etc/apt/apt.conf.d/",
            "systemd/mfruitos-update-check.service": "usr/lib/systemd/system/",
            "systemd/mfruitos-update-check.timer": "usr/lib/systemd/system/",
        },
    }.items():
        lines = dict(line.split() for line in (pkg / "debian" / "install").read_text().splitlines())
        assert lines == files
        for name in files:
            if not name.startswith(("systemd/", "apt.conf.d/")):
                assert os.access(pkg / name, os.X_OK), f"{pkg.name}/{name} is not executable"


def test_rules_enable_only_what_they_should():
    """The first-boot, power and cloud-init services are enabled by
    installing the package; the update timer is not: mfruitos-firstboot
    turns it on."""
    assert "dh_installsystemd --no-start\n" in (FIRSTBOOT / "debian" / "rules").read_text()
    assert "dh_installsystemd --no-enable --no-start\n" in (UPDATE / "debian" / "rules").read_text()
    depends = (FIRSTBOOT / "debian" / "control").read_text().split("\nDepends:")[1].split("\nRecommends:")[0]
    assert "mfruitos-update," in depends.split()


@pytest.mark.skipif(not shutil.which("systemd-analyze"), reason="needs systemd-analyze")
def test_units_pass_systemd_analyze(tmp_path):
    units = list((FIRSTBOOT / "systemd").iterdir()) + list((UPDATE / "systemd").iterdir())
    root = tmp_path / "root"
    for d in ("usr/lib/systemd/system", "usr/lib/mfruitos"):
        (root / d).mkdir(parents=True)
    for u in units:
        shutil.copy(u, root / "usr/lib/systemd/system" / u.name)
    for script in (FIRSTBOOT / "firstboot", FIRSTBOOT / "power-check", FIRSTBOOT / "cloud-init-done",
                   UPDATE / "update-check"):
        shutil.copy(script, root / "usr/lib/mfruitos" / script.name)
    r = run(
        ["systemd-analyze", "verify", f"--root={root}", "--man=no", *[u.name for u in units]],
        dict(os.environ, SYSTEMD_LOG_LEVEL="warning"),
    )
    problems = [
        line for line in (r.stdout + r.stderr).splitlines()
        if "mfruitos" in line and "not found" not in line.lower()
    ]
    assert not problems, "\n".join(problems)
