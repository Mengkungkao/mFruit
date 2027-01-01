"""Tests for the mFruit OS archive (build/archive/) and the base packages.

The archive tests publish small packages with build/archive/publish.sh to a
local git repository that stands in for the gh-pages branch, sign them with a
throwaway key, serve the result over HTTP and point APT at it, without root.
They need reprepro, debhelper, gpg and apt, which the build container has;
without them they are skipped. sqv, the verifier APT uses on Trixie, is
checked when it is installed.
"""

import functools
import gzip
import html
import http.server
import json
import os
import re
import shutil
import subprocess
import threading
import time
import types
from pathlib import Path

import pytest

TOP = Path(__file__).resolve().parent.parent
PUBLISH = TOP / "build/archive/publish.sh"
CHECK = TOP / "build/archive/check-archive.py"
WAIT = TOP / "build/archive/wait-for-pages.sh"
DEARMOR = TOP / "packages/mfruitos-keyring/debian/dearmor.sh"
KEYS = TOP / "packages/mfruitos-keyring/keys"
SOURCES = TOP / "packages/mfruitos-archive/apt/mfruitos.sources"
PREFERENCES = TOP / "packages/mfruitos-archive/apt/mfruitos.pref"
OS_RELEASE = TOP / "packages/mfruitos-branding/os-release"
KEYS_PAGE = TOP / "docs/security/keys.md"
DEVICE_CHECK = TOP / "tests/device/archive-key-pi.sh"
# The public half of the real test key, and an archive that key signed.
TEST_KEY = TOP / "tests/fixtures/test-key"
URL = "https://mengkungkao.github.io/mFruit/"

needs_reprepro = pytest.mark.skipif(not shutil.which("reprepro"), reason="reprepro is not installed")
needs_debhelper = pytest.mark.skipif(not shutil.which("dh"), reason="debhelper is not installed")
needs_sqv = pytest.mark.skipif(not shutil.which("sqv"), reason="sqv is not installed")


def run(*args, check=True, **kwargs):
    kwargs.setdefault("capture_output", True)
    kwargs.setdefault("text", True)
    result = subprocess.run([str(a) for a in args], **kwargs)
    if check and result.returncode != 0:
        raise AssertionError(f"{' '.join(map(str, args))} failed:\n{result.stdout}\n{result.stderr}")
    return result


def stanzas(text):
    result, fields = [], {}
    for line in text.splitlines():
        if not line.strip():
            if fields:
                result.append(fields)
            fields = {}
        elif line.startswith("#"):
            continue
        elif line[0] in " \t":
            fields[key] += "\n" + line.strip()
        else:
            key, _, value = line.partition(":")
            fields[key] = value.strip() if key not in fields else fields[key] + "\n" + value.strip()
    if fields:
        result.append(fields)
    return result


def doc_block(path, name):
    return run("python3", TOP / "tests/conversion/doc-block.py", path, name).stdout


def heredoc(script, path):
    match = re.search(rf"tee {re.escape(path)} > /dev/null <<'EOF'\n(.*?\n)EOF\n", script, re.S)
    assert match, f"no heredoc for {path}"
    return match.group(1)


# The package files and the pages that repeat them


def test_bootstrap_writes_the_same_sources_file_as_the_package():
    # If they differ, dpkg asks the user which one to keep.
    script = doc_block(TOP / "docs/convert.md", "bootstrap")
    assert heredoc(script, "/etc/apt/sources.list.d/mfruitos.sources") == SOURCES.read_text()
    page = html.unescape((TOP / "build/archive/site/index.html").read_text())
    assert heredoc(page, "/etc/apt/sources.list.d/mfruitos.sources") == SOURCES.read_text()


def test_sources_file():
    (source,) = stanzas(SOURCES.read_text())
    assert source == {
        "Types": "deb",
        "URIs": URL,
        "Suites": "trixie",
        "Components": "main",
        "Signed-By": "/usr/share/keyrings/mfruitos-archive-keyring.pgp",
    }


def test_pin_covers_only_mfruitos_packages():
    (pin,) = stanzas(PREFERENCES.read_text())
    assert pin["Package"] == "mfruitos-*"
    assert pin["Pin-Priority"] == "1001"
    origins = set(re.findall(r"^Origin: (.*)$", (TOP / "build/archive/conf/distributions").read_text(), re.M))
    assert pin["Pin"] == f"release o={origins.pop()}" and not origins


def test_os_release_matches_identity_page():
    page = (TOP / "docs/identity.md").read_text()
    block = re.search(r"`/etc/os-release` for the first alpha:\n\n```sh\n(.*?)```", page, re.S).group(1)
    assert OS_RELEASE.read_text() == block
    fields = dict(line.split("=", 1) for line in OS_RELEASE.read_text().splitlines())
    assert fields["ID"] == "mfruitos"
    assert fields["ID_LIKE"] == "debian"  # installers and pip wheels read it
    assert fields["VERSION_CODENAME"] == "trixie"


def test_every_package_changelog_targets_trixie():
    for changelog in TOP.glob("packages/*/debian/changelog"):
        first = changelog.read_text().splitlines()[0]
        assert re.fullmatch(r"(mfruitos-[a-z0-9-]+) \([^)]+\) trixie; urgency=\w+", first), first
        assert first.split()[0] == changelog.parent.parent.name


# The archive key


def gpg_dearmor(path):
    return run("gpg", "--dearmor", stdin=open(path), text=False).stdout


def test_dearmor_matches_gpg(tmp_path):
    keys = sorted(KEYS.glob("*.asc"))
    assert keys, "packages/mfruitos-keyring/keys/ holds no key"
    expected = b"".join(gpg_dearmor(key) for key in keys)
    assert run("sh", DEARMOR, *keys, text=False).stdout == expected


def test_archive_key_has_a_signing_subkey():
    keyring = run("sh", DEARMOR, *sorted(KEYS.glob("*.asc")), text=False).stdout
    listing = run("gpg", "--with-colons", "--show-keys", input=keyring, text=False).stdout.decode()
    records = [line.split(":") for line in listing.splitlines()]
    assert any(r[0] == "uid" and "mFruit OS" in r[9] for r in records)
    # Field 12 holds the key's own capabilities in lower case.
    own = [(r[0], "".join(c for c in r[11] if c.islower())) for r in records if r[0] in ("pub", "sub")]
    assert own[0] == ("pub", "c"), "the primary key must only certify"
    assert ("sub", "s") in own, "a subkey must sign"


@needs_debhelper
def test_keyring_package_installs_the_key(tmp_path):
    work = tmp_path / "mfruitos-keyring-0"
    shutil.copytree(TOP / "packages/mfruitos-keyring", work)
    run("dpkg-buildpackage", "--no-sign", "--build=all", "-d", cwd=work)
    (deb,) = tmp_path.glob("mfruitos-keyring_*_all.deb")
    run("dpkg-deb", "-x", deb, tmp_path / "root")
    installed = (tmp_path / "root/usr/share/keyrings/mfruitos-archive-keyring.pgp").read_bytes()
    assert installed == b"".join(gpg_dearmor(key) for key in sorted(KEYS.glob("*.asc")))


# Publishing


class Key:
    """A throwaway signing key, made like the real one: certify-only primary
    key, sign-only subkey, no passphrase."""

    def __init__(self, base, name="mFruit OS archive test key"):
        self.home = base / f"gnupg-{name.split()[-1]}"
        self.home.mkdir(mode=0o700)
        self.gpg("--quick-generate-key", name, "ed25519", "cert", "1d")
        self.fpr = re.search(r"^fpr:+([0-9A-F]+):", self.gpg("--with-colons", "--list-secret-keys"), re.M).group(1)
        self.gpg("--quick-add-key", self.fpr, "ed25519", "sign", "1d")
        self.keys = base / f"keys-{name.split()[-1]}"
        self.keys.mkdir()
        (self.keys / "mfruitos-archive.asc").write_text(self.gpg("--armor", "--export", self.fpr))

    def gpg(self, *args):
        return run("gpg", "--homedir", self.home, "--batch", "--passphrase", "", *args).stdout

    def close(self):
        run("gpgconf", "--homedir", self.home, "--kill", "gpg-agent", check=False)


def build_package(base, name, version, arch="all"):
    """Build a tiny source and binary package with dpkg-buildpackage."""
    source = base / "src" / f"{name}-{version}"
    debian = source / "debian"
    (debian / "source").mkdir(parents=True)
    (debian / "source/format").write_text("3.0 (native)\n")
    (debian / "changelog").write_text(
        f"{name} ({version}) trixie; urgency=medium\n\n  * Test.\n\n"
        " -- Test <test@example.org>  Fri, 18 Dec 2026 12:00:00 +0000\n"
    )
    (debian / "control").write_text(
        f"Source: {name}\nSection: misc\nPriority: optional\nMaintainer: Test <test@example.org>\n"
        "Build-Depends: debhelper-compat (= 13)\nRules-Requires-Root: no\n\n"
        f"Package: {name}\nArchitecture: {arch}\nDescription: test package\n test package\n"
    )
    (debian / "rules").write_text("#!/usr/bin/make -f\n%:\n\tdh $@\n")
    (debian / "rules").chmod(0o755)
    (debian / "copyright").write_text("Test.\n")
    run("dpkg-buildpackage", "--no-sign", "-d", cwd=source)
    (changes,) = source.parent.glob(f"{name}_{version}_*.changes")
    return changes


class Archive:
    def __init__(self, base, key):
        self.base, self.key = base, key
        base.mkdir(exist_ok=True)
        self.remote = base / "remote.git"
        run("git", "init", "--quiet", "--bare", self.remote)

    def publish(self, *args, check=True, key=None, keys=None, **env):
        key = key or self.key
        environ = dict(os.environ, GNUPGHOME=str(key.home), ARCHIVE_REMOTE=str(self.remote),
                       ARCHIVE_KEYS=str(keys or self.key.keys), **env)
        return run(PUBLISH, *args, env=environ, check=check)

    def commits(self):
        return run("git", "--git-dir", self.remote, "rev-list", "gh-pages").stdout.split()

    def tree(self):
        site = self.base / "site"
        if site.exists():
            shutil.rmtree(site)
        site.mkdir()
        archive = run("git", "--git-dir", self.remote, "archive", "gh-pages", text=False).stdout
        run("tar", "-x", "-C", site, input=archive, text=False)
        return site

    def pool(self):
        return sorted(p.name for p in (self.tree() / "pool").rglob("*") if p.is_file())


class Apt:
    """APT as an ordinary user, in a directory of its own, reading the archive
    over HTTP."""

    def __init__(self, base, site, keyring, suites="trixie trixie-testing", types="deb deb-src"):
        self.root = base / "apt"
        for d in ("etc/sources.list.d", "etc/preferences.d", "etc/trusted.gpg.d", "etc/apt.conf.d",
                  "state/lists/partial", "cache/archives/partial"):
            (self.root / d).mkdir(parents=True, exist_ok=True)
        (self.root / "status").touch()
        handler = functools.partial(QuietHandler, directory=str(site))
        self.server = http.server.ThreadingHTTPServer(("127.0.0.1", 0), handler)
        threading.Thread(target=self.server.serve_forever, daemon=True).start()
        url = f"http://127.0.0.1:{self.server.server_port}/"
        text = SOURCES.read_text().replace(URL, url)
        text = text.replace("Types: deb\n", f"Types: {types}\n").replace("Suites: trixie\n", f"Suites: {suites}\n")
        text = text.replace("/usr/share/keyrings/mfruitos-archive-keyring.pgp", str(keyring))
        (self.root / "etc/sources.list.d/mfruitos.sources").write_text(text)
        shutil.copy(PREFERENCES, self.root / "etc/preferences.d/")

    def options(self):
        options = []
        for name, value in {
            "Dir::Etc": self.root / "etc", "Dir::Etc::sourcelist": "/dev/null",
            "Dir::State": self.root / "state", "Dir::Cache": self.root / "cache",
            "Dir::State::status": self.root / "status", "Debug::NoLocking": "1",
            "APT::Architecture": "arm64", "APT::Architectures::": "arm64",
        }.items():
            options += ["-o", f"{name}={value}"]
        return options

    def __call__(self, command, *args, check=True):
        return run(command, *self.options(), *args, check=check)

    def accepts_the_archive(self):
        """Whether `apt update` takes the archive, signature and all."""
        return self("apt-get", "update", "--error-on=any", check=False).returncode == 0

    def close(self):
        self.server.shutdown()


class QuietHandler(http.server.SimpleHTTPRequestHandler):
    def send_head(self):
        """Always send the file. HTTP counts whole seconds: a file replaced
        within the same second would be "not modified"."""
        del self.headers["If-Modified-Since"]
        return super().send_head()

    def log_message(self, format, *args):
        pass


def candidates(apt, package):
    """{suite: (version, priority)} for a package, from apt-cache policy."""
    result, version = {}, None
    for line in apt("apt-cache", "policy", package).stdout.splitlines():
        match = re.fullmatch(r" +(?:\*\*\* )?(\S+) (\d+)", line)
        if match:
            version = (match.group(1), int(match.group(2)))
            continue
        match = re.match(r" +\d+ \S+ (\S+)/main ", line)
        if match and version:
            result[match.group(1)] = version
    return result


@pytest.fixture
def key(tmp_path):
    key = Key(tmp_path)
    yield key
    key.close()


@pytest.fixture
def archive(tmp_path, key):
    return Archive(tmp_path, key)


@pytest.fixture
def packages(tmp_path):
    return {
        ("mfruitos-one", "1.0"): build_package(tmp_path, "mfruitos-one", "1.0"),
        ("mfruitos-one", "1.1"): build_package(tmp_path, "mfruitos-one", "1.1"),
        ("mfruitos-two", "2.0"): build_package(tmp_path, "mfruitos-two", "2.0", arch="any"),
    }


def keyring_file(base, key):
    path = base / "keyring.pgp"
    path.write_bytes(run("sh", DEARMOR, key.keys / "mfruitos-archive.asc", text=False).stdout)
    return path


@needs_reprepro
def test_empty_archive_is_signed_and_apt_reads_it(tmp_path, archive, key):
    archive.publish("export")
    site = archive.tree()
    assert sorted(p.name for p in (site / "dists").iterdir()) == ["trixie", "trixie-testing"]
    keyring = keyring_file(tmp_path, key)
    assert (site / "mfruitos-archive-keyring.pgp").read_bytes() == keyring.read_bytes()
    run("python3", CHECK, "--keyring", keyring, site)
    apt = Apt(tmp_path, site, keyring)
    try:
        apt("apt-get", "update", "--error-on=any")
    finally:
        apt.close()


@needs_reprepro
@needs_sqv
def test_apt_verifier_accepts_the_signature(tmp_path, archive, key):
    archive.publish("export")
    site = archive.tree()
    keyring = keyring_file(tmp_path, key)
    policy = "/usr/share/apt/default-sequoia.config"
    env = dict(os.environ, SEQUOIA_CRYPTO_POLICY=policy) if os.path.exists(policy) else None
    for suite in ("trixie", "trixie-testing"):
        release = site / "dists" / suite
        run("sqv", "--keyring", keyring, release / "Release.gpg", release / "Release", env=env)


@needs_reprepro
@needs_debhelper
def test_release_flow(tmp_path, archive, key, packages):
    archive.publish("include", packages["mfruitos-one", "1.0"], packages["mfruitos-two", "2.0"])
    archive.publish("promote", "mfruitos-one", "mfruitos-two/2.0")
    archive.publish("include", packages["mfruitos-one", "1.1"])
    assert len(archive.commits()) == 1, "gh-pages must hold one commit, without history"

    site = archive.tree()
    keyring = keyring_file(tmp_path, key)
    run("python3", CHECK, "--keyring", keyring,
        "--expect", "trixie/mfruitos-one/1.0", "--expect", "trixie-testing/mfruitos-one/1.1",
        "--expect", "trixie/mfruitos-two/2.0", "--expect", "trixie-testing/mfruitos-two/2.0", site)

    apt = Apt(tmp_path, site, keyring)
    try:
        apt("apt-get", "update", "--error-on=any")
        assert candidates(apt, "mfruitos-one") == {"trixie-testing": ("1.1", 1001), "trixie": ("1.0", 1001)}
        assert candidates(apt, "mfruitos-two")["trixie"] == ("2.0", 1001)
        uris = apt("apt-get", "--print-uris", "source", "mfruitos-two").stdout
        assert "mfruitos-two_2.0.dsc" in uris and "mfruitos-two_2.0.tar.xz" in uris
    finally:
        apt.close()

    # Promoting 1.1 removes 1.0 from the pool.
    assert "mfruitos-one_1.0_all.deb" in archive.pool()
    archive.publish("promote", "mfruitos-one")
    pool = archive.pool()
    assert "mfruitos-one_1.0_all.deb" not in pool and "mfruitos-one_1.0.dsc" not in pool
    assert "mfruitos-one_1.1_all.deb" in pool and "mfruitos-one_1.1.dsc" in pool
    assert len(archive.commits()) == 1


@needs_reprepro
@needs_debhelper
def test_refusals(tmp_path, archive, key, packages):
    archive.publish("include", packages["mfruitos-one", "1.1"])
    before = archive.commits()

    older = archive.publish("include", packages["mfruitos-one", "1.0"], check=False)
    assert older.returncode != 0 and "did not reach trixie-testing" in older.stderr

    binary_only = tmp_path / "binary-only.changes"
    text = packages["mfruitos-one", "1.0"].read_text()
    binary_only.write_text("\n".join(line for line in text.splitlines() if not line.endswith(".dsc")) + "\n")
    refused = archive.publish("include", binary_only, check=False)
    assert refused.returncode != 0 and "no source package" in refused.stderr

    for name in ("bash", "mfruitos-one;true", "mfruitos-one/1/2"):
        refused = archive.publish("promote", name, check=False)
        assert refused.returncode != 0, name

    missing = archive.publish("promote", "mfruitos-two", check=False)
    assert missing.returncode != 0 and "not in trixie-testing" in missing.stderr

    other = Key(tmp_path, "someone else")
    try:
        wrong_key = archive.publish("export", key=other, check=False)
    finally:
        other.close()
    assert wrong_key.returncode != 0 and "devices would reject it" in wrong_key.stderr

    assert archive.commits() == before, "a refused run must not push"


@needs_reprepro
@needs_debhelper
def test_damaged_archive_is_not_published_again(tmp_path, archive, key, packages):
    archive.publish("include", packages["mfruitos-one", "1.0"])
    clone = tmp_path / "clone"
    run("git", "clone", "--quiet", "--branch", "gh-pages", archive.remote, clone)
    (deb,) = clone.glob("pool/main/m/mfruitos-one/*.deb")
    deb.write_bytes(deb.read_bytes() + b"tampered")
    run("git", "-C", clone, "-c", "user.name=t", "-c", "user.email=t@t", "commit", "--quiet", "-am", "damage")
    run("git", "-C", clone, "push", "--quiet", "origin", "gh-pages")
    damaged = archive.publish("export", check=False)
    assert damaged.returncode != 0


# What someone who can push to gh-pages, but has no key, puts there


def test_only_signing_again_can_skip_the_check():
    """The owner names a commit in "Sign the archive again", by hand."""
    workflows = {path.name: path.read_text() for path in (TOP / ".github/workflows").glob("*.yml")}
    assert [name for name, text in workflows.items() if "ARCHIVE_TRUST_COMMIT" in text] == ["resign.yml"]
    assert "ARCHIVE_TRUST_COMMIT: ${{ inputs.trust_commit }}" in workflows["resign.yml"]
    assert "-e ARCHIVE_TRUST_COMMIT " in (TOP / "Makefile").read_text()


def change_branch(archive, change):
    """Push a commit to gh-pages without publish.sh: change() gets the files."""
    clone = archive.base / f"clone-{len(list(archive.base.glob('clone-*')))}"
    run("git", "clone", "--quiet", "--branch", "gh-pages", archive.remote, clone)
    change(clone)
    run("git", "-C", clone, "add", "--all", "--force", ".")
    run("git", "-C", clone, "-c", "user.name=t", "-c", "user.email=t@t", "commit", "--quiet", "-m", "change")
    run("git", "-C", clone, "push", "--quiet", "origin", "gh-pages")


def refuses_to_publish(archive, *args, **how):
    """What publish.sh says as it refuses, leaving the branch as it is."""
    before = archive.commits()
    result = archive.publish(*(args or ("export",)), check=False, **how)
    assert result.returncode != 0, "it signed what it did not check"
    assert archive.commits() == before, "a refused run must not push"
    return result.stderr


@pytest.fixture
def someone(tmp_path):
    key = Key(tmp_path, "someone else")
    yield key
    key.close()


@needs_reprepro
@needs_debhelper
def test_an_archive_that_someone_else_signed_is_not_signed_again(tmp_path, archive, key, someone, packages):
    archive.publish("include", packages["mfruitos-one", "1.0"])
    archive.publish("include", packages["mfruitos-two", "2.0"], key=someone,
                    keys=keys_folder(tmp_path, "both", key, someone))
    assert "is not signed by a key in" in refuses_to_publish(archive)
    assert "is not signed by a key in" in refuses_to_publish(archive, "include", packages["mfruitos-one", "1.1"])
    assert "is not signed by a key in" in refuses_to_publish(archive, "promote", "mfruitos-two")


@needs_reprepro
@needs_debhelper
@pytest.mark.parametrize("keeps_inrelease", [True, False])
def test_only_what_was_signed_is_published_again(tmp_path, archive, key, someone, packages, keeps_inrelease):
    """Release, which nobody signed here, lists one package more than
    InRelease does."""
    archive.publish("include", packages["mfruitos-one", "1.0"])
    other = Archive(tmp_path / "other", someone)
    other.publish("include", packages["mfruitos-one", "1.0"], packages["mfruitos-two", "2.0"])
    planted = other.tree()

    def plant(site):
        signed = {path: path.read_bytes() for path in site.glob("dists/*/InRelease")}
        shutil.copytree(planted / "pool", site / "pool", dirs_exist_ok=True)
        shutil.copytree(planted / "dists", site / "dists", dirs_exist_ok=True)
        for path, text in signed.items():
            path.write_bytes(text)
            if not keeps_inrelease:
                path.unlink()
    change_branch(archive, plant)
    refuses_to_publish(archive)


@needs_reprepro
@needs_debhelper
def test_a_suite_in_the_place_of_another_is_refused(archive, packages):
    """trixie-testing's own signature is good, but not for trixie: nobody
    promoted that package."""
    archive.publish("include", packages["mfruitos-one", "1.0"])

    def swap(site):
        shutil.rmtree(site / "dists/trixie")
        shutil.copytree(site / "dists/trixie-testing", site / "dists/trixie")
    change_branch(archive, swap)
    assert "is the signed index of trixie-testing" in refuses_to_publish(archive)


@needs_reprepro
def test_a_link_on_the_branch_is_refused(tmp_path, archive, key):
    """It would be followed, and a file of the computer that signs published."""
    archive.publish("export")
    secret = tmp_path / "secret"
    secret.write_text("secret")

    def link(site):
        (site / "imager").mkdir(exist_ok=True)
        (site / "imager/os-list.json").symlink_to(secret)
    change_branch(archive, link)
    assert "not a plain file" in refuses_to_publish(archive)


@needs_reprepro
def test_a_revoked_subkey_vouches_for_nothing(tmp_path, archive, key):
    """The CI copy leaked: whoever has it can sign what they like."""
    archive.publish("export")
    run("gpg", "--homedir", key.home, "--batch", "--no-tty", "--passphrase", "", "--command-fd", "0",
        "--pinentry-mode", "loopback", "--edit-key", key.fpr,
        input="key 1\nrevkey\ny\n1\n\ny\nsave\n")
    assert re.search(r"^sub:r:", key.gpg("--with-colons", "--list-keys"), re.M), "the subkey is revoked"
    key.gpg("--quick-add-key", key.fpr, "ed25519", "sign", "1d")
    (key.keys / "mfruitos-archive.asc").write_text(key.gpg("--armor", "--export", key.fpr))
    assert "is not signed by a key in" in refuses_to_publish(archive)


@needs_reprepro
@needs_debhelper
def test_the_owner_vouches_for_one_commit(tmp_path, archive, key, real_key, packages):
    """After a theft no signature counts, and the owner names the state of the
    archive that they know."""
    archive.publish("include", packages["mfruitos-one", "1.0"])
    (known,) = archive.commits()
    only_real = keys_folder(tmp_path, "only-real", real_key)
    how = {"key": real_key, "keys": only_real}
    assert "is not signed by a key in" in refuses_to_publish(archive, **how)
    for wrong in ("0" * 40, known[:12], "gh-pages"):
        refuses_to_publish(archive, ARCHIVE_TRUST_COMMIT=wrong, **how)
    archive.publish("export", ARCHIVE_TRUST_COMMIT=known, **how)
    assert "mfruitos-one_1.0_all.deb" in archive.pool()
    # From then on the new key's signature is enough.
    shown = archive.publish("export", **how).stdout
    assert archive.commits()[0] in shown, "the log names each state, to go back to"


@needs_reprepro
@needs_debhelper
def test_concurrent_runs_both_land(tmp_path, archive, key, packages):
    archive.publish("export")
    runs = [
        subprocess.Popen([str(PUBLISH), "include", str(changes)], cwd=TOP, stdout=subprocess.PIPE,
                         stderr=subprocess.STDOUT, text=True,
                         env=dict(os.environ, GNUPGHOME=str(key.home), ARCHIVE_REMOTE=str(archive.remote),
                                  ARCHIVE_KEYS=str(key.keys)))
        for changes in (packages["mfruitos-one", "1.0"], packages["mfruitos-two", "2.0"])
    ]
    for process in runs:
        output = process.communicate(timeout=300)[0]
        assert process.returncode == 0, output
    site = archive.tree()
    run("python3", CHECK, "--expect", "trixie-testing/mfruitos-one/1.0",
        "--expect", "trixie-testing/mfruitos-two/2.0", site)


@needs_reprepro
@needs_debhelper
def test_check_finds_a_binary_without_its_source(tmp_path, archive, packages):
    archive.publish("include", packages["mfruitos-one", "1.0"])
    site = archive.tree()
    (dsc,) = site.glob("pool/main/m/mfruitos-one/*.dsc")
    dsc.unlink()
    result = run("python3", CHECK, site, check=False)
    assert result.returncode != 0 and "mfruitos-one_1.0.dsc is missing" in result.stderr

    sources = site / "dists/trixie-testing/main/source/Sources.gz"
    sources.write_bytes(gzip.compress(b""))
    result = run("python3", CHECK, site, check=False)
    assert "has no source package mfruitos-one 1.0" in result.stderr


@needs_reprepro
@needs_debhelper
def test_wait_for_pages_follows_a_newer_push(tmp_path, archive, key, packages):
    """A publish run waits for GitHub Pages to serve its push. If another run
    pushes meanwhile, the newer push is the one to wait for, and the run's own
    package must be in it."""
    archive.publish("export")
    shutil.copytree(archive.tree(), tmp_path / "site-1")
    served = tmp_path / "served"
    served.symlink_to(tmp_path / "site-1")
    handler = functools.partial(QuietHandler, directory=str(served))
    server = http.server.ThreadingHTTPServer(("127.0.0.1", 0), handler)
    threading.Thread(target=server.serve_forever, daemon=True).start()
    env = dict(os.environ, ARCHIVE_URL=f"http://127.0.0.1:{server.server_port}",
               ARCHIVE_REMOTE=str(archive.remote), ARCHIVE_KEYS=str(key.keys), ARCHIVE_WAIT="1")
    process = None
    try:
        archive.publish("include", packages["mfruitos-one", "1.0"])
        process = subprocess.Popen([str(WAIT), "--expect", "trixie-testing/mfruitos-one/1.0"], env=env,
                                   stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True)
        time.sleep(3)
        assert process.poll() is None, process.communicate()[0]

        archive.publish("include", packages["mfruitos-two", "2.0"])
        shutil.copytree(archive.tree(), tmp_path / "site-2")
        (tmp_path / "next").symlink_to(tmp_path / "site-2")
        os.replace(tmp_path / "next", served)
        output = process.communicate(timeout=120)[0]
        assert process.returncode == 0, output
        assert "does not serve the new archive yet" in output

        result = run(WAIT, "--expect", "trixie-testing/mfruitos-one/1.1", env=env, check=False)
        assert result.returncode != 0
        assert "expected mfruitos-one 1.1" in result.stdout + result.stderr
    finally:
        if process and process.poll() is None:
            process.kill()
        server.shutdown()


@needs_reprepro
def test_imager_list_is_published_and_kept(tmp_path, archive, key):
    listing = {
        "imager": {"devices": [{"name": "Board", "tags": ["board-64bit"], "icon": "https://example.org/b.png",
                                "description": "A board", "matching_type": "inclusive", "capabilities": []}]},
        "os_list": [{"name": "mFruit OS", "description": "Test", "icon": "https://example.org/i.png",
                     "url": "https://example.org/i.img.xz", "extract_size": 2, "extract_sha256": "a" * 64,
                     "image_download_size": 1, "image_download_sha256": "b" * 64, "release_date": "2026-12-20",
                     "init_format": "cloudinit-rpi", "devices": ["board-64bit"]}],
    }
    path = tmp_path / "os-list.json"
    path.write_text(json.dumps(listing))
    result = archive.publish("imager", path, check=False)
    assert result.returncode != 0 and "publish the archive first" in result.stderr

    archive.publish("export")
    assert not (archive.tree() / "imager/os-list.json").exists()
    assert (archive.tree() / "imager/mfruitos.png").read_bytes() == \
        (TOP / "build/archive/site/imager/mfruitos.png").read_bytes()
    signed = (archive.tree() / "dists/trixie/InRelease").read_bytes()

    # It needs no signing key, and leaves the signed archive as it is.
    no_key = tmp_path / "no-key"
    no_key.mkdir(mode=0o700)
    archive.publish("imager", path, key=types.SimpleNamespace(home=no_key))
    site = archive.tree()
    assert json.loads((site / "imager/os-list.json").read_text()) == listing
    assert (site / "dists/trixie/InRelease").read_bytes() == signed
    run("python3", CHECK, "--keyring", keyring_file(tmp_path, key), site)
    # Signing the archive again, or publishing a package, keeps the list.
    archive.publish("export")
    assert json.loads((archive.tree() / "imager/os-list.json").read_text()) == listing
    assert len(archive.commits()) == 1

    # A list Imager could not use is refused, and the published one stays.
    listing["os_list"][0]["init_format"] = "systemd"
    path.write_text(json.dumps(listing))
    result = archive.publish("imager", path, check=False)
    assert result.returncode != 0 and "not a list Imager can use" in result.stderr
    assert json.loads((archive.tree() / "imager/os-list.json").read_text())["os_list"][0]["init_format"] == \
        "cloudinit-rpi"


# The change from the test key to the real key (docs/security/keys.md)


def write_keyring(path, *keys):
    path.write_bytes(run("sh", DEARMOR, *keys, text=False).stdout)
    return path


def keys_folder(base, name, *keys):
    """packages/mfruitos-keyring/keys/ with the public halves of these keys."""
    folder = base / f"keys-in-{name}"
    folder.mkdir()
    for key in keys:
        shutil.copy(key.keys / "mfruitos-archive.asc", folder / f"{key.fpr}.asc")
    return folder


def release_keyring(archive, version, folder, signed_by):
    """Publish mfruitos-keyring, as it is in the repository but with the keys
    in folder, and promote it."""
    work = archive.base / f"keyring-{version}" / f"mfruitos-keyring-{version}"
    shutil.copytree(TOP / "packages/mfruitos-keyring", work)
    shutil.rmtree(work / "keys")
    shutil.copytree(folder, work / "keys")
    (work / "debian/changelog").write_text(
        f"mfruitos-keyring ({version}) trixie; urgency=medium\n\n  * Test.\n\n"
        " -- Test <test@example.org>  Fri, 18 Dec 2026 12:00:00 +0000\n"
    )
    run("dpkg-buildpackage", "--no-sign", "-d", cwd=work)
    (changes,) = work.parent.glob("*.changes")
    archive.publish("include", changes, key=signed_by, keys=folder)
    archive.publish("promote", "mfruitos-keyring", key=signed_by, keys=folder)
    return archive.tree()


class Device:
    """A system that trusts the keys in its keyring, and gets its next keyring
    from the archive, if it accepts the archive."""

    def __init__(self, base, site, *keys):
        base.mkdir()
        self.base = base
        self.keyring = write_keyring(base / "keyring.pgp", *(k.keys / "mfruitos-archive.asc" for k in keys))
        self.apt = Apt(base, site, self.keyring, suites="trixie", types="deb")

    def upgrade(self):
        assert self.apt.accepts_the_archive()
        run("apt-get", *self.apt.options(), "download", "mfruitos-keyring", cwd=self.base)
        (deb,) = self.base.glob("mfruitos-keyring_*.deb")
        run("dpkg-deb", "-x", deb, self.base / "root")
        deb.unlink()
        shutil.copy(self.base / "root/usr/share/keyrings/mfruitos-archive-keyring.pgp", self.keyring)


@pytest.fixture
def real_key(tmp_path):
    key = Key(tmp_path, "mFruit OS stand-in for the real")
    yield key
    key.close()


def test_the_test_key_is_trusted_only_while_the_keyring_holds_it(tmp_path):
    """Once mfruitos-archive-test.asc is gone from the package, a system must
    refuse what the real test key signed. The archive here is one it signed."""
    old = TEST_KEY / "mfruitos-archive-test.asc"
    keyrings = {
        "holds": write_keyring(tmp_path / "holds.pgp", old),
        "package": write_keyring(tmp_path / "package.pgp", *sorted(KEYS.glob("*.asc"))),
    }
    accepted = {}
    for name, keyring in keyrings.items():
        (tmp_path / name).mkdir()
        apt = Apt(tmp_path / name, TEST_KEY / "archive", keyring, suites="trixie", types="deb")
        try:
            accepted[name] = apt.accepts_the_archive()
        finally:
            apt.close()
    assert accepted["holds"], "the archive must be good but for its key, or its refusal proves nothing"
    packaged = KEYS / "mfruitos-archive-test.asc"
    assert accepted["package"] == packaged.exists()
    if packaged.exists():
        assert packaged.read_bytes() == old.read_bytes()


def test_an_archive_replaced_within_the_same_second_is_read_again(tmp_path):
    """The tests publish twice within a second. APT must then check the new
    archive, not the one it already has."""
    site = shutil.copytree(TEST_KEY / "archive", tmp_path / "site")
    release = site / "dists/trixie/InRelease"
    keyring = write_keyring(tmp_path / "keyring.pgp", TEST_KEY / "mfruitos-archive-test.asc")
    apt = Apt(tmp_path, site, keyring, suites="trixie", types="deb")
    try:
        assert apt.accepts_the_archive()
        when = release.stat().st_mtime
        signed = release.read_text()
        release.write_text(signed.replace("\nDate: Mon,", "\nDate: Tue,"))
        assert release.read_text() != signed
        os.utime(release, (when, when))
        assert not apt.accepts_the_archive()
    finally:
        apt.close()


@needs_reprepro
@needs_debhelper
def test_change_from_the_test_key_to_the_real_key(tmp_path, archive, key, real_key):
    """The four steps, with a system that takes every update and one that was
    switched off during step a."""
    only_test = keys_folder(tmp_path, "only-test", key)
    both = keys_folder(tmp_path, "both", key, real_key)
    only_real = keys_folder(tmp_path, "only-real", real_key)

    site = release_keyring(archive, "0.1", only_test, signed_by=key)
    follows, missed = Device(tmp_path / "follows", site, key), Device(tmp_path / "missed", site, key)
    try:
        # a: both public keys, still signed with the test key.
        release_keyring(archive, "0.2", both, signed_by=key)
        # b: the system takes the update.
        follows.upgrade()
        # c: CI signs with the real key.
        archive.publish("export", key=real_key, keys=both)
        archive.tree()
        assert follows.apt.accepts_the_archive()
        assert not missed.apt.accepts_the_archive()
        # d: without the test key.
        release_keyring(archive, "0.3", only_real, signed_by=real_key)
        follows.upgrade()
        assert follows.apt.accepts_the_archive()

        # Nothing signed with the test key is published or accepted any more.
        refused = archive.publish("export", key=key, keys=only_real, check=False)
        assert refused.returncode != 0 and "devices would reject it" in refused.stderr
        archive.publish("export", key=key, keys=both)
        archive.tree()
        assert not follows.apt.accepts_the_archive()
    finally:
        follows.apt.close()
        missed.apt.close()


@needs_reprepro
@needs_debhelper
def test_commands_for_a_system_that_missed_the_new_key(tmp_path, archive, key, real_key):
    """The page's commands, on a system that trusts only the test key while the
    archive is signed with the real one."""
    site = release_keyring(archive, "0.3", keys_folder(tmp_path, "only-real", real_key), signed_by=real_key)
    device = Device(tmp_path / "device", site, key)
    try:
        assert not device.apt.accepts_the_archive()

        # The commands, with this device's files and addresses. sudo runs the
        # command as it is, and apt has the device's own folders.
        tools = tmp_path / "tools"
        tools.mkdir()
        options = " ".join(f"'{option}'" for option in device.apt.options())
        for name, body in {
            "sudo": 'exec "$@"',
            "apt": 'case $1 in update) set -- update --error-on=any ;; *) set -- "$1" --simulate ;; esac\n'
                   f'exec apt-get {options} "$@"',
        }.items():
            (tools / name).write_text(f"#!/bin/sh\n{body}\n")
            (tools / name).chmod(0o755)
        env = dict(os.environ, PATH=f"{tools}:{os.environ['PATH']}")
        site = f"http://127.0.0.1:{device.apt.server.server_port}/"

        def follow(name):
            script = doc_block(KEYS_PAGE, name)
            assert URL in script or "/usr/share/keyrings/mfruitos-archive-keyring.pgp" in script
            script = script.replace(URL, site)
            script = script.replace("/usr/share/keyrings/mfruitos-archive-keyring.pgp", str(device.keyring))
            return run("sh", "-eu", "-c", script, cwd=device.base, env=env).stdout

        before = device.keyring.read_bytes()
        shown = follow("missed-get")
        assert real_key.fpr in shown.replace(" ", ""), "the reader compares this with the page"
        assert device.keyring.read_bytes() == before, "nothing is trusted before the reader has compared it"
        follow("missed-install")
        assert device.apt.accepts_the_archive()
        assert device.keyring.stat().st_mode & 0o777 == 0o644
    finally:
        device.apt.close()


@needs_reprepro
def test_device_check_tells_the_steps_apart(tmp_path, archive, key, real_key):
    """tests/device/archive-key-pi.sh, on systems at each step. `ready`: CI may
    switch to the real key. `done`: the test key counts for nothing here."""
    archive.publish("export", key=real_key, keys=keys_folder(tmp_path, "real", real_key))
    test_public, real_public = TEST_KEY / "mfruitos-archive-test.asc", real_key.keys / "mfruitos-archive.asc"
    signed_by_test, signed_by_real = TEST_KEY / "archive", archive.tree()

    def check(name, wanted, site, *keys):
        base = tmp_path / f"check-{name}"
        base.mkdir()
        apt = Apt(base, site, write_keyring(base / "keyring.pgp", *keys), suites="trixie", types="deb")
        try:
            result = run("sh", DEVICE_CHECK, wanted, real_key.fpr, TEST_KEY, check=False,
                         env=dict(os.environ, MFRUITOS_SOURCES=str(apt.root / "etc/sources.list.d/mfruitos.sources")))
        finally:
            apt.close()
        failed = [line for line in result.stdout.splitlines() if line.startswith("FAIL: ")]
        assert (result.returncode != 0) == bool(failed), result.stdout + result.stderr
        assert "PASS: " in result.stdout or failed, result.stdout + result.stderr
        return failed

    assert check("upgraded", "ready", signed_by_test, test_public, real_public) == []
    assert any("does not trust the real key" in line for line in check("missed-a", "ready", signed_by_test, test_public))

    assert check("finished", "done", signed_by_real, real_public) == []
    kept = check("kept-test-key", "done", signed_by_real, test_public, real_public)
    assert any("still trusts the test key" in line for line in kept)
    assert any("accepts an archive signed with the test key" in line for line in kept)
    assert any("does not accept" in line for line in check("cut-off", "done", signed_by_real, test_public))
    unsigned = check("not-switched", "done", signed_by_test, test_public, real_public)
    assert any("not signed with the real key" in line for line in unsigned)
