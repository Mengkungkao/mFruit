"""mFruit OS: Thonny is dark while Dark Mode is on.

A Thonny plug-in (Thonny loads every module in thonnycontrib). Thonny has no
setting that follows the system, but it has a dark twin of its Raspberry Pi
theme. With Dark Mode on when Thonny starts, this draws the theme named
"Raspberry Pi", Thonny's default here, as "Raspberry Pi Dark", and the
default colours for code as the default dark ones. The person's settings are
not changed, so with Dark Mode off Thonny is as it was; and a theme they chose
themselves stays in both.
"""

import subprocess
import warnings

from thonny import get_workbench


def dark_mode():
    """Whether GNOME's interface settings, which Control Centre's Dark Mode
    sets, ask apps to be dark."""
    try:
        answer = subprocess.run(["dconf", "read", "/org/gnome/desktop/interface/color-scheme"],
                                stdout=subprocess.PIPE, stderr=subprocess.DEVNULL, text=True, timeout=5, check=False)
    except (OSError, subprocess.SubprocessError):
        return False
    return answer.stdout.strip() == "'prefer-dark'"


def load_plugin():
    if not dark_mode():
        return
    workbench = get_workbench()
    theme = workbench.get_option("view.ui_theme")
    if theme not in workbench.get_usable_ui_theme_names():
        # None chosen yet: Thonny takes its default once plug-ins are loaded.
        theme = workbench.get_default_ui_theme()
    with warnings.catch_warnings():
        # Thonny warns when a theme takes another's name, which is the point.
        warnings.simplefilter("ignore")
        if theme == "Raspberry Pi":
            workbench.add_ui_theme("Raspberry Pi", "Raspberry Pi Dark", {})
        if workbench.get_option("view.syntax_theme") == "Default Light":
            workbench.add_syntax_theme("Default Light", "Default Dark", {})
