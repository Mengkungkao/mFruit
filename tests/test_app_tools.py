"""mfruit-app's commands for who makes an app (platform/apps/src/author.c): from
a folder to a file that installs. The computer, and the program that is built
for it, are those of tests/test_apps.py.
"""

import hashlib
import json
import os
import re
import signal
import subprocess
import sys
import tarfile
import urllib.parse

import pytest

from test_apps import ID, MANIFEST, NOTES, REPO, SCHEMA, Computer, build  # noqa: F401
from test_archive import DEARMOR, run
from test_catalogue import LATER, MADE, catalogue, key, needs_gpg, sign, web  # noqa: F401

SDK = REPO / "platform" / "sdk"


@pytest.fixture
def computer(tmp_path, build):  # noqa: F811
    return Computer(tmp_path, build / "mfruit-app-testing")


@pytest.fixture
def desk(tmp_path, monkeypatch):
    """The folder the author is in."""
    folder = tmp_path / "desk"
    folder.mkdir()
    monkeypatch.chdir(folder)
    return folder


def write_app(folder, program=NOTES, mode=0o755, **changes):
    (folder / "bin").mkdir(parents=True)
    (folder / "manifest.json").write_text(json.dumps({**MANIFEST, **changes}))
    (folder / "icon.svg").write_text("<svg/>")
    (folder / "bin/notes").write_text(program)
    (folder / "bin/notes").chmod(mode)
    return folder


def names(package):
    with tarfile.open(package) as tar:
        return [member.name for member in tar]


def test_what_is_built_installs_and_starts(computer, desk):
    write_app(desk / "my notes")
    assert "notes-1.0.mfruitapp" in computer.do("build", "my notes")
    computer.do("install", "--yes", "notes-1.0.mfruitapp")
    assert computer.run("run", ID).stdout == "notes 1.0 \n"


def test_the_same_folder_gives_the_same_file(computer, desk):
    app = write_app(desk / "app")
    computer.do("build", "app")
    first = (desk / "notes-1.0.mfruitapp").read_bytes()
    for path in (app / "icon.svg", app / "bin", app):
        os.utime(path, (1, 1))
    (app / "icon.svg").chmod(0o600)
    computer.do("build", "app")
    assert (desk / "notes-1.0.mfruitapp").read_bytes() == first
    with tarfile.open(desk / "notes-1.0.mfruitapp") as tar:
        assert {(member.uid, member.gid, member.uname, member.mtime) for member in tar} == {(0, 0, "", 0)}


def test_what_is_no_part_of_the_app_is_left_out(computer, desk):
    app = write_app(desk / "app")
    for name in (".git/config", ".gitignore", "bin/__pycache__/a.pyc", "lib/.hidden", "lib/kept.py"):
        (app / name).parent.mkdir(exist_ok=True)
        (app / name).write_text("x")
    computer.do("build", "app")
    assert names("notes-1.0.mfruitapp") == ["bin", "bin/notes", "icon.svg", "lib", "lib/kept.py", "manifest.json"]


def test_built_in_its_own_folder_the_file_does_not_hold_the_one_before(computer, desk, monkeypatch):
    app = write_app(desk / "app")
    monkeypatch.chdir(app)
    computer.do("build", ".")
    first = (app / "notes-1.0.mfruitapp").read_bytes()
    computer.do("build", ".")
    assert (app / "notes-1.0.mfruitapp").read_bytes() == first


def test_names_in_any_language(computer, desk):
    app = write_app(desk / "app")
    (app / "blå 果物.txt").write_text("x")
    result = computer.run("build", "app", LC_ALL="C")
    assert result.returncode == 0, result.stderr
    assert "blå 果物.txt" in names("notes-1.0.mfruitapp")
    computer.do("install", "--yes", "notes-1.0.mfruitapp")
    assert list(computer.app.glob("versions/*/blå 果物.txt"))


def test_a_link_stays_a_link(computer, desk):
    app = write_app(desk / "app")
    (app / "same.svg").symlink_to("icon.svg")
    computer.do("build", "app")
    with tarfile.open("notes-1.0.mfruitapp") as tar:
        assert tar.getmember("same.svg").linkname == "icon.svg"


@pytest.mark.parametrize("spoil, says", [
    (lambda app: (app / "out").symlink_to("../secret"), "a link that leads out of it: out"),
    (lambda app: (app / "bin/notes").chmod(0o644), "chmod +x"),
    (lambda app: (app / "icon.svg").unlink(), "icon.svg"),
    (lambda app: (app / "manifest.json").unlink(), "manifest.json"),
    (lambda app: (app / "manifest.json").write_text("{"), "manifest.json"),
    (lambda app: os.mkfifo(app / "pipe"), "no file, folder or link: pipe"),
])
def test_what_would_not_install_is_not_built(computer, desk, spoil, says):
    spoil(write_app(desk / "app"))
    assert says in computer.fail("build", "app")
    assert os.listdir(desk) == ["app"]


def test_a_failed_build_leaves_the_file_of_before(computer, desk):
    app = write_app(desk / "app")
    computer.do("build", "app")
    before = (desk / "notes-1.0.mfruitapp").read_bytes()
    (app / "bin/notes").chmod(0o644)
    computer.fail("build", "app")
    assert (desk / "notes-1.0.mfruitapp").read_bytes() == before


def test_an_app_for_another_computer_is_built(computer, desk):
    write_app(desk / "app", supported_boards=["raspberry-pi-5"])
    assert "not for this computer" in computer.do("build", "app")
    assert (desk / "notes-1.0.mfruitapp").exists()


def test_no_folder(computer, desk):
    assert "app" in computer.fail("build", "app")
    assert computer.run("build").returncode == 2


# new ---------------------------------------------------------------------------

@pytest.fixture
def sdk(computer):
    computer.env["MFRUIT_APP_SDK"] = str(SDK)
    return computer


def test_a_new_app_builds_and_installs(sdk, desk):
    assert "clock" in sdk.do("new", "org.example.Clock", "Clock")
    manifest = json.loads((desk / "clock/manifest.json").read_text())
    assert (manifest["id"], manifest["name"], manifest["version"]) == ("org.example.Clock", "Clock", "1.0")
    sdk.do("build", "clock")
    sdk.do("install", "--yes", "clock-1.0.mfruitapp")
    assert "org.example.Clock  1.0  Clock" in sdk.do("list")


def test_new_changes_nothing_but_the_id_and_the_name(sdk, desk):
    name = 'A "fine" \\ app & more: 果物'
    sdk.do("new", "org.example.Fine", name)
    made = json.loads((desk / "fine/manifest.json").read_text())
    template = json.loads((SDK / "template/manifest.json").read_text())
    assert made == {**template, "id": "org.example.Fine", "name": name}
    assert sorted(os.listdir(desk / "fine")) == sorted(
        path.name for path in (SDK / "template").iterdir() if path.name != "__pycache__")


def test_new_writes_into_no_folder_that_has_something(sdk, desk):
    (desk / "clock").mkdir()
    sdk.do("new", "org.example.Clock", "Clock")
    (desk / "clock/manifest.json").write_text("mine")
    assert "clock" in sdk.fail("new", "org.example.Clock", "Clock")
    assert (desk / "clock/manifest.json").read_text() == "mine"


@pytest.mark.parametrize("app_id, name, says", [
    ("clock", "Clock", "org.example.Clock"), ("../a.b.c", "Clock", "org.example.Clock"),
    ("org.example.Clock", "", '"name"'), ("org.example.Clock", "x" * 41, '"name"'),
])
def test_new_with_a_wrong_id_or_name_makes_nothing(sdk, desk, app_id, name, says):
    assert says in sdk.fail("new", app_id, name)
    assert os.listdir(desk) == []


# try ---------------------------------------------------------------------------

SAYS_ALL = ('#!/bin/sh\necho "$MFRUIT_APP_ID|$MFRUIT_APP_VERSION|$MFRUIT_APP_DIR|$*"\n'
            'echo tried >>"$MFRUIT_APP_DATA/log"\nexit 7\n')


def test_try_starts_it_as_an_installed_app_but_with_other_data(computer, desk, monkeypatch):
    computer.install()
    computer.do("run", ID)
    app = write_app(desk / "app", SAYS_ALL, version="1.1")
    monkeypatch.chdir(app)
    result = computer.run("try", ".", "one", "two words", XDG_CACHE_HOME=str(desk / "cache"))
    assert result.returncode == 7, result.stderr
    assert result.stdout == f"{ID}|1.1|{app}|one two words\n"
    assert computer.log() == ["1.0"]
    assert (desk / f"cache/mfruitos/try/{ID}/log").read_text() == "tried\n"
    assert f"{ID}  1.0  Notes" in computer.do("list")


def test_try_says_what_is_wrong(computer, desk):
    write_app(desk / "app", mode=0o644)
    assert "chmod +x" in computer.fail("try", "app")
    assert computer.run("try").returncode == 2


def test_an_app_for_another_computer_can_be_tried(computer, desk):
    write_app(desk / "app", supported_boards=["raspberry-pi-5"])
    result = computer.run("try", "app", XDG_CACHE_HOME=str(desk / "cache"))
    assert "not for this computer" in result.stderr and result.stdout == "notes 1.0 \n"


# publish -----------------------------------------------------------------------

@pytest.fixture
def built(computer, desk, web):  # noqa: F811
    """An app that is built and on the web: its file, with its address. There is
    no catalogue yet."""
    computer.env |= {"MFRUIT_APP_CATALOGUE": f"{web.url}/catalogue.json.asc", "XDG_CACHE_HOME": str(desk.parent / "cache")}
    def make(**changes):
        folder = desk / f"app-{len(os.listdir(desk))}"
        write_app(folder, **changes)
        computer.do("build", folder.name)
        name = f"notes-{changes.get('version', '1.0')}.mfruitapp"
        (web.path / name).write_bytes((desk / name).read_bytes())
        return name, f"{web.url}/{name}"
    yield make
    cache = desk.parent / "cache/mfruit-app"
    assert not cache.exists() or os.listdir(cache) == [], "something that was fetched is left"


def in_catalogue(computer, web, key, apps, made=MADE):  # noqa: F811
    sign(key, {"format": 1, "made": made, "apps": apps}, web.path / "catalogue.json.asc")
    keyring = computer.root / "usr/share/keyrings/mfruitos-archive-keyring.pgp"
    keyring.parent.mkdir(parents=True, exist_ok=True)
    keyring.write_bytes(run("sh", DEARMOR, *key.keys.glob("*.asc"), text=False).stdout)


def link_in(text):
    return urllib.parse.urlsplit(next(line.strip() for line in text.splitlines() if "https://github.com" in line))


def test_publish_gives_a_link_with_the_catalogue_s_file(computer, built, tmp_path):
    name, url = built()
    link = link_in(computer.do("publish", name, url))
    assert link.path == "/Mengkungkao/mFruit/new/main/catalogue"
    given = urllib.parse.parse_qs(link.query, strict_parsing=True)
    assert given["filename"] == [f"{ID}.json"]
    (tmp_path / "entry.json").write_text(given["value"][0])
    assert catalogue.read_entry(tmp_path / "entry.json") == {
        "url": url, "sha256": hashlib.sha256((tmp_path / "desk" / name).read_bytes()).hexdigest()}


def test_an_address_with_signs_that_mean_something_in_a_link(computer, built, web, tmp_path):  # noqa: F811
    name, _ = built()
    (web.path / "a&b+c=d").write_bytes((tmp_path / "desk" / name).read_bytes())
    url = f"{web.url}/a&b+c=d?x=%20#y"
    given = urllib.parse.parse_qs(link_in(computer.do("publish", name, url)).query, strict_parsing=True)
    assert json.loads(given["value"][0])["url"] == url


def test_another_file_at_the_address(computer, built, web):  # noqa: F811
    name, url = built()
    (web.path / name).write_text("<html>a page about it</html>")
    said = computer.fail("publish", name, url)
    assert "not the same as" in said and "the file itself" in said


def test_nothing_at_the_address(computer, built):
    name, url = built()
    assert "404" in computer.fail("publish", name, url + "x")


@pytest.mark.parametrize("url", ["clock.mfruitapp", "ftp://example.org/a", "file:///etc/passwd",
                                 "https://me:secret@example.org/a", "https://example.org/a b", "https:///a"])
def test_what_is_no_address_for_the_catalogue(computer, built, url):
    name, _ = built()
    assert "https://" in computer.fail("publish", name, url)


def test_only_https_outside_the_tests(computer, built, build):  # noqa: F811
    name, url = built()
    result = subprocess.run([build / "mfruit-app", "publish", name, url], capture_output=True, text=True)
    assert result.returncode == 1 and "https://" in result.stderr


def test_what_is_no_app_is_not_published(computer, desk, web):  # noqa: F811
    (desk / "a.mfruitapp").write_text("x")
    assert "cannot read a.mfruitapp" in computer.fail("publish", "a.mfruitapp", f"{web.url}/a.mfruitapp")


@needs_gpg
def test_a_new_version_of_an_app_in_the_catalogue(computer, built, web, key):  # noqa: F811
    name, url = built()
    entry = {"manifest": MANIFEST, "url": url, "size": (web.path / name).stat().st_size,
             "sha256": hashlib.sha256((web.path / name).read_bytes()).hexdigest()}
    in_catalogue(computer, web, key, [entry])
    assert "is in the catalogue already" in computer.fail("publish", name, url)
    newer, newer_url = built(version="1.1")
    said = computer.do("publish", newer, newer_url)
    assert link_in(said).path == f"/Mengkungkao/mFruit/edit/main/catalogue/{ID}.json"
    assert json.loads(said[said.index("{"):said.index("}") + 1])["url"] == newer_url
    in_catalogue(computer, web, key, [{**entry, "manifest": {**MANIFEST, "version": "2.0"}}], LATER)
    assert "2.0" in computer.fail("publish", newer, newer_url)


# The template ------------------------------------------------------------------

DRIVE = """
import sys
sys.path.insert(0, {folder!r})
import main
from PySide6.QtCore import QObject
if {picture!r}:
    import PySide6.QtQuick  # the window's type, for the picture
app, engine = main.load()
window = engine.rootObjects()[0]
assert window.property("title") == {title!r}, window.property("title")
{steps}
if {picture!r}:
    app.processEvents()
    window.grabWindow().save({picture!r})
"""


def drive(computer, folder, steps, title, picture="", **env):
    """Opens a Python app's window off screen and goes through steps in it."""
    pytest.importorskip("PySide6.QtQml")
    data = computer.folder / "data"
    data.mkdir(exist_ok=True)
    manifest = json.loads((folder / "manifest.json").read_text())
    script = DRIVE.format(folder=str(folder), steps=steps, title=title, picture=os.environ.get(picture, ""))
    result = subprocess.run([sys.executable, "-B", "-c", script], capture_output=True, text=True, timeout=60, env={
        **computer.env, "QT_QPA_PLATFORM": "offscreen", "QT_QUICK_BACKEND": "software",
        "QML_IMPORT_PATH": str(REPO / "desktop/themes"), "MFRUIT_APP_ID": manifest["id"],
        "MFRUIT_APP_VERSION": manifest["version"], "MFRUIT_APP_DIR": str(folder), "MFRUIT_APP_DATA": str(data), **env})
    # Nothing in it: QML says there what is wrong in a window.
    assert (result.returncode, result.stderr) == (0, ""), result.stdout + result.stderr
    return result.stdout


ADD = 'window.findChild(QObject, "add").click(); print(window.findChild(QObject, "count").property("text"))'


def test_the_template_s_window_counts_and_keeps_the_count(sdk, desk):
    sdk.do("new", "org.example.Clock", "My Clock")
    assert drive(sdk, desk / "clock", f"{ADD}; {ADD}", "My Clock", "PICTURE_TEMPLATE") == "1\n2\n"
    assert drive(sdk, desk / "clock", ADD, "My Clock") == "3\n"


def test_the_template_starts_after_its_data_was_damaged(sdk, desk):
    sdk.do("new", "org.example.Clock", "My Clock")
    (sdk.folder / "data").mkdir()
    (sdk.folder / "data/count.json").write_text("{")
    assert drive(sdk, desk / "clock", ADD, "My Clock") == "1\n"


# The sample with an LED and a button ---------------------------------------------

HARDWARE = SDK / "hello-hardware"
MOCK = {"GPIOZERO_PIN_FACTORY": "mock", "GPIOZERO_MOCK_PIN_CLASS": "mockpwmpin"}
PINS = """
from gpiozero import Device
led, button = Device.pin_factory.pin(16), Device.pin_factory.pin(26)
def item(name): return window.findChild(QObject, name)
def see(name, what="text"): app.processEvents(); return item(name).property(what)
"""


def drive_hardware(computer, steps, **env):
    pytest.importorskip("gpiozero")
    return drive(computer, HARDWARE, PINS + steps, "Hello Hardware", "PICTURE_HARDWARE", **MOCK, **env).split("\n")[:-1]


def test_the_led_is_switched_dimmed_and_blinked(computer):
    assert drive_hardware(computer, """
import time
lamp = window.property("hardware")
print(float(led.state))
lamp.set_mode("on"); print(led.state)
lamp.set_brightness(0.25); print(led.state)
lamp.set_mode("blink"); levels = set()
end = time.monotonic() + 1.5
while time.monotonic() < end: levels.add(led.state); time.sleep(0.02)
print(sorted(levels))
lamp.set_mode("on"); print(led.state)
lamp.set_mode("off"); print(led.state)
""") == ["0.0", "1.0", "0.25", "[0.0, 1.0]", "0.25", "0.0"]


def test_the_button_is_seen_in_the_window(computer):
    assert drive_hardware(computer, """
import time
def value():
    time.sleep(0.1); return see("button", "value")
print(value())
button.drive_low(); print(value())
button.drive_high(); print(value())
""") == ["Not pressed", "Pressed", "Not pressed"]


def test_closing_the_window_lets_go_of_the_pins(computer):
    assert drive_hardware(computer, """
lamp = window.property("hardware")
lamp.set_mode("on")
app.aboutToQuit.emit()
print(led.function, lamp.works("led"), lamp.works("button"))
""") == ["input False False"]


@pytest.mark.parametrize("pin, other, other_works", [(16, "button", True), (26, "led", True)])
def test_a_pin_that_something_else_has(computer, pin, other, other_works):
    """It says which, and the rest works."""
    pytest.importorskip("gpiozero")
    script = f"""
import sys; sys.path.insert(0, {str(HARDWARE)!r})
from gpiozero import LED
other = LED({pin})
import main
hardware = main.Hardware()
print(hardware.problem)
print(hardware.works({other!r}))
"""
    data = computer.folder / "data"
    data.mkdir()
    pytest.importorskip("PySide6.QtQml")
    result = subprocess.run([sys.executable, "-B", "-c", script], capture_output=True, text=True, timeout=60,
                            env={**computer.env, **MOCK, "MFRUIT_APP_DATA": str(data)})
    assert result.returncode == 0, result.stderr
    problem, works = result.stdout.splitlines()
    assert f"GPIO{pin}" in problem and works == str(other_works)


def test_ctrl_c_and_being_asked_to_stop_let_go_of_the_pins(computer):
    pytest.importorskip("gpiozero")
    pytest.importorskip("PySide6.QtQml")
    data = computer.folder / "data"
    data.mkdir()
    for number in (signal.SIGINT, signal.SIGTERM):
        script = f"""
import sys; sys.argv = [{str(HARDWARE / "main.py")!r}]; sys.path.insert(0, {str(HARDWARE)!r})
import main, os, signal
close = main.Hardware.close
def closing(self):
    close(self); print("let go", not self.works("led"))
main.Hardware.close = closing
from PySide6.QtCore import QTimer
load = main.load
def soon():
    loaded = load(); QTimer.singleShot(200, lambda: os.kill(os.getpid(), {int(number)})); return loaded
main.load = soon
main.main()
"""
        result = subprocess.run([sys.executable, "-B", "-c", script], capture_output=True, text=True, timeout=30, env={
            **computer.env, **MOCK, "QT_QPA_PLATFORM": "offscreen", "QT_QUICK_BACKEND": "software",
            "QML_IMPORT_PATH": str(REPO / "desktop/themes"), "MFRUIT_APP_ID": "a.b.c", "MFRUIT_APP_DATA": str(data)})
        assert (result.stdout, result.stderr) == ("let go True\n", ""), result.returncode


def test_the_sample_s_pins_are_free_beside_a_hat():
    """On the Whisplay HAT GPIO17, the tutorials' LED, is a button to 3.3 volts:
    an output there would be shorted by pressing it."""
    used = {int(pin) for hat in (REPO / "hardware/profiles").glob("*/hat.conf")
            for pin in re.findall(r"^(\d+)=", hat.read_text(), re.M)}
    line = re.search(r"^LED_PIN, BUTTON_PIN = (\d+), (\d+)$", (HARDWARE / "main.py").read_text(), re.M)
    pins = {int(pin) for pin in line.groups()}
    assert 17 in used and not pins & used
    for text in ((HARDWARE / "Main.qml").read_text(), (GUIDE / "hello-hardware.md").read_text()):
        assert {int(pin) for pin in re.findall(r"GPIO(\d+)", text)} == pins


def test_the_sample_builds_and_says_that_it_uses_the_pins(computer, desk):
    assert "gpio" in computer.do("build", HARDWARE)


@pytest.mark.parametrize("name", ["template", "hello-hardware"])
def test_the_manifests_fit_the_schema(name):
    jsonschema = pytest.importorskip("jsonschema")
    jsonschema.validate(json.loads((SDK / name / "manifest.json").read_text()), json.loads(SCHEMA.read_text()))


# The whole way, and the guide ------------------------------------------------------

@needs_gpg
def test_from_new_to_installed_by_name(sdk, desk, web, key, build, tmp_path, monkeypatch, capsys):  # noqa: F811
    """What docs/apps/README.md says, with a web server and a key of the test's."""
    sdk.env |= {"MFRUIT_APP_CATALOGUE": f"{web.url}/catalogue.json.asc", "XDG_CACHE_HOME": str(tmp_path / "cache")}
    sdk.do("new", "org.example.Clock", "Clock")
    sdk.do("build", "clock")
    (web.path / "clock").write_bytes((desk / "clock-1.0.mfruitapp").read_bytes())
    link = link_in(sdk.do("publish", "clock-1.0.mfruitapp", f"{web.url}/clock"))
    given = urllib.parse.parse_qs(link.query, strict_parsing=True)

    folder = tmp_path / "catalogue"
    folder.mkdir()
    (folder / given["filename"][0]).write_text(given["value"][0])
    monkeypatch.setattr(catalogue, "SCHEMES", ("http",))
    assert catalogue.main(["--mfruit-app", str(build / "mfruit-app"), "--made", MADE, str(folder)]) == 0
    in_catalogue(sdk, web, key, json.loads(capsys.readouterr().out)["apps"])
    sdk.do("install", "--yes", "org.example.Clock")
    assert "org.example.Clock  1.0  Clock" in sdk.do("list")


GUIDE = REPO / "docs" / "apps"


def test_the_guide_names_commands_that_exist(computer):
    usage = computer.do("--help")
    known = set(re.findall(r"^  ([a-z]+) ", usage, re.M))
    pages = [*GUIDE.glob("*.md"), *SDK.glob("*/README.md")]
    used = {word for page in pages for word in re.findall(r"mfruit-app ([a-z]+)", page.read_text())}
    assert {"new", "try", "build", "publish"} <= used <= known
    man = (REPO / "platform/apps/mfruit-app.1").read_text()
    assert all(f".B {command}\n" in man or f".B mfruit-app {command}" in man for command in known)


def test_the_guide_has_every_field_of_the_manifest():
    schema = json.loads(SCHEMA.read_text())["properties"]
    page = (GUIDE / "manifest.md").read_text()
    assert set(re.findall(r"^\| `(\w+)` \|", page.split("**Categories:**")[0], re.M)) == set(schema)
    for field in ("category", "permissions", "supported_editions"):
        for value in schema[field].get("enum") or schema[field]["items"]["enum"]:
            assert f"`{value}`" in page, value


def test_links_in_the_guide_lead_somewhere():
    for page in GUIDE.glob("*.md"):
        for target in re.findall(r"\]\((?!https?:)([^)#]+)", page.read_text()):
            assert (page.parent / target).exists(), f"{page.name}: {target}"
