# Settings: General, and Storage in it

The owner asked on 2026-12-29 for Settings with more in it and less to look
at, as on a MacBook: General (About, Storage and so on) and Accessibility.
They approved this design on 2026-12-30, in this order: General and Storage;
Accessibility; Lock Screen and Sleep; Keyboard and Mouse. This is the first
part. The last two get a design of their own first.

## What the person sees

- **The list** goes from nine pages to seven: Wi-Fi, Bluetooth | General,
  Appearance, Display, Sound | Raspberry Pi. Accessibility will be the eighth.
- **General** is a short list: About, Software Update, Storage, Date & Time.
  Each opens in the same place, with a way back to General. Updates that wait
  and the space in use are said beside their rows.
- **Search** still goes straight to any setting. Under a page that is in
  General it says General; under a setting, the name of its page, as before.
- **Storage**: how much is in use, with a bar in colours, and what uses it:
  Apps (opens mFruit Store), Your Files (opens the file manager), Downloaded
  Packages (Clear, which asks for the password), Bin (Empty, which asks
  first) and System, the rest. The page opens at once and fills in the numbers
  as they are counted.
- **USB drives** that are connected are under it, each with Eject.

## Approaches for the list

- **A. General holds a few pages (chosen).** Fewer rows to read, and what is
  seldom used is one step away. The way MacBooks and phones do it.
- B. Every page in the sidebar: one tap less, but eleven rows now and fifteen
  with what comes next.
- C. One long General page with everything on it: no more steps, but a long
  scroll in which Storage and About are hard to find.

## Decisions

- **A page keeps its name.** `mfruit-settings software-update`, which the
  shell opens, and every other PAGE/ITEM work as before: `pages.json` lists
  the four pages inside General, and the names stay unique.
- **Back.** Beside the list there was no way back, as there was nothing to go
  back to. A page inside General has the bar with "General" there. In one
  column, back goes to where the person came from: General, or what they
  searched for.
- **What counts as what.** *Apps* is every package of a program that shows in
  the home screen, with the packages made from the same source (LibreOffice's
  program is not in the package that has its icon), `/opt`, `/usr/local` and
  Flatpak's. *Your Files* is the home folder without the Bin. *Downloaded
  Packages* are the .deb files apt keeps. *System* is what is left, so the
  parts always add up to what is in use.
- **In use** is the size less what can still be written. Linux keeps some
  space for itself; it is in System. The sizes are in GB of 1000 MB, as they
  are printed on cards.
- **Counting** is done in a thread of its own, on the system's own file
  system, with files that have several names counted once. It stops when the
  page is left. A file that cannot be read is in System.
- **Emptying the Bin** removes what is in the Bin's own folders and never
  follows a link out of them. It cannot be undone, so it asks.
- **Clearing downloaded packages** is `apt-get clean`, by a new method of
  `mfruitos-system`, `org.mfruitos.System1.Storage.ClearPackages`, with a
  polkit action of its own. An administrator at the screen may change most
  settings without a password; this one asks. While apt is at work the call
  fails and says so.
- **Eject** goes to UDisks, which is there already: every part of the drive is
  closed, then it is turned off, so that it can be unplugged. A drive the
  system itself runs from is not in the list.

- **General is the page at first** in a wide window, where Appearance was: the
  owner asked for it on 2026-12-30, after trying it on the Pi. A page opened
  from it counts as chosen, so it stays when the window becomes narrow.

## Left out

- Which files are large, or old: that is a file manager's work.
- Formatting a drive: too easy to lose something with.

## Tests

- C++: the page list and search with pages inside pages; back; counting (hard
  links, links, unreadable folders); emptying a Bin with links and read-only
  folders in it; the drives against a stand-in for UDisks.
- QML: the pages driven with the keyboard and the mouse, wide and narrow.
- `tests/test_system.py`: ClearPackages with a stand-in for apt-get, and with
  polkit saying no. CI runs the real apt-get in the package test.
