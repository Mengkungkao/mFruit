"""The script of mfruitos-store-pi-apps, which mFruit Store runs for the apps of
Pi-Apps: applications/mfruit-store/pi-apps/. It runs here with a small Pi-Apps
of the tests' own, cloned from a folder, and a stand-in for sudo: nothing
reaches the network, and nothing runs as root."""

import os
import re
import shutil
import subprocess
import time
from pathlib import Path

import pytest

REPO = Path(__file__).resolve().parent.parent
PLUGIN = REPO / "applications" / "mfruit-store" / "pi-apps"

pytestmark = pytest.mark.skipif(not (shutil.which("git") and shutil.which("script") and shutil.which("flock")),
                                reason="needs git, script and flock")

MANAGE = r"""#!/bin/bash
# As Pi-Apps' own: what is installed is in data/status.
echo "os $__os_id $__os_release $__os_codename"
echo "counts $(cat "$DIRECTORY/data/settings/Enable analytics")"
[ -t 1 ] && echo "on a terminal"
"$DIRECTORY/apps/$2/$1" || { echo corrupted >"$DIRECTORY/data/status/$2"; exit 1; }
mkdir -p "$DIRECTORY/data/status"
echo "${1}ed" >"$DIRECTORY/data/status/$2"
"""

SUDO = r"""#!/bin/bash
# Writes down what it was asked, and asks for the password as sudo -A does.
echo "$*" >>"$SUDO_LOG"
case " $* " in
*" -k "*) exit 0 ;;
*" -n "*) exit 1 ;;
esac
[ "$1" = -A ] || exit 1
"$SUDO_ASKPASS" "[sudo] password" >/dev/null || exit 1
shift
"$@"
"""


class PiApps:
    def __init__(self, tmp):
        self.tmp = tmp
        self.source = tmp / "source"
        self.helper = tmp / "plugin"
        shutil.copytree(PLUGIN, self.helper)
        self.ask = self.helper / "mfruit-store-password"
        self.script(self.ask, "echo secret")
        self.script(tmp / "sudo", SUDO)
        self.script(self.source / "manage", MANAGE)
        self.app("Good App", 'sudo true; mkdir -p "$HOME/.local/share/applications"\n'
                 'printf "[Desktop Entry]\\nName=Good App\\n" >"$HOME/.local/share/applications/good.desktop"')
        self.app("Bad", "echo it went wrong; exit 1")
        self.git("init", "-q", "-b", "master")
        self.commit()
        self.env = {
            "HOME": str(tmp / "home"), "PATH": os.environ["PATH"], "LC_ALL": "C.UTF-8",
            "MFRUIT_PI_APPS_URL": f"file://{self.source}", "MFRUIT_PI_APPS_SUDO": str(tmp / "sudo"),
            "SUDO_LOG": str(tmp / "sudo.log"),
        }
        (tmp / "home").mkdir()
        self.data = tmp / "home/.local/share/mfruit-store"
        self.clone = self.data / "pi-apps"

    def script(self, path, text):
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_text(text if text.startswith("#!") else f"#!/bin/bash\n{text}\n")
        path.chmod(0o755)

    def app(self, name, install):
        self.script(self.source / "apps" / name / "install", install)
        self.script(self.source / "apps" / name / "uninstall",
                    'rm -f "$HOME/.local/share/applications/good.desktop"')

    def git(self, *args):
        subprocess.run(["git", "-C", self.source, "-c", "user.name=t", "-c", "user.email=t@example.org", *args],
                       check=True, capture_output=True)

    def commit(self):
        self.git("add", "-A")
        self.git("commit", "-q", "-m", "x")

    def start(self, *args):
        return subprocess.Popen([self.helper / "pi-apps", *args], env=self.env, text=True,
                                stdin=subprocess.DEVNULL, stdout=subprocess.PIPE, stderr=subprocess.STDOUT)

    def run(self, *args):
        process = self.start(*args)
        out, _ = process.communicate(timeout=30)
        return process.returncode, out.replace("\r", "")

    def status(self, app):
        path = self.clone / "data/status" / app
        return path.read_text().strip() if path.exists() else ""

    def sudo_calls(self):
        path = Path(self.env["SUDO_LOG"])
        return path.read_text().splitlines() if path.exists() else []


@pytest.fixture
def pi(tmp_path):
    return PiApps(tmp_path)


@pytest.fixture
def fetched(pi):
    code, out = pi.run("fetch")
    assert code == 0, out
    return pi


def test_fetches_and_turns_the_counts_off(pi):
    code, out = pi.run("fetch")
    assert code == 0 and "::changed" in out
    assert (pi.clone / "apps/Good App/install").exists()
    assert (pi.clone / "data/settings/Enable analytics").read_text().strip() == "No"


def test_fetches_once_a_day(fetched):
    fetched.app("New", "true")
    fetched.commit()
    code, out = fetched.run("fetch")
    assert code == 0 and "::changed" not in out and not (fetched.clone / "apps/New").exists()
    yesterday = time.time() - 25 * 3600
    os.utime(fetched.data / "fetched", (yesterday, yesterday))
    code, out = fetched.run("fetch")
    assert code == 0 and "::changed" in out and (fetched.clone / "apps/New").exists()


def test_what_is_installed_outlives_a_fetch(fetched):
    assert fetched.run("install", "Good App")[0] == 0
    fetched.app("New", "true")
    fetched.commit()
    os.utime(fetched.data / "fetched", (0, 0))
    assert fetched.run("fetch")[0] == 0
    assert (fetched.clone / "apps/New").exists() and fetched.status("Good App") == "installed"


def test_half_a_clone_is_never_used(pi):
    pi.env["MFRUIT_PI_APPS_URL"] = f"file://{pi.tmp}/nothing"
    assert pi.run("fetch")[0] != 0
    assert not pi.clone.exists() and not (pi.data / "fetched").exists()


def test_installs_and_removes(fetched):
    code, out = fetched.run("install", "Good App")
    assert code == 0, out
    # mFruit OS is made from Debian 13; the scripts are told so.
    assert "os Debian 13 trixie" in out and "counts No" in out and "on a terminal" in out
    assert out.index("::running") < out.index("os Debian")
    assert fetched.status("Good App") == "installed"
    # What Open starts.
    assert (fetched.data / "opens/Good App").read_text().split() == ["good.desktop"]
    assert not (fetched.data / "unfinished/Good App").exists()
    code, out = fetched.run("remove", "Good App")
    assert code == 0, out
    assert fetched.status("Good App") == "uninstalled" and not (fetched.data / "opens/Good App").exists()


def test_the_password_is_asked_through_the_window_and_forgotten(fetched):
    assert fetched.run("install", "Good App")[0] == 0
    calls = fetched.sudo_calls()
    assert calls[0] == "-k" and calls[-1] == "-k" and "-A true" in calls
    assert not any("secret" in call for call in calls)


def test_cancel_at_the_password_ends_it_and_asks_no_more(fetched):
    fetched.script(fetched.ask, f'echo asked >>"{fetched.tmp}/asked"; exit 3')
    fetched.app("Asks", "sudo one; sudo two; sudo three; exit 1")
    fetched.commit()
    os.utime(fetched.data / "fetched", (0, 0))
    assert fetched.run("fetch")[0] == 0
    code, _ = fetched.run("install", "Asks")
    assert code == 3
    assert (fetched.tmp / "asked").read_text().split() == ["asked"]
    # Nothing was done, so nothing failed halfway.
    assert fetched.status("Asks") == ""


def test_cancel_stops_a_script_that_does_not_mind_a_failing_sudo(fetched):
    # Obsidian's went on, and downloaded 123 MB after Cancel.
    fetched.script(fetched.ask, "exit 3")
    fetched.app("Goes On", f'sudo one; touch "{fetched.tmp}/went-on"; sleep 5; exit 0')
    fetched.commit()
    os.utime(fetched.data / "fetched", (0, 0))
    assert fetched.run("fetch")[0] == 0
    before = time.monotonic()
    code, _ = fetched.run("install", "Goes On")
    assert code == 3 and time.monotonic() - before < 4
    assert not (fetched.tmp / "went-on").exists()
    assert fetched.status("Goes On") == "" and not (fetched.data / "unfinished/Goes On").exists()
    # The password, if there was one, is forgotten all the same.
    assert fetched.sudo_calls()[-1] == "-k"


def test_cancel_at_a_later_password_is_halfway(fetched):
    # sudo forgets the password after a while, and asks again: by then the first command was run.
    fetched.script(fetched.ask, f'[ -e "{fetched.tmp}/one" ] && exit 3; echo secret')
    fetched.app("Long", f'sudo touch "{fetched.tmp}/one"; sudo touch "{fetched.tmp}/two"; touch "{fetched.tmp}/went-on"')
    fetched.commit()
    os.utime(fetched.data / "fetched", (0, 0))
    assert fetched.run("fetch")[0] == 0
    assert fetched.run("install", "Long")[0] == 3
    assert (fetched.tmp / "one").exists()
    assert not (fetched.tmp / "two").exists() and not (fetched.tmp / "went-on").exists()
    # mFruit Store says that it was interrupted, and offers Remove.
    assert (fetched.data / "unfinished/Long").exists()
    assert fetched.sudo_calls()[-1] == "-k"


def test_cancel_leaves_an_installed_app_installed(fetched):
    assert fetched.run("install", "Good App")[0] == 0
    fetched.script(fetched.ask, "exit 3")
    fetched.script(fetched.clone / "apps/Good App/uninstall", "sudo rm x || exit 1")
    assert fetched.run("remove", "Good App")[0] == 3
    assert fetched.status("Good App") == "installed" and (fetched.data / "opens/Good App").exists()


def test_a_wrong_password_is_said_to_be_one(fetched):
    fetched.script(fetched.ask, f'echo "${{MFRUIT_PI_APPS_AGAIN:-first}}" >>"{fetched.tmp}/asked"')
    # sudo asks again itself.
    fetched.script(fetched.tmp / "sudo", '[ "$1" = -A ] || exit 0; "$SUDO_ASKPASS" x; "$SUDO_ASKPASS" x; exit 0')
    assert fetched.run("install", "Good App")[0] == 0
    assert (fetched.tmp / "asked").read_text().split() == ["first", "1"]


def test_a_window_that_does_not_open_is_no_cancel(fetched):
    fetched.script(fetched.ask, "exit 1")
    fetched.app("Asks", "sudo one || exit 1")
    fetched.commit()
    os.utime(fetched.data / "fetched", (0, 0))
    assert fetched.run("fetch")[0] == 0
    assert fetched.run("install", "Asks")[0] == 1


def test_a_failure_is_one(fetched):
    code, out = fetched.run("install", "Bad")
    assert code == 1 and "it went wrong" in out
    assert not (fetched.data / "opens/Bad").exists()


@pytest.mark.parametrize("name", ["", ".", "..", "../apps/Good App", "/etc", "--help", "Nothing", "Good App\nBad"])
def test_only_apps_that_there_are(fetched, name):
    code, _ = fetched.run("install", name)
    assert code == 2 and fetched.sudo_calls() == []


def test_waits_for_another_installation(fetched):
    fetched.app("Slow", f'while [ ! -e "{fetched.tmp}/go" ]; do sleep 0.05; done')
    fetched.commit()
    os.utime(fetched.data / "fetched", (0, 0))
    assert fetched.run("fetch")[0] == 0
    first = fetched.start("install", "Slow")
    try:
        while first.stdout.readline().strip() != "::running":
            pass
        # A power cut now would leave this behind.
        assert (fetched.data / "unfinished/Slow").exists()
        second = fetched.start("install", "Good App")
        assert second.stdout.readline().strip() == "::waiting"
        # Meanwhile a fetch does nothing: it would change the scripts that run.
        os.utime(fetched.data / "fetched", (0, 0))
        assert fetched.run("fetch")[0] == 0
    finally:
        (fetched.tmp / "go").touch()
    out, _ = second.communicate(timeout=30)
    first.communicate(timeout=30)
    assert first.returncode == 0 and second.returncode == 0 and "::running" in out


def test_what_an_app_leaves_running_holds_nothing_up(fetched):
    fetched.app("Service", "setsid sleep 20 >/dev/null 2>&1 & exit 0")
    fetched.commit()
    os.utime(fetched.data / "fetched", (0, 0))
    assert fetched.run("fetch")[0] == 0
    assert fetched.run("install", "Service")[0] == 0
    before = time.monotonic()
    assert fetched.run("install", "Good App")[0] == 0
    assert time.monotonic() - before < 10


def test_every_hidden_app_has_a_reason():
    lines = [line for line in (PLUGIN / "hidden").read_text().splitlines() if line and not line.startswith("#")]
    assert lines
    for line in lines:
        assert re.fullmatch(r"[^|]+\|[^|]{10,}", line), line
    names = [line.split("|")[0] for line in lines]
    assert len(names) == len(set(names)) and "Downgrade Chromium" in names
