"""mFruit OS: Thonny's menus close when its window is left.

A Thonny plug-in (Thonny loads every module in thonnycontrib). An open menu is
an X11 window of its own that no window manager looks after. When Thonny is
minimised, or another app comes forward, labwc takes the keyboard from it, but
its menu stays, in front of everything. This closes the menu then, as other
apps do.
"""

# What is open: a menu of the menu bar, or one that came with a right click.
# While one is open it has the keyboard. When labwc takes that away, Tk says that
# nothing of Thonny's has it, or, with the pointer over Thonny, that the window
# has. The grab goes too, or Thonny would go on taking every click.
CLOSE = """
set focus [focus -displayof .]
if {$focus ne "" && [winfo class $focus] eq "Menu"} return
foreach open {menuBar popup} {
    set menu $::tk::Priv($open)
    if {$menu ne "" && [winfo exists $menu]} {
        catch {$menu activate none}
        catch {$menu postcascade none}
        ::tk::MenuUnpost $menu
    }
}
"""


def close_menus_that_are_left(window):
    """Closes the open menu of this Tk window's app once the menu has lost the
    keyboard."""
    # At once, to go with its window. A menu that opens has the keyboard by the
    # time the window hears that it lost it. In Tcl, as tkinter does not know
    # the menu bar's own menus.
    window.bind_all("<FocusOut>", lambda event: window.tk.eval(CLOSE), add="+")


def load_plugin():
    from thonny import get_workbench

    close_menus_that_are_left(get_workbench())
