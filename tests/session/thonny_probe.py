"""Stands in for Thonny, whose window comes from Tk: a main window that names
no window type, and a dialog that does, both of the class Thonny. Prints the
screen's size and theirs once they are up."""

import tkinter as tk

main = tk.Tk(className="Thonny")
main.title("Thonny")
main.geometry("500x300")

dialog = tk.Toplevel(main, class_="Thonny")
dialog.withdraw()
dialog.title("Thonny options")
dialog.geometry("300x200")
dialog.wm_attributes("-type", "dialog")
dialog.transient(main)


def report():
    print("screen", main.winfo_screenwidth(), main.winfo_screenheight())
    print("main", main.winfo_width(), main.winfo_height())
    print("dialog", dialog.winfo_width(), dialog.winfo_height())
    main.destroy()


main.after(1500, dialog.deiconify)
main.after(4000, report)
main.mainloop()
