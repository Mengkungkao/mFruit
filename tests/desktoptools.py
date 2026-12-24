"""Helpers for the tests of the mFruit OS look in apps not written with the
MFruit module: GTK 3 widgets drawn with a theme, and the palette Qt's GTK
platform theme gives Qt apps. Both need a Wayland compositor."""

import os
import subprocess
import sys
from pathlib import Path

from qmltools import tagged

REPO = Path(__file__).resolve().parent.parent
GTK_PROBE = REPO / "tests" / "gtk" / "gtk-probe.py"
FILE_MANAGER_PROBE = REPO / "tests" / "gtk" / "file-manager-probe.py"
PALETTE_PROBE = REPO / "tests" / "qml" / "palette-probe.qml"
SYSTEM_THEMES = REPO / "desktop" / "themes" / "system"
GENERATE = SYSTEM_THEMES / "generate.py"


def generate(out):
    """Run generate.py into out, as the package build does."""
    subprocess.run([sys.executable, "-I", str(GENERATE), str(out)], check=True,
                   capture_output=True, text=True)
    return Path(out)


def running_wayland():
    """The environment, if this test runs inside a Wayland compositor
    (WAYLAND_DISPLAY names a socket in XDG_RUNTIME_DIR); otherwise None."""
    display = os.environ.get("WAYLAND_DISPLAY")
    runtime = os.environ.get("XDG_RUNTIME_DIR")
    if display and runtime and (Path(runtime) / display).exists():
        return dict(os.environ)
    return None


def have_gtk3():
    """Whether Python can draw with GTK 3 (python3-gi, gir1.2-gtk-3.0)."""
    check = "import gi; gi.require_version('Gtk', '3.0'); from gi.repository import Gtk"
    return subprocess.run([sys.executable, "-I", "-c", check], capture_output=True).returncode == 0


def gtk_probe(env, picture, theme=None):
    """Draw the probe's widgets with GTK 3 on Wayland; return (what it
    measured, everything it printed). theme sets GTK_THEME; without it GTK
    uses the theme GSettings names."""
    env = dict(env, GDK_BACKEND="wayland")
    if theme:
        env["GTK_THEME"] = theme
    result = subprocess.run([sys.executable, "-I", str(GTK_PROBE), str(picture)], env=env,
                            capture_output=True, text=True, timeout=60)
    output = result.stdout + result.stderr
    assert result.returncode == 0, output
    [probe] = tagged(output, "PROBE")
    return probe, output


def file_manager_probe(env, theme):
    """The style GTK 3 gives the parts of PCManFM's window, and the same
    parts in a window that is not PCManFM's."""
    env = dict(env, GDK_BACKEND="wayland", GTK_THEME=theme)
    result = subprocess.run([sys.executable, "-I", str(FILE_MANAGER_PROBE)], env=env,
                            capture_output=True, text=True, timeout=60)
    output = result.stdout + result.stderr
    assert result.returncode == 0, output
    [probe] = tagged(output, "PROBE")
    return probe, output


def css_errors(output):
    """GTK's complaints about the theme's CSS."""
    return [line for line in output.splitlines() if "Theme parsing error" in line or "gtk.css" in line]


def palette_probe(qml, env):
    """The palette a Qt Quick app gets with Qt's GTK platform theme."""
    env = dict(env, QT_QPA_PLATFORM="wayland", QT_QPA_PLATFORMTHEME="gtk3")
    result = subprocess.run([qml, str(PALETTE_PROBE)], env=env, capture_output=True, text=True,
                            timeout=60)
    output = result.stdout + result.stderr
    assert result.returncode == 0, output
    [probe] = tagged(output, "PROBE")
    return probe, output
