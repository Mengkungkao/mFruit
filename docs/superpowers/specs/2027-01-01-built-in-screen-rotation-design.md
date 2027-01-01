# A built-in screen stays turned

Approved by the owner on 2027-01-01.

**Why.** The Whisplay HAT Plus turned by 270° in Settings went back to
portrait after a restart: in the boot splash, at the login screen, and on the
desktop when the Pi started without a monitor. Touch at the login screen did
not work.

**Causes.** The rotation was only in the person's own files, which are read
after they log in. It was kept for each set of screens, and an HDMI port that
`cmdline.txt` forces on made a new set. cage does not know which screen a
touchscreen belongs to and spreads it over all of them.

**What was decided**

| Where | What |
|---|---|
| Saved layouts | The rotation goes for every set with the built-in screen; the last profiles match it with any other screen. A silent HDMI port makes no set beside it. |
| `cmdline.txt` | `video=DSI-1:panel_orientation=…`, written by `mfruitos-system` (`panelRotation`). Only this option changes; the first line is kept in `cmdline.txt.before-rotation`. |
| Login screen | kanshi turns the screen as that line says; `PanelTouch` puts touches where the finger is. |
| Boot splash | The kernel passes the option on; plymouth follows it. |

**Approaches not taken.** A file of our own for the login screen: it does not
reach the boot splash. labwc in place of cage at the login screen: it would
map touch, but it also brings key bindings and menus to a place where nobody
has logged in.

**Limits.** It is one setting for the computer: the last person to change it
decides. HDMI monitors are turned after login only. The HAT's driver loads
after the splash starts, so its first moment may be black.

**Degrees** (the same turn in wlroots and plymouth): 90° is `left_side_up`,
180° `upside_down`, 270° `right_side_up`.
