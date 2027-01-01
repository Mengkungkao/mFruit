"""mFruit OS's catalogue of apps: made from catalogue/ (build/catalogue/), signed
and published beside the archive (build/archive/publish.sh), and read by
mfruit-app (platform/apps/src/catalogue.c).

Everything is served over HTTP from the test's own folder and signed with a
throwaway key. The publishing tests need reprepro and gpg, which the build
container has; without them they are skipped.
"""

import base64
import functools
import hashlib
import http.server
import importlib.util
import json
import shutil
import threading
from pathlib import Path

import pytest

from test_apps import ID, MANIFEST, Computer, build, pack  # noqa: F401
from test_archive import (CHECK, DEARMOR, TOP, WAIT, Archive, Key, change_branch, needs_reprepro,
                          refuses_to_publish, run)

spec = importlib.util.spec_from_file_location("catalogue", TOP / "build/catalogue/catalogue.py")
catalogue = importlib.util.module_from_spec(spec)
spec.loader.exec_module(catalogue)

needs_gpg = pytest.mark.skipif(not (shutil.which("gpg") and shutil.which("gpgv")), reason="gpg is not installed")
MADE = "2027-01-01T12:00:00Z"
LATER = "2027-01-02T12:00:00Z"


class Handler(http.server.SimpleHTTPRequestHandler):
    def do_GET(self):
        if self.path.startswith("/to/"):
            self.send_response(302)
            self.send_header("Location", self.path.removeprefix("/to/"))
            self.end_headers()
        else:
            super().do_GET()

    def log_message(self, format, *args):
        pass


@pytest.fixture
def web(tmp_path):
    """A folder on the web: its path, with its address as web.url."""
    folder = tmp_path / "web"
    folder.mkdir()
    server = http.server.ThreadingHTTPServer(("127.0.0.1", 0), functools.partial(Handler, directory=folder))
    threading.Thread(target=server.serve_forever, daemon=True).start()

    class Web:
        path, url = folder, f"http://127.0.0.1:{server.server_port}"
    yield Web
    server.shutdown()
    server.server_close()


@pytest.fixture
def entries(tmp_path, web):
    """catalogue/ of a repository: entries(version=...) packs Notes and names it
    there."""
    folder = tmp_path / "catalogue"
    folder.mkdir()
    (folder / "README.md").write_text("About this folder.\n")

    def add(file_name=None, **changes):
        manifest = {**MANIFEST, **changes}
        file = pack(web.path / f"{manifest['id']}-{manifest['version']}.mfruitapp", manifest)
        entry = {"url": f"{web.url}/{file.name}", "sha256": hashlib.sha256(file.read_bytes()).hexdigest()}
        path = folder / (file_name or f"{manifest['id']}.json")
        path.write_text(json.dumps(entry))
        return path
    add.folder = folder
    return add


@pytest.fixture
def make(build, entries, monkeypatch, capsys):  # noqa: F811
    monkeypatch.setattr(catalogue, "SCHEMES", ("http", "https"))

    def run_it(made=MADE, published=None):
        arguments = ["--mfruit-app", str(build / "mfruit-app"), "--made", made, str(entries.folder)]
        status = catalogue.main(arguments + (["--published", str(published)] if published else []))
        output = capsys.readouterr()
        assert (status == 0) == (not output.err.count("error:")), output.err
        return json.loads(output.out) if status == 0 else output.err
    return run_it


@pytest.fixture
def key(tmp_path):
    key = Key(tmp_path)
    yield key
    key.close()


def sign(key, content, path):
    path.parent.mkdir(parents=True, exist_ok=True)
    text = path.with_suffix(".text")
    text.write_text(content if isinstance(content, str) else json.dumps(content, indent=1))
    path.unlink(missing_ok=True)
    key.gpg("--clearsign", "--output", path, text)
    return path


# Making it -----------------------------------------------------------------------

def test_the_repositorys_own_catalogue_is_well_made():
    for path in (TOP / "catalogue").iterdir():
        if path.name != "README.md":
            entry = catalogue.read_entry(path)
            catalogue.check_url(entry["url"])


def test_it_has_what_the_manifests_say(make, entries):
    assert make() == {"format": 1, "made": MADE, "apps": []}
    entry = json.loads(entries(version="1.2", permissions=["camera"]).read_text())
    entries(id="org.example.Clock", name="Clock")
    made = make()
    assert [app["manifest"]["name"] for app in made["apps"]] == ["Clock", "Notes"]
    notes = made["apps"][1]
    assert notes["manifest"] == {**MANIFEST, "version": "1.2", "permissions": ["camera"]}
    assert (notes["url"], notes["sha256"]) == (entry["url"], entry["sha256"])
    assert notes["size"] > 100
    assert base64.b64decode(notes["icon"]) == b"<svg/>"


def test_a_large_icon_is_left_out(make, entries, web):
    """The catalogue is fetched whole by every device."""
    path = entries()
    entry = json.loads(path.read_text())
    file = pack(web.path / "large.mfruitapp", MANIFEST, picture="<svg>" + "x" * catalogue.MAX_ICON + "</svg>")
    path.write_text(json.dumps({"url": f"{web.url}/{file.name}",
                                "sha256": hashlib.sha256(file.read_bytes()).hexdigest()}))
    [app] = make()["apps"]
    assert "icon" not in app and entry["url"] != app["url"]


def test_entries_that_are_refused(make, entries, web):
    def error():
        message = make()
        assert isinstance(message, str)
        return message

    path = entries()
    good = json.loads(path.read_text())
    for entry, message in (
        ({**good, "sha256": "0" * 64}, "has the SHA-256"),
        ({**good, "sha256": good["sha256"].upper()}, '"sha256" is not one'),
        ({**good, "url": "file:///etc/passwd"}, "not an https:// address"),
        ({**good, "url": web.url + "/to/ftp://example.org/app"}, "not an https:// address"),
        ({**good, "url": web.url + "/none"}, "cannot fetch"),
        ({**good, "run": "x"}, "nothing else"),
        ([], "nothing else"),
    ):
        path.write_text(json.dumps(entry))
        assert message in error()
    path.write_text("{")
    assert "not JSON" in error()
    path.unlink()

    entries("org.example.Other.json")
    assert f"it is to be called {ID}.json" in error()
    path.with_name("org.example.Other.json").unlink()
    entries(supported_boards=["raspberry-pi-99"])
    assert "does not run on a board called raspberry-pi-99" in error()
    entries(category="toys")
    assert 'no category "toys"' in error()
    entries()
    path.with_name("run.sh").write_text("true\n")
    assert "nothing but" in error()


def test_only_https_outside_the_tests():
    assert catalogue.SCHEMES == ("https",)
    catalogue.check_url("https://github.com/a/b/releases/download/v1/b-1.0.mfruitapp")
    for url in ("http://example.org/a", "https:///a", "https://a:b@example.org/", "https://example.org/a b", "ftp://x/a"):
        with pytest.raises(catalogue.Wrong):
            catalogue.check_url(url)


@needs_gpg
def test_versions_go_on(make, entries, key, tmp_path):
    entries(version="1.10")
    published = sign(key, make(), tmp_path / "published.asc")
    assert make(published=published)["apps"]
    entries(version="1.9")
    assert "1.9 is older than 1.10" in make(published=published)
    entries(version="1.10", name="Other notes")
    assert "give this one a new version" in make(published=published)
    entries(version="1.10.1")
    assert make(published=published)["apps"]
    # An app can leave the catalogue.
    (entries.folder / f"{ID}.json").unlink()
    assert make(published=published)["apps"] == []


# Publishing it -------------------------------------------------------------------

def signed_text(site, keys, tmp_path):
    keyring, text = tmp_path / "check.pgp", tmp_path / "check.json"
    keyring.write_bytes(run("sh", DEARMOR, *sorted(keys.glob("*.asc")), text=False).stdout)
    text.unlink(missing_ok=True)
    run("gpgv", "--keyring", keyring, "--output", text, site / "catalogue/catalogue.json.asc")
    return json.loads(text.read_text())


@needs_reprepro
def test_it_is_signed_and_kept_with_the_archive(tmp_path, key):
    archive = Archive(tmp_path, key)
    file = tmp_path / "catalogue.json"
    file.write_text(json.dumps({"format": 1, "made": MADE, "apps": []}))
    result = archive.publish("catalogue", file, check=False)
    assert result.returncode != 0 and "publish the archive first" in result.stderr

    archive.publish("export")
    release = (archive.tree() / "dists/trixie/InRelease").read_bytes()
    assert not (archive.tree() / "catalogue").exists()
    assert "0 apps" in archive.publish("catalogue", file).stdout
    site = archive.tree()
    assert signed_text(site, key.keys, tmp_path) == json.loads(file.read_text())
    assert (site / "dists/trixie/InRelease").read_bytes() == release, "the archive is as it was"

    # An older one does not take the place of a newer one; what is no catalogue
    # does not either.
    file.write_text(json.dumps({"format": 1, "made": LATER, "apps": []}))
    archive.publish("catalogue", file)
    file.write_text(json.dumps({"format": 1, "made": MADE, "apps": []}))
    result = archive.publish("catalogue", file, check=False)
    assert result.returncode != 0 and "is newer than" in result.stderr
    for wrong in ("", "[]", '{"format": 2}', '{"format": 1, "made": "today", "apps": []}'):
        file.write_text(wrong)
        result = archive.publish("catalogue", file, check=False)
        assert result.returncode != 0 and "is not a catalogue" in result.stderr
    assert signed_text(archive.tree(), key.keys, tmp_path)["made"] == LATER


@needs_reprepro
def test_it_changes_to_a_new_key_with_the_archive(tmp_path, key):
    """docs/security/keys.md: both keys are trusted, then CI gets the new one
    and signs again."""
    archive = Archive(tmp_path, key)
    file = tmp_path / "catalogue.json"
    file.write_text(json.dumps({"format": 1, "made": MADE, "apps": []}))
    archive.publish("export")
    archive.publish("catalogue", file)
    other = Key(tmp_path, "mFruit OS archive test key two")
    try:
        both = tmp_path / "both"
        both.mkdir()
        shutil.copy(key.keys / "mfruitos-archive.asc", both / "old.asc")
        shutil.copy(other.keys / "mfruitos-archive.asc", both / "new.asc")
        archive.publish("export", key=other, keys=both)
        assert signed_text(archive.tree(), other.keys, tmp_path)["made"] == MADE
        # The old key is taken out; the archive goes on.
        archive.publish("export", key=other, keys=other.keys)
    finally:
        other.close()


@needs_reprepro
def test_a_revoked_keys_catalogue_is_signed_again_only_for_the_owner(tmp_path, key):
    """After a theft the old key signs for nothing: the owner names the one
    state of gh-pages that they know, and the catalogue in it comes along."""
    archive = Archive(tmp_path, key)
    file = tmp_path / "catalogue.json"
    file.write_text(json.dumps({"format": 1, "made": MADE, "apps": []}))
    archive.publish("export")
    archive.publish("catalogue", file)
    (known,) = archive.commits()
    other = Key(tmp_path, "mFruit OS archive test key two")
    try:
        how = {"key": other, "keys": other.keys}
        assert archive.publish("export", check=False, **how).returncode != 0
        archive.publish("export", ARCHIVE_TRUST_COMMIT=known, **how)
        assert signed_text(archive.tree(), other.keys, tmp_path)["made"] == MADE
        # From then on its own signature is enough.
        archive.publish("export", **how)
    finally:
        other.close()


@needs_reprepro
def test_a_catalogue_signed_with_a_revoked_subkey_is_not_signed_again(tmp_path, key):
    """gpgv alone accepts one: the archive here has our good signature, the
    catalogue that of a subkey that leaked and was revoked."""
    archive = Archive(tmp_path, key)
    archive.publish("export")
    file = tmp_path / "catalogue.json"
    file.write_text(json.dumps({"format": 1, "made": MADE, "apps": []}))
    archive.publish("catalogue", file)
    (known,) = archive.commits()
    planted = (archive.tree() / "catalogue/catalogue.json.asc").read_bytes()
    run("gpg", "--homedir", key.home, "--batch", "--no-tty", "--passphrase", "", "--command-fd", "0",
        "--pinentry-mode", "loopback", "--edit-key", key.fpr, input="key 1\nrevkey\ny\n1\n\ny\nsave\n")
    key.gpg("--quick-add-key", key.fpr, "ed25519", "sign", "1d")
    (key.keys / "mfruitos-archive.asc").write_text(key.gpg("--armor", "--export", key.fpr))
    archive.publish("export", ARCHIVE_TRUST_COMMIT=known)
    change_branch(archive, lambda site: (site / "catalogue/catalogue.json.asc").write_bytes(planted))
    assert "the published catalogue is not signed by a key in" in refuses_to_publish(archive)


@needs_reprepro
def test_a_catalogue_of_someone_elses_is_found(tmp_path, key):
    archive = Archive(tmp_path, key)
    archive.publish("export")
    other = Key(tmp_path, "Some one else")
    try:
        site = archive.tree()
        sign(other, {"format": 1, "made": MADE, "apps": []}, site / "catalogue/catalogue.json.asc")
        keyring = tmp_path / "keyring.pgp"
        keyring.write_bytes(run("sh", DEARMOR, *key.keys.glob("*.asc"), text=False).stdout)
        result = run("python3", CHECK, "--keyring", keyring, site, check=False)
        assert result.returncode == 1 and "catalogue.json.asc has no good signature" in result.stderr
    finally:
        other.close()


@needs_reprepro
def test_it_waits_for_the_catalogue_on_the_web(tmp_path, key, web):
    archive = Archive(tmp_path, key)
    file = tmp_path / "catalogue.json"
    file.write_text(json.dumps({"format": 1, "made": MADE, "apps": []}))
    archive.publish("export")
    shutil.copytree(archive.tree(), web.path, dirs_exist_ok=True)
    archive.publish("catalogue", file)

    def wait(seconds):
        return run("timeout", seconds, WAIT, check=False, env={
            "PATH": "/usr/bin:/bin", "HOME": str(tmp_path), "ARCHIVE_URL": web.url, "ARCHIVE_WAIT": "1",
            "ARCHIVE_REMOTE": str(archive.remote), "ARCHIVE_KEYS": str(key.keys)})

    assert "does not serve the new archive yet" in wait(4).stdout
    shutil.copytree(archive.tree(), web.path, dirs_exist_ok=True)
    result = wait(60)
    assert result.returncode == 0 and "catalogue: 0 apps" in result.stdout, result.stdout + result.stderr


# Reading it ----------------------------------------------------------------------

@pytest.fixture
def computer(build, tmp_path, web, key):  # noqa: F811
    (tmp_path / "computer").mkdir()
    computer = Computer(tmp_path / "computer", build / "mfruit-app-testing")
    computer.env |= {"MFRUIT_APP_CATALOGUE": f"{web.url}/catalogue/catalogue.json.asc",
                     "XDG_CACHE_HOME": str(tmp_path / "cache"), "TMPDIR": str(tmp_path / "tmp")}
    (tmp_path / "tmp").mkdir()
    keyring = computer.root / "usr/share/keyrings/mfruitos-archive-keyring.pgp"
    keyring.parent.mkdir(parents=True)
    keyring.write_bytes(run("sh", DEARMOR, *key.keys.glob("*.asc"), text=False).stdout)
    yield computer
    # Nothing that was fetched is left.
    assert list((tmp_path / "tmp").iterdir()) == []
    cache = tmp_path / "cache" / "mfruit-app"
    assert not cache.exists() or [path.name for path in cache.iterdir()] in ([], ["icons"])


@needs_gpg
def test_an_app_is_installed_and_updated_from_the_catalogue(computer, make, entries, key, web):
    served = web.path / "catalogue/catalogue.json.asc"
    assert "no catalogue here yet" in computer.fail("available")
    sign(key, make(), served)
    assert computer.do("available") == "The catalogue has no apps yet.\n"

    entries()
    entries(id="org.example.Later", name="Later", minimum_os_version="9.0")
    sign(key, make(), served)
    assert computer.do("available") == (
        "org.example.Later  1.0  Later  (Later needs mFruit OS 9.0 or later, and this is 0.1)\n"
        f"{ID}  1.0  Notes\n")
    assert "Notes 1.0" in computer.do("install", "--yes", ID)
    assert computer.do("run", ID) == "notes 1.0 \n"
    assert f"{ID}  1.0  Notes  (installed)\n" in computer.do("available")
    assert "no file and no app in the catalogue" in computer.fail("install", "--yes", "org.example.None")

    entries(version="1.1")
    sign(key, make(LATER), served)
    assert f"{ID}  1.1  Notes  (update: 1.0 is installed)\n" in computer.do("available")
    computer.do("update", "--yes", ID)
    assert computer.do("run", ID) == "notes 1.1 \n"

    # Without a connection the one that is here is shown.
    served.unlink()
    result = computer.run("available")
    assert result.returncode == 0 and "1.1  Notes  (installed)" in result.stdout
    assert "there is no newer catalogue: cannot fetch" in result.stderr


@needs_gpg
def test_the_list_for_mfruit_store(computer, make, entries, key, web):
    """available --json, which mFruit Store reads."""
    served = web.path / "catalogue/catalogue.json.asc"

    def listed(*options):
        answer = json.loads(computer.do("available", "--json", *options))
        return {app.pop("id"): app for app in answer["apps"]}, answer["problem"]

    # Nothing is known yet, and that is an answer too.
    apps, problem = listed("--offline")
    assert apps == {} and "no catalogue here yet" in problem

    entries(description="Small notes", permissions=["files", "network"], network_ports=[{"port": 8785, "protocol": "tcp"}])
    entries(id="org.example.Later", name="Later", minimum_os_version="9.0")
    sign(key, make(), served)
    assert listed("--offline")[0] == {}, "it does not fetch"
    apps, problem = listed()
    assert problem == ""
    notes = apps[ID]
    icon = Path(notes.pop("icon"))
    assert icon.read_text() == "<svg/>" and icon.suffix == ".svg"
    size = notes.pop("size")
    assert size == next(web.path.glob("org.example.Notes-*")).stat().st_size
    assert notes == {"name": "Notes", "description": "Small notes", "category": "utilities", "version": "1.0",
                     "installed": "", "update": False, "before": "", "permissions": ["files", "network"], "ports": ["8785/tcp"], "unfit": ""}
    assert "needs mFruit OS 9.0" in apps["org.example.Later"]["unfit"]

    computer.do("install", "--yes", ID)
    entries(version="1.1")
    sign(key, make(LATER), served)
    notes = listed()[0][ID]
    assert (notes["version"], notes["installed"], notes["update"]) == ("1.1", "1.0", True)

    # Without a connection, the one that is here; and an app that left the
    # catalogue, or never was in it, can still be seen and removed.
    served.unlink()
    apps, problem = listed()
    assert apps[ID]["version"] == "1.1" and "cannot fetch" in problem
    (entries.folder / f"{ID}.json").unlink()
    sign(key, make("2027-01-03T12:00:00Z"), served)
    notes = listed()[0][ID]
    assert (notes["version"], notes["installed"], notes["update"], notes["size"]) == ("1.0", "1.0", False, 0)
    assert Path(notes["icon"]).read_text() == "<svg/>"


@needs_gpg
def test_an_icon_in_the_catalogue_that_is_wrong(computer, make, entries, key, web):
    entries()
    made = make()
    for icon in ("!", 5, ""):
        made["apps"][0]["icon"] = icon
        sign(key, made, web.path / "catalogue/catalogue.json.asc")
        [app] = json.loads(computer.do("available", "--json"))["apps"]
        assert app["icon"] == "" and app["name"] == "Notes"


@needs_gpg
def test_catalogues_that_are_refused(computer, make, entries, key, web, tmp_path):
    served = web.path / "catalogue/catalogue.json.asc"
    entries()
    good = make(LATER)
    sign(key, good, served)
    computer.do("available")
    signed = served.read_text()
    bad = json.loads(json.dumps(good).replace("Notes", "Nasty"))

    def refused(why):
        result = computer.run("available")
        assert why in result.stderr, result.stderr
        assert "Nasty" not in result.stdout and "  1.0  Notes" in result.stdout, "the one from before stays"
        assert why in computer.fail("install", "--yes", ID)

    other = Key(tmp_path, "Some one else")
    try:
        sign(other, bad, served)
    finally:
        other.close()
    refused("not signed by mFruit OS")
    served.write_text(signed.replace("Notes", "Nasty"))
    refused("not signed by mFruit OS")
    served.write_text(json.dumps(bad))
    refused("not signed by mFruit OS")
    sign(key, {**bad, "made": MADE}, served)
    refused("is older")
    sign(key, {**bad, "format": 2}, served)
    refused("update mFruit OS")
    sign(key, {**bad, "made": "2028"}, served)
    refused("damaged")
    served.write_text("x" * 5_000_000)
    refused("larger than it should be")
    # What stands around the signed text is not read.
    served.write_text(json.dumps(bad) + "\n" + signed)
    result = computer.run("available")
    assert "Nasty" not in result.stdout and "Notes" in result.stdout


@needs_gpg
def test_an_app_that_is_not_the_one_in_the_catalogue(computer, make, entries, key, web):
    entries()
    sign(key, make(), web.path / "catalogue/catalogue.json.asc")
    [file] = web.path.glob("*.mfruitapp")
    good = file.read_bytes()
    pack(file, name="Nasty")
    message = computer.fail("install", "--yes", ID)
    assert "not the file that the catalogue means" in message or "larger than it should be" in message
    file.write_bytes(good[:-1] + b"x")
    assert "not the file that the catalogue means" in computer.fail("install", "--yes", ID)
    file.write_bytes(good + b"x" * 100_000)
    assert "larger than it should be" in computer.fail("install", "--yes", ID)
    file.unlink()
    assert "cannot fetch" in computer.fail("install", "--yes", ID)
    assert not computer.app.exists()


@needs_gpg
def test_an_entry_of_a_newer_kind_does_not_hide_the_others(computer, make, entries, key, web):
    entries()
    made = make()
    newer = json.loads(json.dumps(made["apps"][0]))
    newer["manifest"] |= {"id": "org.example.New", "permissions": ["telepathy"]}
    made["apps"] = [newer, {}, 5, *made["apps"]]
    sign(key, made, web.path / "catalogue/catalogue.json.asc")
    assert computer.do("available") == f"{ID}  1.0  Notes\n"


def test_the_installed_program_fetches_over_https_only(build):  # noqa: F811
    program = (build / "mfruit-app").read_bytes()
    assert b"http,https" not in program and b"MFRUIT_APP_CATALOGUE" not in program
    assert b"https://mengkungkao.github.io/mFruit/catalogue/catalogue.json.asc" in program
