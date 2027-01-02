"""mfruit-lock's source: the lock screen. The C++ and the QML have their own
tests (desktop/lock/tests/, run by the package build), and it locks a session
in labwc in tests/test_session_dpkg.py; this checks what holds the pieces
together, and what keeps the desktop locked."""

import re
import xml.etree.ElementTree as ET
from configparser import ConfigParser
from pathlib import Path

REPO = Path(__file__).resolve().parent.parent
LOCK = REPO / "desktop" / "lock"
COMMON = REPO / "desktop" / "common"
PACKAGE = REPO / "packages" / "mfruitos-lock"
CMAKE = (LOCK / "CMakeLists.txt").read_text()


def service():
    unit = ConfigParser(interpolation=None)
    unit.optionxform = str
    unit.read(LOCK / "systemd" / "mfruitos-lock.service")
    return unit


def test_every_file_is_built():
    assert set(re.findall(r"\bqml/(\w+\.qml)$", CMAKE, re.M)) == {p.name for p in (LOCK / "qml").iterdir()}
    assert set(re.findall(r"\bsrc/(\w+\.(?:h|cpp))\b", CMAKE)) == {p.name for p in (LOCK / "src").iterdir()}
    for name in re.findall(r'"\$\{common_dir\}/([\w/]+\.(?:h|cpp|qml))"', CMAKE):
        assert (COMMON / name).is_file(), name
    assert '--max-warnings 0 "@${CMAKE_BINARY_DIR}/.rcc/qmllint/mfruitlock.rsp"' in CMAKE
    programs = re.findall(r"add_test\(NAME \w+ COMMAND (tst_\w+)\)", CMAKE)
    assert sorted(programs) == sorted(p.stem for p in (LOCK / "tests").glob("tst_*.cpp"))


def test_the_package():
    version = re.match(r"mfruitos-lock \(([\d.]+)\)", (PACKAGE / "debian" / "changelog").read_text()).group(1)
    assert f"project(mfruitos-lock VERSION {version} " in CMAKE
    for link, target in (("lock", LOCK), ("common", COMMON), ("MFruit", REPO / "desktop" / "themes" / "MFruit")):
        assert (PACKAGE / link).is_symlink() and (PACKAGE / link).resolve() == target
    control = (PACKAGE / "debian" / "control").read_text()
    # The password's check, and whether there is one.
    for name in ("libpam-modules", "libpam-runtime", "passwd"):
        assert re.search(rf"^(Depends:| {{9}}) ?{name},$", control, re.M), name
    assert not list((PACKAGE / "debian").glob("*inst")) and not list((PACKAGE / "debian").glob("*rm"))


def test_it_comes_back_until_the_password_was_right():
    unit = service()
    assert unit["Service"]["ExecStart"] == "/usr/bin/mfruit-lock"
    assert unit["Service"]["Restart"] == "on-failure"
    assert unit["Service"]["RestartForceExitStatus"] == "SIGTERM"
    # For ever: the screens are locked with nothing on them until it is back.
    assert unit["Unit"]["StartLimitIntervalSec"] == "0"
    # Only what the program says when nothing is locked.
    assert unit["Service"]["RestartPreventExitStatus"] == "2"
    main = (LOCK / "src" / "main.cpp").read_text()
    assert re.search(r"if \(!lock\.lock\(\)\) \{[^}]*return 2;", main)
    assert "QCoreApplication::exit(lock.unlock() ? 0 : 1);" in main
    assert "setQuitOnLastWindowClosed(false)" in main


def test_pam_can_ask_for_the_password():
    # unix_chkpwd, which reads the hash, has a group of its own: these would
    # take it away, and nobody could unlock.
    for section in service().values():
        for key in section:
            assert key not in ("NoNewPrivileges", "SystemCallFilter", "RestrictSUIDSGID", "PrivateUsers",
                               "DynamicUser", "SystemCallArchitectures", "RestrictNamespaces",
                               "MemoryDenyWriteExecute"), key
    rules = [line.split() for line in (LOCK / "pam" / "mfruitos-lock").read_text().splitlines()
             if line and not line.startswith("#")]
    # Debian's own check and no other way in; nothing else is allowed.
    assert rules == [["@include", "common-auth"], ["account", "required", "pam_deny.so"],
                     ["password", "required", "pam_deny.so"], ["session", "required", "pam_deny.so"]]
    assert 'askPam("mfruitos-lock", user.constData(), secret)' in (LOCK / "src" / "main.cpp").read_text()


def test_the_password_goes_nowhere_else():
    for path in [*(LOCK / "src").iterdir(), *(LOCK / "qml").iterdir()]:
        text = path.read_text()
        # QFileInfo only looks whether a passcode is there.
        for word in (r"qEnvironmentVariable\(", r"getenv\(", r"QFile\b", "QSettings"):
            assert not re.search(word, text), (path, word)
        for line in re.findall(r"qC(?:Info|Warning|Debug)\([^;]*;", text):
            assert "bytes()" not in line and ".text" not in line, line
    # No core file, and no debugger of the person's other programs.
    assert "prctl(PR_SET_DUMPABLE, 0);" in (LOCK / "src" / "main.cpp").read_text()
    assert service()["Service"]["LimitCORE"] == "0"


def test_super_l_locks_without_the_shell():
    keys = ET.parse(REPO / "desktop" / "session" / "labwc" / "rc.xml").getroot().iter("keybind")
    [command] = [key.find("action").get("command") for key in keys if key.get("key") == "W-l"]
    assert command == ("busctl --user call org.freedesktop.systemd1 /org/freedesktop/systemd1 "
                       "org.freedesktop.systemd1.Manager StartUnit ss mfruitos-lock.service replace")


def test_it_has_no_way_past_it():
    screen = (LOCK / "qml" / "LockScreen.qml").read_text()
    code = re.sub(r"//.*", "", screen)
    for word in ("Restart", "Shut Down", "Log Out", "Qt.quit", "Notification"):
        assert word not in code, word


def test_one_place_says_what_a_person_is_called():
    """Raspberry Pi OS's first boot writes its own name as everybody's:
    desktop/common/personname.cpp knows, and nobody else takes the name apart."""
    sources = [p for folder in ("desktop", "applications") for p in (REPO / folder).rglob("*.cpp")
               if "pw_gecos" in p.read_text(errors="replace")]
    assert len(sources) >= 5
    for path in sources:
        text = path.read_text()
        assert "section(" not in text, path
        assert "PersonName::realName(" in text or path.name in ("account.cpp", "usermodel.cpp"), path
