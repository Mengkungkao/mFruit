"""Runs the commands in docs/security/keys.md with a throwaway key.

The page is the owner's procedure for the archive signing key. Its command
blocks carry markers such as <!-- test: create 4 -->. These tests run the
marked blocks in the order a reader would, in a pseudo-terminal, with:

- a scripted pinentry that types a throwaway passphrase, or nothing where the
  page says to leave the fields empty,
- a stand-in `gh` that records its arguments and what it would upload,
- temporary folders as the USB stick and as the clone of the repository.

Then they check what the owner would end up with.

Private keys made here are throwaway keys, but they still never reach the test
output: failure messages show gpg's messages, names and counts only.
"""

import json
import os
import pty
import re
import select
import shutil
import signal
import subprocess
import sys
import tempfile
import time
from pathlib import Path

import pytest

REPO = Path(__file__).resolve().parent.parent
DOC = REPO / "docs/security/keys.md"
SHM = Path("/dev/shm")
PASSPHRASE = "throwaway test passphrase 4 CI only"
UID = "mFruit OS Archive Signing Key"
TEST_UID = "mFruit OS TEST archive key - not for users"
DAY = 86400
# apt on Trixie checks signatures with sqv under this policy.
APT_SQV_POLICY = Path("/usr/share/apt/default-sequoia.config")

pytestmark = pytest.mark.skipif(
    not (all(shutil.which(t) for t in ("gpg", "gpgv", "gpg-connect-agent", "gpgconf")) and SHM.is_dir()),
    reason="needs GnuPG and /dev/shm",
)

# Lines of the page that a test has to change. Each must stay in the page.
SUBSTITUTIONS = {
    'echo no-allow-external-cache > "$home/gpg-agent.conf"':
        'printf "no-allow-external-cache\\npinentry-program %s\\n" "$TEST_PINENTRY" > "$home/gpg-agent.conf"',
    "stick=/media/$USER/YOUR-STICK": 'stick="$TEST_STICK"',
    'file="$stick/mfruitos-archive-key-YYYY-MM-DD.tar.gpg"': 'file="$TEST_BACKUP_FILE"',
    "revocation=YOUR-REVOCATION-FILE": 'revocation="$TEST_REVOCATION"',
}

PINENTRY = r'''
import sys

PASSPHRASE = @PASSPHRASE@
desc = ""


def say(line):
    sys.stdout.write(line + "\n")
    sys.stdout.flush()


say("OK Pleased to meet you")
for line in sys.stdin:
    command, _, argument = line.rstrip("\n").partition(" ")
    command = command.upper()
    if command == "SETDESC":
        desc = argument
    if command == "GETPIN":
        # Step 6: "leave it empty and press Enter".
        if "new passphrase" not in desc.lower():
            say("D " + PASSPHRASE)
        say("OK")
    elif command == "BYE":
        say("OK")
        break
    else:
        # Includes CONFIRM: "Yes, protection is not needed".
        say("OK")
'''

GH = r'''
import json
import os
import sys

log = os.environ["TEST_GH_LOG"]
n = len([name for name in os.listdir(log) if name.endswith(".json")])
args = sys.argv[1:]
record = {"argv": args}
if not sys.stdin.isatty():
    record["stdin"] = "%03d.stdin" % n
    with open(os.path.join(log, record["stdin"]), "wb") as f:
        f.write(sys.stdin.buffer.read())
with open(os.path.join(log, "%03d.json" % n), "w") as f:
    json.dump(record, f)
if args[:1] == ["api"] and "--method" not in args:
    print("archive")
elif args[:2] == ["secret", "list"]:
    print("MFRUITOS_ARCHIVE_SIGNING_KEY\tless than a minute ago")
'''


def doc_blocks():
    """(name, step, text) for every marked block, in page order."""
    pattern = re.compile(r"^( *)<!-- test: ([a-z-]+)(?: (\d+))? -->\n\1```sh\n(.*?)\n\1```$", re.M | re.S)
    found = []
    for m in pattern.finditer(DOC.read_text()):
        indent, name, step, text = m.groups()
        text = "\n".join(line.removeprefix(indent) for line in text.splitlines())
        found.append((name, int(step) if step else None, text))
    return found


def blocks(name, steps=None):
    found = [
        text for block_name, step, text in doc_blocks()
        if block_name == name and (steps is None or step in steps)
    ]
    assert found, f"no block marked {name} {steps or ''} in {DOC}"
    return "\n".join(found)


def adapt(text):
    for old, new in SUBSTITUTIONS.items():
        text = text.replace(old, new)
    return text


def run_in_pty(script, env, cwd, timeout=180):
    """Run a bash script with a terminal, as a reader would. Returns (code, output)."""
    pid, fd = pty.fork()
    if pid == 0:
        try:
            os.chdir(cwd)
            os.execve("/bin/bash", ["bash", "--noprofile", "--norc", "-c", script], env)
        finally:
            os._exit(127)
    output = bytearray()
    deadline = time.monotonic() + timeout
    try:
        while True:
            left = deadline - time.monotonic()
            if left <= 0:
                os.kill(pid, signal.SIGKILL)
                os.waitpid(pid, 0)
                return -1, output.decode(errors="replace") + "\n[timed out]"
            ready, _, _ = select.select([fd], [], [], left)
            if not ready:
                continue
            try:
                chunk = os.read(fd, 65536)
            except OSError:
                break
            if not chunk:
                break
            output += chunk
        # Before the terminal is closed: that would hang up on bash (SIGHUP),
        # which has let go of the terminal but may still be on its way out.
        _, status = os.waitpid(pid, 0)
    finally:
        os.close(fd)
    return os.waitstatus_to_exitcode(status), output.decode(errors="replace")


def kill_agents(path):
    for home in [path, *[p for p in path.rglob("*") if p.is_dir()]]:
        if (home / "gpg-agent.conf").exists() or (home / "pubring.kbx").exists():
            subprocess.run(["gpgconf", "--homedir", str(home), "--kill", "all"], capture_output=True)
            subprocess.run(["gpgconf", "--homedir", str(home), "--remove-socketdir"], capture_output=True)


def remove(path):
    if path.is_dir():
        kill_agents(path)
        shutil.rmtree(path, ignore_errors=True)
    else:
        path.unlink(missing_ok=True)


class World:
    """The reader's computer: a stick, a clone of the repository, GitHub."""

    def __init__(self, base):
        self.base = base
        # The page works in /dev/shm. This run's part of it, so that it finds,
        # and removes, only what its own commands left there.
        self.shm = Path(tempfile.mkdtemp(prefix="mfk-shm.", dir=SHM))
        self.bin = base / "bin"
        self.home = base / "home"
        for path in (self.bin, self.home):
            path.mkdir()
        for name, body in (("pinentry", PINENTRY), ("gh", GH)):
            script = self.bin / name
            script.write_text(f"#!{sys.executable} -I\n" + body.replace("@PASSPHRASE@", repr(PASSPHRASE)))
            script.chmod(0o755)
        self.keyrings = 0

    def place(self, name):
        """A new empty folder: a stick or a GitHub log."""
        path = self.base / name
        path.mkdir()
        return path

    def clone(self, name):
        """A clone of the repository, as far as the page's commands use it."""
        path = self.place(name)
        (path / "packages/mfruitos-keyring/keys").mkdir(parents=True)
        return path

    def run(self, script, stick, clone, gh_log, **extra):
        env = {
            "PATH": f"{self.bin}:{os.environ['PATH']}",
            "HOME": str(self.home),
            "USER": "tester",
            "LC_ALL": "C.UTF-8",
            "TERM": "dumb",
            "TEST_PINENTRY": str(self.bin / "pinentry"),
            "TEST_STICK": str(stick),
            "TEST_GH_LOG": str(gh_log),
            **{key: str(value) for key, value in extra.items()},
        }
        script = adapt(script).replace(f"{SHM}/", f"{self.shm}/")
        code, output = run_in_pty("set -eux\n" + script + "\n", env, clone)
        left = list(self.shm.iterdir())
        for path in left:
            remove(path)
        if code != 0:
            tail = "\n".join(output.splitlines()[-80:])
            pytest.fail(f"the page's commands failed with exit code {code}:\n{tail}")
        return sorted(p.name for p in left)

    def keyring(self):
        self.keyrings += 1
        path = self.base / f"k{self.keyrings}"
        path.mkdir(mode=0o700)
        return Keyring(path)


class Keyring:
    def __init__(self, home):
        self.home = home

    def gpg(self, *args, passphrase=False, check=True, **kwargs):
        mode = ["--pinentry-mode", "loopback", "--passphrase", PASSPHRASE] if passphrase else ["--pinentry-mode", "error"]
        result = subprocess.run(
            ["gpg", "--homedir", str(self.home), "--batch", *mode, *args],
            capture_output=True, **kwargs,
        )
        if check and result.returncode != 0:
            pytest.fail(f"gpg {args[0]} failed:\n{result.stderr.decode(errors='replace')}")
        return result

    def colons(self, *args):
        out = self.gpg("--with-colons", *args).stdout.decode()
        return [line.split(":") for line in out.splitlines()]


def records(colons, kind):
    return [r for r in colons if r[0] == kind]


def fingerprints_after(colons, kind):
    """Fingerprints of the records of one kind (pub, sub, sec, ssb)."""
    result, take = [], False
    for r in colons:
        if r[0] == kind:
            take = True
        elif r[0] == "fpr" and take:
            result.append(r[9])
            take = False
    return result


def packet_lines(keyring, path):
    return keyring.gpg("--list-packets", str(path)).stdout.decode().splitlines()


def binding_times(keyring, path):
    """Creation times of the subkey binding signatures in a public key file."""
    times = re.findall(r"created (\d+), md5len 0, sigclass 0x18", "\n".join(packet_lines(keyring, path)))
    return sorted(int(t) for t in times)


def lifetime_days(record):
    return (int(record[6]) - int(record[5])) / DAY


def check_signature(world, signing_key, public_key):
    """Sign with the CI copy without a passphrase; gpgv and sqv check it as apt would."""
    ci = world.keyring()
    ci.gpg("--import", str(signing_key))
    sub = fingerprints_after(ci.colons("--list-secret-keys"), "ssb")[-1]
    data = ci.home / "InRelease-test"
    data.write_text("Origin: mFruit OS\nSuite: test\n")
    sig = ci.home / "InRelease-test.sig"
    ci.gpg("--local-user", sub + "!", "--detach-sign", "--output", str(sig), str(data))

    keyring = ci.home / "archive-keyring.gpg"
    keyring.write_bytes(ci.gpg("--dearmor", input=public_key.read_bytes()).stdout)
    gpgv = subprocess.run(
        ["gpgv", "--status-fd", "1", "--keyring", str(keyring), str(sig), str(data)],
        capture_output=True, text=True,
    )
    sqv = None
    if shutil.which("sqv"):
        env = dict(os.environ)
        if APT_SQV_POLICY.exists():
            env["SEQUOIA_CRYPTO_POLICY"] = str(APT_SQV_POLICY)
        sqv = subprocess.run(
            ["sqv", "--keyring", str(keyring), str(sig), str(data)],
            capture_output=True, text=True, env=env,
        )
    return gpgv, sqv


@pytest.fixture(scope="module")
def world():
    base = Path(tempfile.mkdtemp(prefix="mfk."))
    world = World(base)
    try:
        yield world
    finally:
        remove(world.shm)
        remove(base)


@pytest.fixture(scope="module")
def created(world):
    """The owner follows "Create the key", steps 1 to 10."""
    stick, clone, gh_log = world.place("stick"), world.clone("clone"), world.place("gh")
    left = world.run(blocks("create"), stick, clone, gh_log)
    backups = sorted(stick.glob("mfruitos-archive-key-*.tar.gpg"))
    calls = [json.loads(p.read_text()) for p in sorted(gh_log.glob("*.json"))]
    restored = world.place("restored")
    keyring = world.keyring()
    if len(backups) == 1:
        tar = keyring.gpg("--decrypt", str(backups[0]), passphrase=True).stdout
        subprocess.run(["tar", "-C", str(restored), "-xf", "-"], input=tar, check=True)
    return {
        "stick": stick, "clone": clone, "gh_log": gh_log, "left": left,
        "backups": backups, "calls": calls, "restored": restored,
        "public": clone / "packages/mfruitos-keyring/keys/mfruitos-archive.asc",
    }


def secret_uploads(calls, gh_log):
    return [
        gh_log / c["stdin"] for c in calls
        if c["argv"][:3] == ["secret", "set", "MFRUITOS_ARCHIVE_SIGNING_KEY"]
    ]


def test_page_has_every_marked_step():
    names = {(name, step) for name, step, _ in doc_blocks()}
    for step in range(1, 11):
        assert ("create", step) in names, f"step {step} has no marked block"
    for name in ("test-key", "drop-test-key", "missed-get", "missed-install", "restore", "extend", "replace", "revoke"):
        assert (name, None) in names, f"no block marked {name}"
    text = DOC.read_text()
    assert text.count("<!-- test:") == len(doc_blocks()), "a marker is not followed by a sh block"
    for old in SUBSTITUTIONS:
        assert old in text, f"the tests expect this line in the page: {old}"
    assert re.findall(r"mktemp -d (\S+)/", text) == [str(SHM)] * 4, "private keys are made in memory only"


def test_a_key_made_at_the_same_time_is_left_alone(world):
    """The owner may be making the real key on this computer, or another test
    run may be on its way: their folders in /dev/shm are not this run's."""
    elsewhere = Path(tempfile.mkdtemp(prefix="mfruitos-key.", dir=SHM))
    elsewhere.rmdir()
    try:
        world.run('mkdir "$TEST_ELSEWHERE"', world.place("stick-elsewhere"), world.clone("clone-elsewhere"),
                  world.place("gh-elsewhere"), TEST_ELSEWHERE=elsewhere)
        assert elsewhere.is_dir()
    finally:
        shutil.rmtree(elsewhere, ignore_errors=True)


def test_nothing_is_left_in_memory(created):
    assert created["left"] == []


def test_backup_on_the_stick(created):
    assert len(created["backups"]) == 1
    names = sorted(p.name for p in created["restored"].iterdir())
    assert names == [
        "fingerprints.txt",
        "mfruitos-archive-revocation.asc",
        "mfruitos-archive-secret.asc",
        "mfruitos-archive.asc",
    ]


def test_backup_holds_both_private_keys_with_the_passphrase(world, created):
    secret = created["restored"] / "mfruitos-archive-secret.asc"
    keyring = world.keyring()
    keyring.gpg("--import", str(secret), passphrase=True)
    colons = keyring.colons("--list-secret-keys")
    assert [r[14] for r in records(colons, "sec")] == ["+"]
    assert [r[14] for r in records(colons, "ssb")] == ["+"]
    lines = packet_lines(keyring, secret)
    assert sum("[v4 protected]" in line for line in lines) == 2


def test_key_layout(world, created):
    colons = world.keyring().colons("--show-keys", str(created["public"]))
    (pub,) = records(colons, "pub")
    (sub,) = records(colons, "sub")
    assert [r[9] for r in records(colons, "uid")] == [UID]
    assert pub[3] == sub[3] == "22"  # EdDSA: ed25519
    assert pub[11].rstrip("SCEA") == "c"  # certify only
    assert sub[11] == "s"  # sign only
    assert abs(lifetime_days(pub) - 3650) <= 1
    assert abs(lifetime_days(sub) - 730) <= 1
    fingerprints = (created["restored"] / "fingerprints.txt").read_text().split()
    assert fingerprints_after(colons, "pub")[0] in fingerprints
    assert fingerprints_after(colons, "sub")[0] in fingerprints


def test_github_environment_and_secret(created):
    argv = [c["argv"] for c in created["calls"]]
    repo = "repos/Mengkungkao/mFruit/environments/archive"
    assert [
        "api", "--method", "PUT", repo,
        "-F", "deployment_branch_policy[protected_branches]=false",
        "-F", "deployment_branch_policy[custom_branch_policies]=true",
    ] in argv
    policies = repo + "/deployment-branch-policies"
    assert ["api", "--method", "POST", policies, "-f", "name=main", "-f", "type=branch"] in argv
    assert ["api", "--method", "POST", policies, "-f", "name=mfruitos-*/*", "-f", "type=tag"] in argv
    assert [
        "secret", "set", "MFRUITOS_ARCHIVE_SIGNING_KEY", "--env", "archive", "--repo", "Mengkungkao/mFruit"
    ] in argv
    assert len(secret_uploads(created["calls"], created["gh_log"])) == 1


def test_ci_copy_holds_only_the_subkey_without_a_passphrase(world, created):
    (upload,) = secret_uploads(created["calls"], created["gh_log"])
    keyring = world.keyring()
    keyring.gpg("--import", str(upload))
    colons = keyring.colons("--list-secret-keys")
    assert [r[14] for r in records(colons, "sec")] == ["#"]  # primary key absent
    assert [r[14] for r in records(colons, "ssb")] == ["+"]
    public = world.keyring().colons("--show-keys", str(created["public"]))
    assert fingerprints_after(colons, "ssb") == fingerprints_after(public, "sub")
    lines = packet_lines(keyring, upload)
    assert any("gnu-dummy" in line for line in lines)
    assert not any("protected" in line for line in lines)


def test_apt_accepts_the_ci_signature(world, created):
    (upload,) = secret_uploads(created["calls"], created["gh_log"])
    gpgv, sqv = check_signature(world, upload, created["public"])
    assert "[GNUPG:] GOODSIG" in gpgv.stdout, gpgv.stderr
    if sqv is None:
        pytest.skip("sqv is not installed; the build container has it")
    assert sqv.returncode == 0, sqv.stderr


def test_revocation_certificate_revokes_the_key(world, created):
    clone = world.place("clone-revoke")
    shutil.copytree(created["clone"], clone, dirs_exist_ok=True)
    revocation = created["restored"] / "mfruitos-archive-revocation.asc"
    world.run(blocks("revoke"), created["stick"], clone, world.place("gh-revoke"), TEST_REVOCATION=revocation)
    revoked = clone / "packages/mfruitos-keyring/revoked/mfruitos-archive-revoked.asc"
    colons = world.keyring().colons("--show-keys", str(revoked))
    assert [r[1] for r in records(colons, "pub")] == ["r"]
    (upload,) = secret_uploads(created["calls"], created["gh_log"])
    gpgv, sqv = check_signature(world, upload, revoked)
    assert "[GNUPG:] REVKEYSIG" in gpgv.stdout  # apt treats this as a failure
    if sqv is not None:
        assert sqv.returncode != 0


def follow_on(world, created, label):
    """A later session: its own copy of the stick and the clone, and a new GitHub log."""
    stick, clone = world.place(f"stick-{label}"), world.place(f"clone-{label}")
    shutil.copytree(created["stick"], stick, dirs_exist_ok=True)
    shutil.copytree(created["clone"], clone, dirs_exist_ok=True)
    return stick, clone


def latest_backup(stick):
    return sorted(stick.glob("mfruitos-archive-key-*.tar.gpg"))[-1]


def test_extend_the_subkey(world, created):
    stick, clone = follow_on(world, created, "extend")
    gh_log = world.place("gh-extend")
    script = "\n".join([
        blocks("create", [1]), blocks("restore"), blocks("extend"), blocks("create", range(4, 11)),
    ])
    world.run(script, stick, clone, gh_log, TEST_BACKUP_FILE=latest_backup(stick))
    public = clone / "packages/mfruitos-keyring/keys/mfruitos-archive.asc"
    keyring = world.keyring()
    old = keyring.colons("--show-keys", str(created["public"]))
    new = keyring.colons("--show-keys", str(public))
    assert fingerprints_after(new, "sub") == fingerprints_after(old, "sub")
    # The extension is a new subkey binding signature, made after the first one.
    assert binding_times(keyring, public) > binding_times(keyring, created["public"])
    calls = [json.loads(p.read_text()) for p in sorted(gh_log.glob("*.json"))]
    (upload,) = secret_uploads(calls, gh_log)
    gpgv, sqv = check_signature(world, upload, public)
    assert "[GNUPG:] GOODSIG" in gpgv.stdout, gpgv.stderr
    if sqv is not None:
        assert sqv.returncode == 0, sqv.stderr


def test_planned_subkey_replacement(world, created):
    stick, clone = follow_on(world, created, "replace")
    public = clone / "packages/mfruitos-keyring/keys/mfruitos-archive.asc"

    # First session: add the subkey and publish it, but CI keeps the old one.
    gh_log = world.place("gh-replace-1")
    script = "\n".join([
        blocks("create", [1]), blocks("restore"), blocks("replace"), blocks("create", [4, 5, 7, 8, 10]),
    ])
    world.run(script, stick, clone, gh_log, TEST_BACKUP_FILE=latest_backup(stick))
    subs = fingerprints_after(world.keyring().colons("--show-keys", str(public)), "sub")
    assert len(subs) == 2
    assert list(gh_log.glob("*.json")) == []

    # Second session, weeks later: CI switches to the new subkey.
    gh_log = world.place("gh-replace-2")
    script = "\n".join([blocks("create", [1]), blocks("restore"), blocks("create", [6, 8, 9])])
    world.run(script, stick, clone, gh_log, TEST_BACKUP_FILE=latest_backup(stick))
    calls = [json.loads(p.read_text()) for p in sorted(gh_log.glob("*.json"))]
    (upload,) = secret_uploads(calls, gh_log)
    ci = world.keyring()
    ci.gpg("--import", str(upload))
    assert fingerprints_after(ci.colons("--list-secret-keys"), "ssb") == [subs[1]]
    gpgv, sqv = check_signature(world, upload, public)
    assert "[GNUPG:] GOODSIG" in gpgv.stdout, gpgv.stderr
    if sqv is not None:
        assert sqv.returncode == 0, sqv.stderr


def test_change_from_the_test_key(world):
    """"Change from the test key to the real key": until step c, CI keeps
    signing with the test key and the repository holds both public keys."""
    keys = "packages/mfruitos-keyring/keys"
    stick, clone, gh_log = world.place("stick-change"), world.clone("clone-change"), world.place("gh-change-a")
    test_key = (REPO / "tests/fixtures/test-key/mfruitos-archive-test.asc").read_bytes()
    (clone / keys / "mfruitos-archive-test.asc").write_bytes(test_key)

    # a: make the key and put its public half beside the test key's.
    world.run(blocks("create", [1, 2, 3, 4, 5, 7, 8, 10]), stick, clone, gh_log)
    assert list(gh_log.glob("*.json")) == [], "CI must keep the test key"
    assert sorted(p.name for p in (clone / keys).iterdir()) == ["mfruitos-archive-test.asc", "mfruitos-archive.asc"]
    assert (clone / keys / "mfruitos-archive-test.asc").read_bytes() == test_key

    # c, days later: the subkey comes from the backup.
    gh_log = world.place("gh-change-c")
    script = "\n".join([blocks("create", [1]), blocks("restore"), blocks("create", [6, 8, 9])])
    world.run(script, stick, clone, gh_log, TEST_BACKUP_FILE=latest_backup(stick))
    calls = [json.loads(p.read_text()) for p in sorted(gh_log.glob("*.json"))]
    (upload,) = secret_uploads(calls, gh_log)
    gpgv, sqv = check_signature(world, upload, clone / keys / "mfruitos-archive.asc")
    assert "[GNUPG:] GOODSIG" in gpgv.stdout, gpgv.stderr
    if sqv is not None:
        assert sqv.returncode == 0, sqv.stderr

    # d: the test key goes, the real one stays.
    run_git = ["git", "-C", str(clone), "-c", "user.name=t", "-c", "user.email=t@example.org"]
    subprocess.run([*run_git, "init", "--quiet"], check=True)
    subprocess.run([*run_git, "add", "."], check=True)
    subprocess.run([*run_git, "commit", "--quiet", "-m", "both keys"], check=True)
    world.run(blocks("drop-test-key"), stick, clone, gh_log)
    assert [p.name for p in (clone / keys).iterdir()] == ["mfruitos-archive.asc"]


def test_test_key(world):
    clone, gh_log = world.clone("clone-test-key"), world.place("gh-test-key")
    left = world.run(blocks("test-key"), world.place("stick-test-key"), clone, gh_log)
    assert left == []
    public = clone / "packages/mfruitos-keyring/keys/mfruitos-archive-test.asc"
    colons = world.keyring().colons("--show-keys", str(public))
    (pub,) = records(colons, "pub")
    (sub,) = records(colons, "sub")
    assert [r[9] for r in records(colons, "uid")] == [TEST_UID]
    assert pub[11].rstrip("SCEA") == "c"
    assert sub[11] == "s"
    calls = [json.loads(p.read_text()) for p in sorted(gh_log.glob("*.json"))]
    assert calls[0]["argv"] == [
        "secret", "set", "MFRUITOS_ARCHIVE_SIGNING_KEY", "--env", "archive", "--repo", "Mengkungkao/mFruit"
    ]
    (upload,) = secret_uploads(calls, gh_log)
    keyring = world.keyring()
    keyring.gpg("--import", str(upload))
    ci = keyring.colons("--list-secret-keys")
    assert [r[14] for r in records(ci, "sec")] == ["#"]
    assert [r[14] for r in records(ci, "ssb")] == ["+"]
    gpgv, sqv = check_signature(world, upload, public)
    assert "[GNUPG:] GOODSIG" in gpgv.stdout, gpgv.stderr
    if sqv is not None:
        assert sqv.returncode == 0, sqv.stderr
