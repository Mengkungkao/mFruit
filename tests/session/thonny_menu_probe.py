"""Stands in for Thonny with a menu open: a Tk window of its class, with the
plug-in that closes menus (its path is the first argument). Prints where to
click for File, "open" as the menu comes, and "closed" as it goes, with how many
milliseconds after the keyboard was taken from it."""

import importlib.util
import sys
import time
import tkinter as tk

spec = importlib.util.spec_from_file_location("mfruit_menus", sys.argv[1])
plugin = importlib.util.module_from_spec(spec)
spec.loader.exec_module(plugin)

main = tk.Tk(className="Thonny")
main.title("Thonny")
bar = tk.Menu(main)
file = tk.Menu(bar, tearoff=0)
for name in ("New", "Open", "Save"):
    file.add_command(label=name)
bar.add_cascade(label="File", menu=file)
main.config(menu=bar)
tk.Text(main).pack(fill="both", expand=True)

# Tk shows a copy of the menu, under the bar's own copy.
SHOWN = """
set shown 0
foreach bar [winfo children .] {foreach menu [winfo children $bar] {
    if {[winfo class $menu] eq "Menu" && [winfo ismapped $menu]} {set shown 1}
}}
set shown"""
FOCUS = 'set focus [focus -displayof .]; expr {$focus eq "" ? "" : [winfo class $focus]}'
was = False
left = None


def keyboard_went(event):
    global left
    if was and left is None and main.tk.eval(FOCUS) != "Menu":
        left = time.monotonic()


def look():
    global was, left
    now = main.tk.eval(SHOWN) == "1"
    if now and not was:
        left = None
        print("open", flush=True)
    elif was and not now:
        print("closed", "?" if left is None else round((time.monotonic() - left) * 1000), flush=True)
    was = now
    main.after(5, look)


# Before the plug-in, to hear of it first.
main.bind_all("<FocusOut>", keyboard_went)
plugin.close_menus_that_are_left(main)


# The bar is over what winfo_rooty() counts from.
main.after(2000, lambda: print("click", main.winfo_rootx() + 15, main.winfo_rooty() - 10, flush=True))
look()
main.mainloop()
