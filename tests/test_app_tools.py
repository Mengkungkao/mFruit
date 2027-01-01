"""mfruit-app's commands for who makes an app (platform/apps/src/author.c): from
a folder to a file that installs. The computer, and the program that is built
for it, are those of tests/test_apps.py.
"""

import json
import os
import tarfile

import pytest

from test_apps import ID, MANIFEST, NOTES, Computer, build  # noqa: F401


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
