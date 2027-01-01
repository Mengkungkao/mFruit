"""mfruit-app's commands for who makes an app (platform/apps/src/author.c): from
a folder to a file that installs. The computer, and the program that is built
for it, are those of tests/test_apps.py.
"""

import json
import os
import subprocess
import sys
import tarfile

import pytest

from test_apps import ID, MANIFEST, NOTES, REPO, SCHEMA, Computer, build  # noqa: F401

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


@pytest.mark.parametrize("name", ["template"])
def test_the_manifests_fit_the_schema(name):
    jsonschema = pytest.importorskip("jsonschema")
    jsonschema.validate(json.loads((SDK / name / "manifest.json").read_text()), json.loads(SCHEMA.read_text()))
