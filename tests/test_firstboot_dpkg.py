"""mfruitos-firstboot and mfruitos-update installed with apt: which units
installing them turns on, what the first-boot script turns on, and what
purge takes away.

They install packages for real, so they run only in a throwaway container:
`make pkgtest` sets MFRUITOS_DPKG_TEST=1 and runs them as root after
`make packages`. apt fetches systemd, so they need the network. systemd does
not run in the container: the first-boot script runs by hand, and
tests/image/first-boot.sh boots the image's root file system instead.
"""

import os
import shutil
import subprocess
from pathlib import Path

import pytest

REPO = Path(__file__).resolve().parent.parent
OUT = REPO / "build" / "out"
WANTS = Path("/etc/systemd/system")
STATE = Path("/var/lib/mfruitos")

pytestmark = [
    pytest.mark.skipif(os.environ.get("MFRUITOS_DPKG_TEST") != "1",
                       reason="installs packages: run with make pkgtest"),
    pytest.mark.skipif(os.environ.get("MFRUITOS_DPKG_TEST") == "1" and os.geteuid() != 0,
                       reason="dpkg needs root"),
]

ENV = dict(os.environ, DEBIAN_FRONTEND="noninteractive")


def run(*args, **kw):
    kw.setdefault("check", True)
    return subprocess.run(args, capture_output=True, text=True, env=ENV, **kw)


@pytest.fixture(scope="module")
def debs(tmp_path_factory):
    found = []
    for name in ("mfruitos-update", "mfruitos-firstboot"):
        built = sorted((OUT / name).glob(f"{name}_*_all.deb"))
        assert len(built) == 1, f"expected one built {name}, found {built}: run make packages first"
        found.append(built[0])
    # apt wants a path it can read as its sandbox user.
    folder = tmp_path_factory.mktemp("debs")
    folder.chmod(0o755)
    copies = []
    for deb in found:
        copy = folder / deb.name
        shutil.copy(deb, copy)
        copy.chmod(0o644)
        copies.append(str(copy))
    run("apt-get", "update", "-q")
    return copies


def install(debs):
    run("apt-get", "install", "-y", "-q", "--no-install-recommends", *debs)


def purge():
    run("dpkg", "--purge", "mfruitos-firstboot", "mfruitos-update")


def enabled(target, unit):
    return (WANTS / f"{target}.wants" / unit).is_symlink()


def test_install_turns_on_first_boot_and_power_check_but_not_the_timer(debs):
    install(debs)
    try:
        assert enabled("multi-user.target", "mfruitos-firstboot.service")
        assert enabled("multi-user.target", "mfruitos-power-check.service")
        assert not enabled("timers.target", "mfruitos-update-check.timer")
        assert not (STATE / "firstboot-done").exists(), "the first boot has not happened yet"
    finally:
        purge()


def test_first_boot_turns_on_the_timer_and_purge_cleans_up(debs):
    install(debs)
    out = run("/usr/lib/mfruitos/firstboot").stdout
    assert "mfruitos-firstboot: done" in out
    assert enabled("timers.target", "mfruitos-update-check.timer")
    link = WANTS / "timers.target.wants" / "mfruitos-update-check.timer"
    assert os.readlink(link).endswith("/mfruitos-update-check.timer")
    assert (STATE / "firstboot-done").exists() and (STATE / "welcome").exists()

    # The welcome shows on the first login only.
    first = run("/etc/update-motd.d/15-mfruitos-welcome").stdout
    assert "Welcome to mFruit OS" in first
    assert run("/etc/update-motd.d/15-mfruitos-welcome").stdout == ""

    purge()
    assert not link.is_symlink()
    assert not enabled("multi-user.target", "mfruitos-firstboot.service")
    assert not enabled("multi-user.target", "mfruitos-power-check.service")
    assert not STATE.exists()


def test_remove_keeps_the_users_timer_choice(debs):
    """Like any configuration, the timer link stays after remove and is used
    again if the package comes back; purge takes it away."""
    install(debs)
    run("/usr/lib/mfruitos/firstboot")
    run("dpkg", "--remove", "mfruitos-firstboot", "mfruitos-update")
    link = WANTS / "timers.target.wants" / "mfruitos-update-check.timer"
    assert link.is_symlink()
    install(debs)
    assert link.exists()
    purge()
    assert not link.is_symlink()


def test_apt_removes_the_count_when_it_changes_packages(debs):
    install(debs)
    try:
        run("/usr/lib/mfruitos/firstboot")
        (STATE / "updates").write_text("3\n")
        assert "3 updates are available" in run("/etc/update-motd.d/20-mfruitos-updates").stdout
        run("apt-get", "install", "-y", "-q", "--reinstall", debs[0])
        assert not (STATE / "updates").exists()
        assert run("/etc/update-motd.d/20-mfruitos-updates").stdout == ""
    finally:
        purge()
