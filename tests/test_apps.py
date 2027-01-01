"""mfruit-app (platform/apps): mFruit OS's own apps, installed, updated, rolled
back, uninstalled and started from the command line.

It is C, on GLib, json-glib and libarchive, and is built here with CMake as the
package builds it, twice: as it is installed, and for these tests, where it can
be given another computer's files ($MFRUIT_APP_ROOT), a shorter trial of a new
version ($MFRUIT_APP_TRIAL, milliseconds) and a step at which it stops dead, as
in a power cut ($MFRUIT_APP_STOP). The home folder is the test's own.

$MFRUITOS_APPS_BUILD names a build folder to test instead of building one (a
build with sanitizers, say).
"""

import io
import json
import os
import re
import shutil
import signal
import subprocess
import tarfile
import time
from pathlib import Path

import pytest

REPO = Path(__file__).resolve().parent.parent
APPS = REPO / "platform" / "apps"
SCHEMA = REPO / "platform" / "api" / "manifest.schema.json"
SAMPLE = APPS / "example" / "hello"
ID = "org.example.Notes"

MANIFEST = {
    "id": ID, "name": "Notes", "version": "1.0", "category": "utilities", "entrypoint": "bin/notes", "icon": "icon.svg",
    "permissions": [], "minimum_os_version": "0.1", "supported_editions": ["desktop"],
    "supported_boards": ["raspberry-pi-4"], "network_ports": [],
}
# Says its version, and writes it at the end of a file of its data.
NOTES = '#!/bin/sh\necho "notes $MFRUIT_APP_VERSION $*"\necho "$MFRUIT_APP_VERSION" >>"$MFRUIT_APP_DATA/log"\n'
BROKEN = NOTES + "exit 3\n"


@pytest.fixture(scope="session")
def build(tmp_path_factory):
    given = os.environ.get("MFRUITOS_APPS_BUILD")
    if given:
        return Path(given)
    if shutil.which("cmake") is None:
        pytest.skip("needs cmake")
    folder = tmp_path_factory.mktemp("apps-build")
    for command in (["cmake", "-S", str(APPS), "-B", str(folder), "-DCMAKE_C_FLAGS=-Werror"],
                    ["cmake", "--build", str(folder), "--parallel"]):
        result = subprocess.run(command, capture_output=True, text=True)
        if "json-glib-1.0' not found" in result.stdout + result.stderr:
            pytest.skip("needs json-glib's headers")
        assert result.returncode == 0, result.stdout + result.stderr
    return folder


def pack(path, manifest=None, program=NOTES, more=(), picture="<svg/>", **changes):
    """An app's file. more: tarfile.TarInfo objects, or (name, text)."""
    if manifest is None:
        manifest = {**MANIFEST, **changes}
    text = manifest if isinstance(manifest, str) else json.dumps(manifest)
    with tarfile.open(path, "w:gz") as tar:
        for name, content, mode in (("./manifest.json", text, 0o644), ("./bin/notes", program, 0o755),
                                    ("./icon.svg", picture, 0o644)):
            info = tarfile.TarInfo(name)
            info.mode, info.size = mode, len(content.encode())
            tar.addfile(info, io.BytesIO(content.encode()))
        for item in more:
            if isinstance(item, tuple):
                info = tarfile.TarInfo(item[0])
                info.size = len(item[1].encode())
                tar.addfile(info, io.BytesIO(item[1].encode()))
            else:
                tar.addfile(item)
    return path


class Computer:
    """A Raspberry Pi 4 with mFruit OS and one person, made of files."""

    def __init__(self, folder, program):
        self.folder, self.program = folder, program
        self.root, self.data = folder / "root", folder / "share"
        self.apps = self.data / "mfruitos" / "apps"
        self.app = self.apps / ID
        self.entry = self.data / "applications" / f"{ID}.desktop"
        profile = self.root / "usr/share/mfruitos/hardware/profiles/raspberry-pi-4"
        profile.mkdir(parents=True)
        shutil.copy(REPO / "hardware/profiles/raspberry-pi-4/board.conf", profile)
        self.write("etc/os-release", 'NAME="mFruit OS"\nID=mfruitos\nVERSION_ID="0.1"\n')
        self.write("proc/device-tree/compatible", "raspberrypi,4-model-b\0brcm,bcm2711\0")
        self.env = {**os.environ, "XDG_DATA_HOME": str(self.data), "XDG_DATA_DIRS": str(folder / "system"),
                    # No notification on the desktop of whoever runs the tests.
                    "XDG_RUNTIME_DIR": str(folder), "DBUS_SESSION_BUS_ADDRESS": "unix:path=/nonexistent",
                    "MFRUIT_APP_ROOT": str(self.root), "MFRUIT_APP_TRIAL": "400"}

    def write(self, name, text):
        path = self.root / name
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_text(text)

    def run(self, *arguments, **env):
        return subprocess.run([str(self.program), *map(str, arguments)], capture_output=True, text=True,
                              env={**self.env, **env}, stdin=subprocess.DEVNULL, timeout=60)

    def do(self, *arguments):
        result = self.run(*arguments)
        assert result.returncode == 0, result.stdout + result.stderr
        return result.stdout

    def fail(self, *arguments):
        result = self.run(*arguments)
        assert result.returncode == 1, result.stdout + result.stderr
        return result.stderr

    def start(self, *arguments, **env):
        return subprocess.Popen([str(self.program), "run", ID, *arguments], env={**self.env, **env},
                                stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True)

    def install(self, version="1.0", program=NOTES, command="install", **changes):
        return self.do(command, "--yes", pack(self.folder / f"notes-{version}.mfruitapp", version=version,
                                              program=program, **changes))

    def log(self):
        return (self.app / "data" / "log").read_text().split()

    def leftovers(self):
        """What is there beyond the versions in use, the data and the lock."""
        state = (self.app / "state").read_text() if (self.app / "state").exists() else ""
        used = re.findall(r"^(?:Current|Previous)=(.+)$", state, re.M)
        folder = self.app / "versions"
        found = [path.name for path in folder.iterdir() if path.name not in used] if folder.exists() else []
        found += [path.name for path in self.apps.iterdir() if path.name.startswith(".new-")]
        if self.app.exists():
            found += [path.name for path in self.app.iterdir()
                      if path.name not in ("state", "versions", "data", "lock", "before-update")]
            if "Trial=true" not in state and (self.app / "before-update").exists():
                found.append("before-update")
        return found


@pytest.fixture
def computer(build, tmp_path):
    return Computer(tmp_path, build / "mfruit-app-testing")


# The whole story -----------------------------------------------------------------

def test_an_app_is_installed_updated_rolled_back_and_uninstalled(computer):
    assert "Notes 1.0" in computer.install()
    assert f"{ID}  1.0  Notes" in computer.do("list")
    assert computer.do("run", ID, "one", "two words") == "notes 1.0 one two words\n"

    computer.install("1.1", command="update")
    assert computer.do("run", ID) == "notes 1.1 \n"
    assert computer.log() == ["1.0", "1.1"]

    assert "Notes 1.0" in computer.do("rollback", ID)
    assert computer.do("run", ID) == "notes 1.0 \n"
    assert computer.log() == ["1.0", "1.1", "1.0"], "today's data stays"

    assert "Its data stays" in computer.do("uninstall", ID)
    assert not computer.entry.exists()
    assert "No mFruit OS apps" in computer.do("list")
    assert "is not installed" in computer.fail("run", ID)
    assert not (computer.app / "versions").exists()

    computer.install()
    assert computer.do("run", ID) and computer.log() == ["1.0", "1.1", "1.0", "1.0"]
    computer.do("uninstall", "--delete-data", ID)
    assert not computer.app.exists()


def test_data_that_stayed_can_be_deleted_later(computer):
    computer.install()
    computer.do("run", ID)
    computer.do("uninstall", ID)
    assert computer.log() == ["1.0"]
    computer.do("uninstall", "--delete-data", ID)
    assert not computer.app.exists()
    assert "is not installed" in computer.fail("uninstall", "--delete-data", ID)


def test_mdeveloper_archive(computer, tmp_path):
    source = REPO / "applications/mdeveloper"
    subprocess.run(["python3", source / "desktop/stage.py", "--archive", tmp_path], check=True)
    package, = tmp_path.glob("*.mfruitapp")
    assert "mDeveloper" in computer.do("install", "--yes", package)
    name = "org.mfruitos.MDeveloper"
    entry = computer.data / "applications" / f"{name}.desktop"
    assert "Categories=Development;" in entry.read_text()
    assert computer.do("run", name, "--version").strip() == "mDeveloper " + package.stem.removeprefix("mdeveloper-")
    computer.do("uninstall", name)
    assert not entry.exists()


def test_the_sample_app(computer, tmp_path):
    subprocess.run([str(APPS / "example" / "pack.sh"), str(tmp_path / "out")], check=True)
    assert sorted(path.name for path in (tmp_path / "out").iterdir()) == [f"hello-1.{n}.mfruitapp" for n in range(3)]
    # In the place of Qt's program, which the build container need not have.
    qml = tmp_path / "qml"
    qml.write_text('#!/bin/sh\necho "$@"\n')
    qml.chmod(0o755)
    computer.env["QML"] = str(qml)
    sample = "org.mfruitos.Hello"
    for version in ("1.0", "1.1"):
        assert f"Hello {version}" in computer.do("install", "--yes", tmp_path / "out" / f"hello-{version}.mfruitapp")
        output = computer.do("run", sample)
        assert output.endswith(f"Hello.qml -- {version} {computer.apps}/{sample}/data\n")
    computer.do("update", "--yes", tmp_path / "out" / "hello-1.2.mfruitapp")
    result = computer.run("run", sample)
    assert result.returncode == 0 and " -- 1.1 " in result.stdout
    assert "Hello 1.2 did not start. Version 1.1 is used again" in result.stderr


# A new version has to start ------------------------------------------------------

def test_a_version_that_does_not_start_is_rolled_back_with_its_data(computer):
    computer.install()
    computer.do("run", ID)
    computer.install("1.1", BROKEN)
    result = computer.run("run", ID)
    assert result.returncode == 0
    assert result.stdout == "notes 1.1 \nnotes 1.0 \n", "the version before is started"
    assert "Notes 1.1 did not start. Version 1.0 is used again" in result.stderr
    assert computer.log() == ["1.0", "1.0"], "what 1.1 wrote is gone"
    assert "Kept version" not in computer.do("info", ID)
    assert computer.leftovers() == []
    # It can be installed again, mended.
    computer.install("1.1")
    assert computer.do("run", ID) == "notes 1.1 \n"


@pytest.mark.parametrize("program", [
    "#!/bin/sh\nkill -SEGV $$\n",
    "#!/no/such/program\n",
], ids=["crash", "cannot be started"])
def test_other_ways_not_to_start(computer, program):
    computer.install()
    computer.do("run", ID)
    computer.install("1.1", program)
    assert computer.do("run", ID).endswith("notes 1.0 \n")
    assert "1.0" in computer.do("list")


def test_a_first_version_that_does_not_start_stays(computer):
    computer.install(program=BROKEN)
    result = computer.run("run", ID)
    assert result.returncode == 3
    assert "Notes 1.0 did not start. There is no version before it" in result.stderr
    assert f"{ID}  1.0" in computer.do("list")


def test_a_version_that_ran_long_enough_is_good_even_if_it_fails_later(computer):
    computer.install()
    computer.do("run", ID)
    computer.install("1.1", NOTES + "sleep 1\nexit 3\n")
    assert computer.run("run", ID).returncode == 3
    assert "1.1" in computer.do("list")
    assert computer.leftovers() == []
    assert computer.run("run", ID).returncode == 3
    assert "1.1" in computer.do("list")


def test_a_version_that_was_closed_at_once_has_not_failed(computer):
    computer.install()
    computer.do("run", ID)
    computer.install("1.1", "#!/bin/sh\nkill -TERM $$\n")
    assert computer.run("run", ID).returncode == 128 + signal.SIGTERM
    assert "has not been started yet" in computer.do("info", ID), "it is still to be tried"


def test_an_update_before_the_last_one_was_started_keeps_the_version_that_works(computer):
    computer.install()
    computer.do("run", ID)
    computer.install("1.1")
    computer.install("1.2", BROKEN)
    assert computer.do("run", ID).endswith("notes 1.0 \n")
    assert computer.log() == ["1.0", "1.0"]


def test_roll_back_before_the_first_start(computer):
    computer.install()
    computer.do("run", ID)
    computer.install("1.1")
    computer.do("rollback", ID)
    assert computer.do("run", ID) == "notes 1.0 \n"
    assert computer.leftovers() == []


def test_there_is_nothing_to_go_back_to(computer):
    computer.install()
    assert "no version of" in computer.fail("rollback", ID)


# An app that is open -------------------------------------------------------------

@pytest.mark.parametrize("tried", [False, True], ids=["new version", "known version"])
def test_an_open_app_is_left_alone(computer, tried):
    computer.install(program=NOTES + 'exec sleep "${1:-0}"\n')
    if tried:
        computer.do("run", ID)
    update = pack(computer.folder / "update.mfruitapp", version="1.1")
    app = computer.start("30")
    try:
        assert app.stdout.readline() == "notes 1.0 30\n"
        for command in (("install", "--yes", update), ("rollback", ID), ("uninstall", ID)):
            assert "is open: close it first" in computer.fail(*command)
        # A second window is the app's own affair.
        assert computer.do("run", ID) == "notes 1.0 \n"
    finally:
        subprocess.run(["pkill", "-TERM", "-P", str(app.pid)]) if not tried else app.terminate()
        app.wait(10)
    computer.do("install", "--yes", update)
    assert "1.1" in computer.do("list")


# Power cuts ----------------------------------------------------------------------

def stops(computer, arrange, *command):
    """Stops the command at its first step, its second and so on, each time on a
    computer as arrange() leaves it, until it gets to its end."""
    arrange()
    kept = computer.folder / "kept"
    shutil.copytree(computer.data, kept, symlinks=True)
    for step in range(1, 100):
        shutil.rmtree(computer.data)
        shutil.copytree(kept, computer.data, symlinks=True)
        result = computer.run(*command, MFRUIT_APP_STOP=str(step))
        if result.returncode != 99:
            assert result.returncode == 0, result.stderr
            assert step > 2, "it was stopped somewhere"
            return
        yield step
    raise AssertionError("it has no end")


def install_and_run(computer):
    computer.install()
    computer.do("run", ID)


def test_power_cut_while_installing(computer):
    package = pack(computer.folder / "notes.mfruitapp")
    computer.apps.mkdir(parents=True)
    for step in stops(computer, lambda: None, "install", "--yes", package):
        if ID in computer.do("list"):
            assert computer.do("run", ID) == "notes 1.0 \n", step
        else:
            computer.do("install", "--yes", package)
            assert computer.do("run", ID) == "notes 1.0 \n", step
        assert computer.entry.exists() and computer.leftovers() == [], step


def test_power_cut_while_updating(computer):
    package = pack(computer.folder / "update.mfruitapp", version="1.1")
    seen = set()
    for step in stops(computer, lambda: install_and_run(computer), "update", "--yes", package):
        output = computer.do("run", ID)
        assert output in ("notes 1.0 \n", "notes 1.1 \n"), step
        version = output.split()[1]
        seen.add(version)
        assert computer.log() == ["1.0", version], step
        if version == "1.0":
            computer.do("update", "--yes", package)
            assert computer.do("run", ID) == "notes 1.1 \n"
        assert computer.leftovers() == [], step
    assert seen == {"1.0", "1.1"}


def test_power_cut_while_updating_to_a_version_that_does_not_start(computer):
    """Whenever it comes, the data of before the update is there in the end."""
    def arrange():
        install_and_run(computer)
        computer.install("1.1", BROKEN)

    for step in stops(computer, arrange, "run", ID):
        assert computer.do("run", ID).endswith("notes 1.0 \n"), step
        assert computer.log() == ["1.0", "1.0"], step
        assert computer.leftovers() == [], step


def test_power_cut_while_rolling_back(computer):
    def arrange():
        install_and_run(computer)
        computer.install("1.1")
        computer.do("run", ID)

    seen = set()
    for step in stops(computer, arrange, "rollback", ID):
        output = computer.do("run", ID)
        seen.add(output)
        assert computer.log()[:2] == ["1.0", "1.1"], step
        assert computer.leftovers() == [], step
    assert seen == {"notes 1.0 \n", "notes 1.1 \n"}


def test_power_cut_while_uninstalling(computer):
    other = pack(computer.folder / "other.mfruitapp", id="org.example.Other", name="Other")
    for step in stops(computer, lambda: install_and_run(computer), "uninstall", ID):
        assert computer.log() == ["1.0"], step
        installed = ID in computer.do("list")
        # Any later installation clears away what is left.
        computer.do("install", "--yes", other)
        assert computer.entry.exists() == installed, step
        assert (computer.app / "versions").exists() and installed or not list((computer.app).glob("versions/*")), step
        assert computer.leftovers() == [], step


# What is refused -----------------------------------------------------------------

def test_older_and_same_versions(computer):
    computer.install("1.10")
    for version in ("1.9", "1.10", "1.10.0"):
        package = pack(computer.folder / "old.mfruitapp", version=version)
        assert "1.10 is installed already" in computer.fail("install", "--yes", package)
    computer.install("1.10.1")


def test_update_wants_the_app_to_be_there(computer):
    assert "is not installed" in computer.fail("update", "--yes", pack(computer.folder / "a.mfruitapp"))
    assert not computer.app.exists()


def test_it_asks_and_says_that_it_is_no_sandbox(computer):
    package = pack(computer.folder / "a.mfruitapp", permissions=["network", "camera"],
                   network_ports=[{"port": 8080, "protocol": "tcp"}])
    result = computer.run("install", package)
    assert result.returncode == 1 and "add --yes" in result.stderr
    assert re.search(r"Uses: +network, camera\n", result.stdout)
    assert re.search(r"Open ports: +8080/tcp\n", result.stdout)
    assert "Apps are not kept apart\nfrom your files" in result.stdout
    assert not computer.app.exists()


def test_an_app_does_not_take_the_place_of_another(computer):
    package = pack(computer.folder / "a.mfruitapp")
    system = computer.folder / "system" / "applications" / f"{ID}.desktop"
    for place in (system, computer.entry):
        place.parent.mkdir(parents=True, exist_ok=True)
        place.write_text("[Desktop Entry]\nType=Application\nName=Real\nExec=true\n")
        assert "another app" in computer.fail("install", "--yes", package)
        assert "Name=Real" in place.read_text()
        place.unlink()


def link(name, target, kind=tarfile.SYMTYPE):
    info = tarfile.TarInfo(name)
    info.type, info.linkname = kind, target
    return info


def device(name):
    info = tarfile.TarInfo(name)
    info.type = tarfile.FIFOTYPE
    return info


@pytest.mark.parametrize("more", [
    [("../out", "x")], [("a/../../out", "x")], [("/tmp/out", "x")],
    [link("l", "/etc/passwd")], [link("l", "../out")], [link("a/l", "../../out")],
    [link("l", "bin"), ("l/x", "x")], [link("d", "bin"), link("l", "d/../../out")],
    [link("l", "manifest.json", tarfile.LNKTYPE)], [device("pipe")], [("manifest.json", "{}")],
], ids=str)
def test_hostile_files(computer, more):
    package = pack(computer.folder / "a.mfruitapp", more=more)
    computer.fail("install", "--yes", package)
    computer.fail("check", package)
    assert not computer.app.exists() and not (computer.apps / "out").exists()
    assert computer.leftovers() == []


def test_links_inside_and_a_file_that_is_no_app(computer):
    package = pack(computer.folder / "a.mfruitapp", more=[link("bin/again", "../bin/notes"), ("lib/x.so.1", "x"),
                                                          link("lib/x.so", "x.so.1")])
    computer.do("install", "--yes", package)
    [version] = (computer.app / "versions").iterdir()
    assert (version / "bin" / "again").read_text() == NOTES
    text = computer.folder / "text"
    text.write_text("hello")
    package.write_bytes(package.read_bytes()[:150])
    for wrong in (text, package, computer.folder / "none"):
        assert computer.fail("check", wrong)


@pytest.mark.parametrize("changes, message", [
    ({"minimum_os_version": "0.2"}, "needs mFruit OS 0.2 or later, and this is 0.1"),
    ({"supported_editions": ["touch"]}, "not for the desktop edition"),
    ({"supported_boards": ["raspberry-pi-9"]}, "not for this board"),
])
def test_an_app_for_another_computer(computer, changes, message):
    assert message in computer.fail("install", "--yes", pack(computer.folder / "a.mfruitapp", **changes))


def test_other_systems_and_wrong_commands(computer):
    package = pack(computer.folder / "a.mfruitapp")
    computer.write("etc/os-release", "ID=debian\nVERSION_ID=13\n")
    assert "does not run mFruit OS" in computer.fail("check", package)
    for command in ([], ["install"], ["install", "--no", package], ["rollback", "--yes", ID], ["nothing", "x"]):
        assert computer.run(*command).returncode == 2
    for name in ("../..", "a", "x/../y.z", ""):
        assert "is not the ID" in computer.fail("info", name)
        assert "is not the ID" in computer.fail("uninstall", "--delete-data", name)


# The desktop file ----------------------------------------------------------------

def test_the_desktop_file(computer):
    computer.install(name="Notes; %f \\ and more", description="Two = one", category="media")
    text = computer.entry.read_text()
    state = (computer.app / "state").read_text()
    current = re.search(r"^Current=(.+)$", state, re.M).group(1)
    assert f"Exec=/usr/local/bin/mfruit-app run {ID}\n" in text
    assert f"Icon={computer.app}/versions/{current}/icon.svg\n" in text
    assert "Categories=AudioVideo;\n" in text and "Name=Notes; %f \\\\ and more\n" in text
    if shutil.which("desktop-file-validate"):
        result = subprocess.run(["desktop-file-validate", str(computer.entry)], capture_output=True, text=True)
        assert "error" not in result.stdout, result.stdout
    # An update names the new version's icon.
    computer.install("1.1")
    assert current not in computer.entry.read_text()


# The manifest and its schema -----------------------------------------------------

WRONG = [
    {"id": "notes"}, {"id": "org.example"}, {"id": "org.example.No tes"}, {"id": "org.example.x/../y"},
    {"id": "org.example." + "n" * 100}, {"id": 5},
    {"name": ""}, {"name": " Notes"}, {"name": "Notes\nExec=evil"}, {"name": "n" * 41}, {"name": None},
    {"description": "a\nb"}, {"description": "d" * 161},
    {"version": "1"}, {"version": "1.0-1"}, {"version": "01.0"}, {"version": "1.2.3.4"}, {"version": 1.0},
    {"category": "toys"}, {"category": ""},
    {"entrypoint": "/bin/sh"}, {"entrypoint": "../notes"}, {"entrypoint": "bin/../bin/notes"}, {"entrypoint": ""},
    {"entrypoint": "./bin/notes"}, {"icon": "manifest.json"}, {"icon": "../icon.svg"},
    {"permissions": ["root"]}, {"permissions": ["camera", "camera"]}, {"permissions": "camera"}, {"permissions": [1]},
    {"minimum_os_version": "new"},
    {"supported_editions": []}, {"supported_editions": ["server"]},
    {"supported_boards": []}, {"supported_boards": ["../x"]}, {"supported_boards": ["Pi"]},
    {"network_ports": [{"port": 8080, "protocol": "tcp"}]},
    {"network_ports": [{"port": 80, "protocol": "tcp"}], "permissions": ["network"]},
    {"network_ports": [{"port": 65536, "protocol": "tcp"}], "permissions": ["network"]},
    {"network_ports": [{"port": "8080", "protocol": "tcp"}], "permissions": ["network"]},
    {"network_ports": [{"port": 8080}], "permissions": ["network"]},
    {"network_ports": [{"port": 8080, "protocol": "sctp"}], "permissions": ["network"]},
    {"network_ports": [{"port": 8080, "protocol": "tcp"}] * 2, "permissions": ["network"]},
    {"network_ports": {}}, {"install_script": "x.sh"},
    *({field: ...} for field in MANIFEST),
]
RIGHT = [
    {}, {"name": "Notizbücher 📓"}, {"description": ""}, {"version": "0.0.1"}, {"version": "10.20.30"},
    {"permissions": ["network", "bluetooth", "camera", "microphone", "gpio", "usb-serial", "files"]},
    {"network_ports": [{"port": 8080, "protocol": "tcp"}, {"port": 8080, "protocol": "udp"}],
     "permissions": ["network"]},
    {"supported_editions": ["touch", "desktop"], "supported_boards": ["raspberry-pi-5", "raspberry-pi-4"]},
]


def changed(changes):
    return {key: value for key, value in {**MANIFEST, **changes}.items() if value is not ...}


@pytest.mark.parametrize("changes", RIGHT + WRONG, ids=str)
def test_the_program_and_the_schema_agree(computer, changes):
    jsonschema = pytest.importorskip("jsonschema")
    schema = json.loads(SCHEMA.read_text())
    jsonschema.Draft202012Validator.check_schema(schema)
    good = changes in RIGHT
    manifest = changed(changes)
    result = computer.run("check", pack(computer.folder / "a.mfruitapp", manifest))
    assert (result.returncode == 0) == good, result.stdout + result.stderr
    if not good:
        assert "manifest.json" in result.stderr
    assert jsonschema.Draft202012Validator(schema).is_valid(manifest) == good


@pytest.mark.parametrize("text", ["", "[]", "{", "null", '{"id": "\\ud800"}', "[" * 5000, " " * 70000], ids=range(7))
def test_a_manifest_that_is_no_object(computer, text):
    assert "manifest.json" in computer.fail("check", pack(computer.folder / "a.mfruitapp", text))


def test_a_line_end_after_an_id(computer):
    """By itself: Python's $, unlike JSON Schema's, matches before one."""
    assert '"id" is not' in computer.fail("check", pack(computer.folder / "a.mfruitapp", id=ID + "\n"))


def test_files_that_the_manifest_names(computer):
    for changes in ({"entrypoint": "none"}, {"icon": "none.png"}, {"entrypoint": "bin"}):
        assert "is not a file in the app" in computer.fail("check", pack(computer.folder / "a.mfruitapp", **changes))
    wrong = computer.fail("check", pack(computer.folder / "a.mfruitapp", entrypoint="icon.svg"))
    assert "chmod +x icon.svg" in wrong


def test_the_schema_knows_the_boards_there_are():
    schema = json.loads(SCHEMA.read_text())
    pattern = schema["properties"]["supported_boards"]["items"]["pattern"]
    for profile in (REPO / "hardware" / "profiles").iterdir():
        assert re.search(pattern, profile.name)


# The installed program -----------------------------------------------------------

def test_the_installed_program_has_nothing_of_the_tests(build):
    program = (build / "mfruit-app").read_bytes()
    for name in (b"MFRUIT_APP_ROOT", b"MFRUIT_APP_STOP", b"MFRUIT_APP_TRIAL"):
        assert name not in program
        assert name in (build / "mfruit-app-testing").read_bytes()


def test_the_versions_agree(build):
    changelog = (REPO / "packages/mfruitos-apps/debian/changelog").read_text()
    version = re.match(r"mfruitos-apps \(([^)]+)\)", changelog).group(1)
    result = subprocess.run([str(build / "mfruit-app"), "--version"], capture_output=True, text=True)
    assert result.stdout == f"mfruit-app {version}\n"


def test_the_store_is_told_which_version_it_can_go_back_to(computer):
    def before():
        return json.loads(computer.do("available", "--json", "--offline"))["apps"][0]["before"]
    computer.install()
    assert before() == ""
    computer.install("1.1")
    assert before() == "1.0"
    # Then the one that is kept is the newer: an update, and no way back.
    computer.do("rollback", ID)
    assert before() == ""
