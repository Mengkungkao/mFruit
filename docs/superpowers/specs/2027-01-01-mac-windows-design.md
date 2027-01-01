# Windows as on a Mac, and as on an iPad on a built-in screen

State: the owner approved how it looks and works on 2027-01-01 ("like mac";
"if the screen like whisplay it should be like ipad, if the hdmi should like
mac"). Not built.

## Why

Apps open maximised today, with the buttons at the right of a title bar that
takes room under the status bar. The owner wants windows to work as on a Mac,
so that the whole desktop feels like one.

## What a person sees

| | On a monitor (HDMI) | On a built-in screen (such as the Whisplay HAT Plus) |
|---|---|---|
| An app opens | as a window in the middle, or in full screen if it was last left so | in full screen |
| Dialogs, windows of a fixed size | at their own size | at their own size |

- **Buttons** at the left of the title bar, round: close (red), minimise
  (yellow), full screen (green). Grey in a window that is not in front. Each
  shows its symbol under the pointer. They are drawn for mFruit OS.
- **Full screen:** the app fills everything under the status bar and has no
  title bar. The three buttons are at the left of the status bar, before the
  app's name. Green, or a double click on the name, makes it a window again,
  at the size it had, and the buttons are back on the window.
- **Minimise** puts a window away; its icon in the dock brings it back.
- **Split screen:** drag a window to the left or right edge for half, to a
  corner for a quarter, to the top for full screen. Colour shows where it will
  go. A right click on green has Left Half, Right Half and Full Screen.
  Super+Left and Super+Right do halves, Super+Up full screen, Super+Down a
  window again. A half keeps its title bar and buttons.
- **Each screen is its own:** the status bar shows the name and the buttons of
  the window in front on that screen.
- **The whole screen:** a video or a game that asks for it covers the status
  bar too, as now.

## The dock

The owner, 2027-01-01: "make it able to pin another apps, add more to dock or
remove apps from dock, when holding (if touch screen) or right click mouse on
the running application show a option lists and "terminate" on the most
buttom".

- A right click, or a finger held, on an app in the dock opens a menu over its
  icon: the app's windows by name when it has several, or Open when it has
  none; Minimise, Full Screen; **Add to Dock** or **Remove from Dock**; Quit,
  which closes its windows, so the app can ask about unsaved work; and last, in
  red, **Terminate**, which ends the app at once. That loses unsaved work, so
  it asks once more, in the same place. An app that is not running has only
  Open and Remove from Dock.
- An app that is not running is added from the home screen: a right click on
  it, Add to Dock; or drag it onto the dock, with a finger too. Removed from
  the dock, it is on the home screen again.
- Terminate ends everything in the app's own systemd unit, as the person, not
  as root. An app that has no unit of its own cannot be ended so, and the menu
  leaves Terminate out.
- The choices are kept in the person's `~/.config/mfruitos/shell.conf`
  (`Dock/pinned`), which the dock reads today.

## Approaches

1. **labwc's own maximising with no title bar, and the shell's buttons**
   (chosen). labwc 0.20.2 hides the title bar of a maximised window
   (`maximizedDecoration`), puts buttons at the left, snaps to edges and
   corners, and a window rule can ask which screen a window is on. The shell
   can already close, minimise and restore through wlr-foreign-toplevel.
2. Real full screen with a status bar that comes down at the top edge, as on a
   Mac. The buttons would be hidden until looked for, and touch has no pointer
   to look with. The owner asked for them in the bar.
3. Another compositor, or a patched labwc, with animation. Too much to keep up.

## Limits

- Windows change size at once: labwc has no animation.
- Apps that draw their own header (some GTK apps, Chromium) keep it in full
  screen, so their buttons show there and in the status bar.
- labwc's buttons do not know a long press: the menu of green is a right
  click. The shell cannot ask labwc to split, so the status bar's green has no
  such menu; Super+Left works from full screen.
- Two halves do not resize each other.
- An app that was left in full screen shows as a window for a moment first:
  the shell asks for full screen once the window is there.

## Not part of this

Changing the order of apps in the dock, animation, Mission Control, several desktops, a menu bar with the app's menus.
Settings keeps opening at its own size.
