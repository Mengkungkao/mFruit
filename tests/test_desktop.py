"""Tests for packages/mfruitos-desktop: what it depends on, and its two
files: one turns Wi-Fi power saving off in NetworkManager, the other hides
PCManFM's Desktop Preferences from the shell.

The session test (tests/session/run.sh, in CI) installs the built package
with apt on Raspberry Pi OS Lite, finds Chromium and the file manager on the
home screen, and starts the file manager from search.
"""

import configparser
import re
from pathlib import Path

import pytest

REPO = Path(__file__).resolve().parent.parent
PKG = REPO / "packages" / "mfruitos-desktop"
CONF = PKG / "NetworkManager" / "mfruitos-wifi-powersave.conf"
HIDDEN = PKG / "applications" / "pcmanfm-desktop-pref.desktop"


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
    assert depends() == {
        # The desktop, at the versions that have this branch's fixes.
        "mfruitos-greeter": ">= 0.2",
        "mfruitos-session": ">= 0.4",
        "mfruitos-shell": ">= 0.5",
        "mfruitos-desktop-theme": ">= 0.3",
        # What the shell only recommends, which an image built without
        # recommendations would leave out.
        "pipewire-pulse": "",
        "wireplumber": "",
        # Bluetooth headphones and speakers: PipeWire only suggests its
        # Bluetooth plugin, and without it they pair but play nothing.
        "libspa-0.2-bluetooth": "",
        "upower": "",
        "gsettings-desktop-schemas": "",
        "libnotify-bin": "",
        # X11 apps, such as Thonny.
        "xwayland": "",
        # The browser and the file manager.
        "chromium": "",
        "pcmanfm": "",
        # Raspberry Pi's on-screen keyboard, for the status bar's Keyboard
        # button and raspi-config's Onscreen Keyboard option.
        "squeekboard": "",
    }


def test_shell_recommendations_are_all_named():
    shell = (REPO / "packages" / "mfruitos-shell" / "debian" / "control").read_text()
    field = re.search(r"^Recommends:(.*?)(?=^\S)", shell, re.M | re.S).group(1)
    recommended = {item.strip() for item in field.split(",") if item.strip()}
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
        "applications/zutty.desktop usr/share/mfruitos/applications/\n")


def test_desktop_preferences_are_hidden():
    """The shell reads /usr/share/mfruitos/applications/ before
    /usr/share/applications/, and an entry with Hidden=true there hides the
    one with the same name from PCManFM."""
    parser = configparser.ConfigParser(interpolation=None)
    parser.optionxform = str
    parser.read_string(HIDDEN.read_text())
    assert parser.sections() == ["Desktop Entry"]
    assert dict(parser["Desktop Entry"]) == {"Type": "Application", "Name": "Desktop Preferences", "Hidden": "true"}
    apps = (REPO / "desktop" / "shell" / "src" / "apps.cpp").read_text()
    assert 'u"/usr/share/mfruitos/applications"_s' in apps


@pytest.mark.parametrize("name,shown,icon", [("htop", "Processing", "htop"), ("zutty", "Command", "zutty")])
def test_apps_shown_under_mfruit_names(name, shown, icon):
    """htop and Zutty under mFruit OS's names, with the icon theme's
    drawings: copies of their entries, which the shell reads first, that
    keep how they start and show only when the app is installed."""
    parser = configparser.ConfigParser(interpolation=None)
    parser.optionxform = str
    parser.read_string((PKG / "applications" / f"{name}.desktop").read_text())
    entry = parser["Desktop Entry"]
    assert entry["Type"] == "Application" and entry["Name"] == shown
    assert entry["Exec"] == name and entry["TryExec"] == name
    assert entry["Icon"] == icon
    assert name in entry["Keywords"].split(";"), "its own name still finds it in search"
    assert "Hidden" not in entry and "NoDisplay" not in entry
    drawn = (REPO / "desktop" / "themes" / "system" / "generate.py").read_text()
    assert f'"{icon}": GRAPHITE' in drawn
