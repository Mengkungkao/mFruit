"""Tests for packages/mfruitos-desktop: what it depends on, and its two
files: one turns Wi-Fi power saving off in NetworkManager, the other hides
PCManFM's Desktop Preferences from the shell.

The session test (tests/session/run.sh, in CI) installs the built package
with apt on Raspberry Pi OS Lite, finds Chromium and the file manager on the
home screen, and starts the file manager from search.
"""

import configparser
import fcntl
import importlib.util
import os
import pty
import re
import select
import shutil
import struct
import subprocess
import sys
import termios
import time
import types
import warnings
from pathlib import Path

import pytest

REPO = Path(__file__).resolve().parent.parent
PKG = REPO / "packages" / "mfruitos-desktop"
CONF = PKG / "NetworkManager" / "mfruitos-wifi-powersave.conf"
THONNY = PKG / "thonny" / "mfruit_dark_mode.py"


def depends():
    """The binary package's Depends, as {name: version constraint}."""
    control = (PKG / "debian" / "control").read_text()
    stanza = control.split("\n\nPackage: mfruitos-desktop\n", 1)[1]
    field = re.search(r"^Depends:(.*?)(?=^\S)", stanza + "\nEnd:", re.M | re.S).group(1)
    found = {}
    for item in field.split(","):
        item = item.strip()
        if item and not item.startswith("${"):
            name, _, version = item.partition(" ")
            found[name] = version.strip("()")
    return found


def test_it_brings_the_desktop_its_services_and_apps():
    """Not mfruitos-gpio: a pin that a HAT uses can be damaged by driving it
    (docs/decisions.md, 2027-01-01)."""
    assert depends() == {
        # The desktop, at the versions that work with Settings.
        "mfruitos-greeter": ">= 0.6",
        "mfruitos-session": ">= 0.11",
        "mfruitos-shell": ">= 0.22",
        "mfruitos-desktop-theme": ">= 0.5",
        # Settings, and the services behind it.
        "mfruitos-settings": ">= 0.14",
        "mfruitos-core": ">= 0.1",
        "mfruitos-system": ">= 0.5",
        # The notification for a board that is plugged in, and what the
        # hardware apps read.
        "mfruitos-hardware": ">= 0.1",
        # What mDeveloper needs, which is an app of mFruit Store: one in mFruit
        # OS's own format cannot bring packages. Never mfruitos-mdeveloper
        # itself: mfruit-app refuses an app that a package has too.
        "ca-certificates": "",
        "curl": "",
        "git": "",
        "python3-pyudev": "",
        "python3-venv": "",
        # What is running, in place of htop in a terminal.
        "mfruitos-processing": ">= 0.1",
        # Super+L, and the password after the screen turned off.
        "mfruitos-lock": ">= 0.1",
        # What Settings and the system service only recommend: Bluetooth,
        # Wi-Fi, Software Update, pictures for the wallpaper, vcgencmd for
        # About, and ejecting USB drives in Storage.
        "bluez": "",
        "network-manager": "",
        "packagekit": "",
        "qt6-image-formats-plugins": "",
        "raspi-utils": "",
        "udisks2": "",
        # What the shell only recommends, which an image built without
        # recommendations would leave out.
        "pipewire-pulse": "",
        "wireplumber": "",
        # Bluetooth headphones and speakers: PipeWire only suggests its
        # Bluetooth plugin, and without it they pair but play nothing.
        "libspa-0.2-bluetooth": "",
        "upower": "",
        # Who may change what, and the check of the shell's password prompt.
        "polkitd": "",
        "gsettings-desktop-schemas": "",
        "libnotify-bin": "",
        # X11 apps, such as Thonny.
        "xwayland": "",
        # What asks whether Dark Mode is on, for Thonny.
        "dconf-cli": "",
        "python3": "",
        # The browser and the file manager.
        "chromium": "",
        "pcmanfm": "",
        # Raspberry Pi's on-screen keyboard, for the status bar's Keyboard
        # button and raspi-config's Onscreen Keyboard option.
        "squeekboard": "",
    }


@pytest.mark.parametrize("package", ["mfruitos-shell", "mfruitos-settings", "mfruitos-system"])
def test_recommendations_are_all_named(package):
    """The image installs without recommendations: what the desktop's
    packages recommend, it depends on."""
    control = (REPO / "packages" / package / "debian" / "control").read_text()
    field = re.search(r"^Recommends:(.*?)(?=^\S)", control, re.M | re.S).group(1)
    recommended = {item.split()[0] for item in field.split(",") if item.strip()}
    assert recommended <= set(depends()), recommended - set(depends())


def test_wifi_power_saving_is_off():
    parser = configparser.ConfigParser()
    parser.read_string(CONF.read_text())
    # NetworkManager's default for connections that leave it to the default:
    # 2 is off (0 the default, 1 ignore, 3 on).
    assert parser.sections() == ["connection"]
    assert dict(parser["connection"]) == {"wifi.powersave": "2"}


def test_it_installs_its_files():
    assert (PKG / "debian" / "install").read_text() == (
        "NetworkManager/mfruitos-wifi-powersave.conf usr/lib/NetworkManager/conf.d/\n"
        "applications/pcmanfm-desktop-pref.desktop usr/share/mfruitos/applications/\n"
        "applications/htop.desktop usr/share/mfruitos/applications/\n"
        "applications/pcmanfm.desktop usr/share/mfruitos/applications/\n"
        "applications/zutty.desktop usr/share/mfruitos/applications/\n"
        "htop/htoprc etc/\n"
        "thonny/mfruit_dark_mode.py usr/lib/python3/dist-packages/thonnycontrib/\n"
        "thonny/mfruit_menus.py usr/lib/python3/dist-packages/thonnycontrib/\n"
        "environment/60-mfruitos-desktop.conf usr/lib/environment.d/\n"
        "xdg/mimeapps.list usr/share/mfruitos/xdg/\n"
        "xdg/pcmanfm/default/pcmanfm.conf usr/share/mfruitos/xdg/pcmanfm/default/\n"
        "chromium/master_preferences usr/share/mfruitos/chromium/\n"
        "chromium/mfruitos-look usr/share/mfruitos/chromium/\n"
        "chromium/chromium-look usr/lib/mfruitos/\n")
    # Links, and not files in /etc: dpkg would keep those when the package goes.
    assert (PKG / "debian" / "links").read_text() == (
        "usr/share/mfruitos/chromium/master_preferences etc/chromium/master_preferences\n"
        "usr/share/mfruitos/chromium/mfruitos-look etc/chromium.d/mfruitos-look\n")


GENERATOR = Path("/usr/lib/systemd/user-environment-generators/30-systemd-environment-d-generator")


@pytest.mark.skipif(not GENERATOR.exists(), reason="needs systemd's environment.d generator")
@pytest.mark.parametrize("before,after", [(None, "/etc/xdg"), ("/etc/xdg/mine:/etc/xdg", "/etc/xdg/mine:/etc/xdg")])
def test_the_defaults_folder_comes_last(tmp_path, before, after):
    """Programs take their settings from the first folder that has them, so
    ours, the last, changes nothing for them. PCManFM (as Raspberry Pi builds
    it) reads them all in turn and keeps what it read last, before the
    person's own file, so for it ours counts over /etc/xdg."""
    folder = tmp_path / "environment.d"
    folder.mkdir()
    shutil.copy(PKG / "environment" / "60-mfruitos-desktop.conf", folder)
    env = {"XDG_CONFIG_HOME": str(tmp_path), "HOME": str(tmp_path), "PATH": os.environ["PATH"]}
    if before:
        env["XDG_CONFIG_DIRS"] = before
    printed = subprocess.run([GENERATOR], env=env, capture_output=True, text=True, check=True).stdout
    assert f"XDG_CONFIG_DIRS={after}:/usr/share/mfruitos/xdg" in printed.splitlines(), printed


def test_the_file_managers_side_pane_has_room_for_names():
    """Only what differs from PCManFM's own defaults is in our file."""
    parser = configparser.ConfigParser()
    parser.read_string((PKG / "xdg" / "pcmanfm" / "default" / "pcmanfm.conf").read_text())
    assert {s: dict(parser[s]) for s in parser.sections()} == {"ui": {"splitter_pos": "220"}}


def test_chromium_opens_pictures_and_pdfs_until_something_else_is_chosen():
    """ImageMagick's bare window opened pictures and nothing opened PDFs.
    Chromium shows both but does not say so in its desktop file, so it has to
    be added as well, or Settings could not offer it again."""
    parser = configparser.ConfigParser(delimiters="=")
    parser.optionxform = str
    parser.read_string((PKG / "xdg" / "mimeapps.list").read_text())
    default, added = dict(parser["Default Applications"]), dict(parser["Added Associations"])
    assert {"x-scheme-handler/http", "x-scheme-handler/https", "text/html", "application/xhtml+xml",
            "image/png", "image/jpeg", "image/gif", "image/webp", "image/svg+xml", "application/pdf"} <= set(default)
    # Code editors say that they open folders too.
    assert default.pop("inode/directory") == "pcmanfm.desktop" and added.pop("inode/directory") == "pcmanfm.desktop;"
    assert set(default.values()) == {"chromium.desktop"}
    assert added == {t: "chromium.desktop;" for t in default if t.startswith("image/") or t == "application/pdf"}


def test_htop_is_laid_out_for_people():
    """htop's settings for whoever has none of their own (/etc/htoprc): one
    line for each app, its name first, the busiest on top, and only the
    figures people look for. htop writes the person's own copy when they
    leave it, which then counts."""
    lines = (PKG / "htop" / "htoprc").read_text().splitlines()
    settings = dict(line.split("=", 1) for line in lines if line and not line.startswith("#"))
    assert len(settings) == len([line for line in lines if line and not line.startswith("#")])
    # htop reads a file made for a later reader as if it were not there, and
    # one without a version as if it were from htop 2.
    assert settings["config_reader_min_version"] == "3" and settings["htop_version"].startswith("3.")
    screens = {k: v.split() for k, v in settings.items() if k.startswith("screen:")}
    assert screens == {"screen:Main": ["COMM", "PERCENT_CPU", "PERCENT_MEM", "M_RESIDENT", "TIME", "USER", "PID",
                                       "Command"]}
    assert settings[".sort_key"] == "PERCENT_CPU" and settings[".sort_direction"] == "-1"
    for hidden in ("hide_kernel_threads", "hide_userland_threads"):
        assert settings[hidden] == "1"
    # The colours come from the terminal's palette (terminal-*.xresources in
    # the shell). 6 is htop's default scheme with its grey text in the text
    # colour; most of the others are unreadable in light or in dark.
    assert settings["color_scheme"] == "6"
    for side in ("0", "1"):
        assert len(settings[f"column_meters_{side}"].split()) == len(settings[f"column_meter_modes_{side}"].split())
    # The keys along the bottom stay: they take clicks, and one of them quits.
    assert settings["hide_function_bar"] == "0" and settings["enable_mouse"] == "1"


HTOP = shutil.which("htop")


@pytest.mark.skipif(HTOP is None, reason="needs htop")
def test_htop_takes_the_layout(tmp_path):
    """The real htop, in a terminal of its own, shows our columns."""
    if not subprocess.run([HTOP, "--version"], capture_output=True, text=True).stdout.startswith("htop 3.4"):
        pytest.skip("made for Raspberry Pi OS's htop 3.4")
    rc = tmp_path / "htoprc"
    shutil.copy(PKG / "htop" / "htoprc", rc)
    pid, fd = pty.fork()
    if pid == 0:
        os.execve(HTOP, [HTOP], {"TERM": "xterm-256color", "HTOPRC": str(rc), "HOME": str(tmp_path), "LANG": "C.UTF-8"})
    fcntl.ioctl(fd, termios.TIOCSWINSZ, struct.pack("HHHH", 40, 150, 0, 0))
    seen = b""
    end = time.monotonic() + 10
    while time.monotonic() < end and b"Quit" not in seen:
        if select.select([fd], [], [], 0.2)[0]:
            seen += os.read(fd, 65536)
    os.write(fd, b"q")
    os.waitpid(pid, 0)
    text = re.sub(r"\x1b\[[0-9;?]*[A-Za-z]|\x1b\(B", " ", seen.decode(errors="replace"))
    assert re.search(r"COMM\s+CPU%\W+MEM%\s+RES\s+TIME\+\s+USER\s+PID\s+Command", text), text[:2000]
    # Our columns, and not a tab for each of htop's own screens.
    assert "[Main]" not in text and "I/O" not in text and "PRI" not in text, text[:2000]


@pytest.mark.parametrize("name,shown", [("pcmanfm-desktop-pref", "Desktop Preferences"), ("htop", "htop")])
def test_entries_that_mfruit_os_hides(name, shown):
    """The shell reads /usr/share/mfruitos/applications/ before
    /usr/share/applications/, and an entry with Hidden=true there hides the
    one with the same name from PCManFM or htop. Processing is an app of its
    own now; htop still runs in Command."""
    parser = configparser.ConfigParser(interpolation=None)
    parser.optionxform = str
    parser.read_string((PKG / "applications" / f"{name}.desktop").read_text())
    assert parser.sections() == ["Desktop Entry"]
    assert dict(parser["Desktop Entry"]) == {"Type": "Application", "Name": shown, "Hidden": "true"}
    apps = (REPO / "desktop" / "shell" / "src" / "apps.cpp").read_text()
    assert 'u"/usr/share/mfruitos/applications"_s' in apps


@pytest.mark.parametrize("name,shown,command,icon", [("zutty", "Command", "zutty", "zutty"),
                                                     ("pcmanfm", "File", "pcmanfm %U", "system-file-manager")])
def test_apps_shown_under_mfruit_names(name, shown, command, icon):
    """Zutty and PCManFM under mFruit OS's names, with the icon theme's
    drawings: a copy of their entries, which the shell reads first, that keeps
    how they start and shows only when the app is installed."""
    parser = configparser.ConfigParser(interpolation=None)
    parser.optionxform = str
    parser.read_string((PKG / "applications" / f"{name}.desktop").read_text())
    entry = parser["Desktop Entry"]
    assert entry["Type"] == "Application" and entry["Name"] == shown
    assert entry["Exec"] == command and entry["TryExec"] == name
    assert entry["Icon"] == icon
    assert name in entry["Keywords"].split(";"), "its own name still finds it in search"
    assert "Hidden" not in entry and "NoDisplay" not in entry
    drawn = (REPO / "desktop" / "themes" / "system" / "generate.py").read_text()
    assert f'    "{icon}": ' in drawn


class FakeWorkbench:
    """What the plugin uses of Thonny's workbench: its options and themes."""

    def __init__(self, options):
        self.options = dict(options)
        self.defaults = {}
        self.ui_themes = {"Raspberry Pi": ("Enhanced Clam", {"light": True}), "Raspberry Pi Dark": ("Clean Dark", {}),
                          "Clean Dark": ("Enhanced Clam", {}), "Clean Sepia": ("Enhanced Clam", {})}
        self.syntax_themes = {"Default Light": (None, {"light": True}), "Default Dark": (None, {}),
                              "IDLE Classic": ("Default Light", {})}

    def get_option(self, name):
        return self.options.get(name, self.defaults.get(name))

    def get_usable_ui_theme_names(self):
        return sorted(self.ui_themes)

    def get_default_ui_theme(self):
        return "Raspberry Pi"

    def add_ui_theme(self, name, parent, settings, images={}):
        if name in self.ui_themes:
            warnings.warn(f"Overwriting theme '{name}'")
        self.ui_themes[name] = (parent, settings)

    def add_syntax_theme(self, name, parent, settings):
        if name in self.syntax_themes:
            warnings.warn(f"Overwriting theme '{name}'")
        self.syntax_themes[name] = (parent, settings)


def thonny_with(monkeypatch, tmp_path, scheme, options):
    """Loads the plugin into a stand-in for Thonny, with `dconf` answering
    `scheme` (None: no dconf at all)."""
    bench = FakeWorkbench(options)
    thonny = types.ModuleType("thonny")
    thonny.get_workbench = lambda: bench
    monkeypatch.setitem(sys.modules, "thonny", thonny)
    bin_dir = tmp_path / "bin"
    bin_dir.mkdir()
    if scheme is not None:
        dconf = bin_dir / "dconf"
        dconf.write_text("#!/bin/sh\n[ \"$*\" = 'read /org/gnome/desktop/interface/color-scheme' ] || exit 1\n"
                         f"echo \"{scheme}\"\n")
        dconf.chmod(0o755)
    monkeypatch.setenv("PATH", str(bin_dir) if scheme is None else f"{bin_dir}:/usr/bin:/bin")
    spec = importlib.util.spec_from_file_location("mfruit_dark_mode", THONNY)
    plugin = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(plugin)
    with warnings.catch_warnings():
        warnings.simplefilter("error")
        plugin.load_plugin()
    return bench


CHOSEN = {"view.ui_theme": "Raspberry Pi", "view.syntax_theme": "Default Light"}


def test_thonny_is_dark_in_dark_mode(monkeypatch, tmp_path):
    bench = thonny_with(monkeypatch, tmp_path, "'prefer-dark'", CHOSEN)
    # Its Raspberry Pi theme draws as Thonny's own dark one, and so does the
    # code. The person's settings are not touched, so light comes back.
    assert bench.ui_themes["Raspberry Pi"] == ("Raspberry Pi Dark", {})
    assert bench.syntax_themes["Default Light"] == ("Default Dark", {})
    assert bench.options == CHOSEN


def test_thonny_is_dark_before_a_theme_was_ever_chosen(monkeypatch, tmp_path):
    # A new profile: while plug-ins load the option still says "clam", which
    # is no theme of Thonny's; it takes its default one after them.
    bench = thonny_with(monkeypatch, tmp_path, "'prefer-dark'",
                        {"view.ui_theme": "clam", "view.syntax_theme": "Default Light"})
    assert bench.ui_themes["Raspberry Pi"] == ("Raspberry Pi Dark", {})


@pytest.mark.parametrize("scheme", ["'default'", "'prefer-light'", "", None])
def test_thonny_is_light_otherwise(monkeypatch, tmp_path, scheme):
    bench = thonny_with(monkeypatch, tmp_path, scheme, CHOSEN)
    assert bench.ui_themes["Raspberry Pi"] == ("Enhanced Clam", {"light": True})
    assert bench.syntax_themes["Default Light"] == (None, {"light": True})


def test_thonny_keeps_a_theme_the_person_chose(monkeypatch, tmp_path):
    chosen = {"view.ui_theme": "Clean Sepia", "view.syntax_theme": "IDLE Classic"}
    bench = thonny_with(monkeypatch, tmp_path, "'prefer-dark'", chosen)
    assert bench.ui_themes["Clean Sepia"] == ("Enhanced Clam", {})
    assert bench.ui_themes["Raspberry Pi"] == ("Enhanced Clam", {"light": True})
    assert bench.syntax_themes["Default Light"] == (None, {"light": True})


def test_thonny_plugin_is_installed_where_thonny_looks():
    install = (PKG / "debian" / "install").read_text()
    assert "thonny/mfruit_dark_mode.py usr/lib/python3/dist-packages/thonnycontrib/" in install
    assert "dconf-cli" in depends()
    # Debian's rule for a package with a module in dist-packages (lintian).
    assert "python3" in depends()
