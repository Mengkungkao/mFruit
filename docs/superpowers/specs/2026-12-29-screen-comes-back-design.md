# A screen that comes back is set up again

Approved by the owner on 2026-12-29 ("yes, build it this way, black screen fix
first"), with the design for two screens, which follows.

## Why

The owner's monitor on HDMI went black, or lost its sound, until the Raspberry
Pi was restarted. A recording of 2026-12-29 shows how: the hot-plug line
dropped for 3.4 seconds; when it came back the kernel asked the monitor once
for its details (EDID) and got nothing; 1.6 seconds later the monitor answered,
and nobody asked. While the kernel has no details the monitor takes no sound
and has no name, and the compositor, which looks only at a hot-plug event,
keeps the screen as it was. A log-in screen, which asks afresh, had the details
at once, after 12 minutes without them.

## What it does

`mfruitos-screens`, in `mfruitos-system`: while a connected HDMI screen has no
details, ask for them again, after 2, 2, 4, 8, 16 and then 30 seconds. Once it
answers, tell the kernel that the screen has gone and, a second later, that it
is back. That is what pulling the cable out and in does: the compositor sets
the screen up from nothing, with its own resolution, its name and the settings
kept for it, and the shell looks after its sound.

- With every screen all right it ends at once. udev starts it when a screen
  comes or goes, and systemd once as the computer starts; it does not stay.
- After ten times without an answer (three minutes) it leaves the screen as it
  is, until the next event. A port that is still forced on (below) has no event
  when its screen comes back, so there it goes on, once a minute.
- At most three times in a row is a screen set up again.
- Stopping it in the middle does not leave a screen off.

## How

The kernel's own file, `/sys/class/drm/card*-HDMI-A-*/status`, takes the words:
`detect` asks again, `off` and `detect` are gone and back. On a port that is
still forced on, `on-digital` and `on` ask again.
Only root may write there, so it runs as root, in systemd's sandbox, without
any capability and without the network.

## A port that is forced on (added 2026-12-29)

The owner's Pi has `video=HDMI-A-1:1920x1080@60D`: port 1 is on whatever is
plugged in, which hides from the compositor that a screen went. They took the
`D` away to try this out. Pulling the cable out and in then worked on both
ports, but they did not like the start ("blank color and blank black after
login screen") and want it back to how it was; and they want a port to count
only while something is plugged in, port 1 being the main screen.

So the word stays in `cmdline.txt`, and counts for the start: a sleeping
monitor gets a picture. Once any screen has given its details, the helper
writes `detect` to the ports that are forced on, which ends the force and
changes nothing on a port with a screen. It does so once after each start.

## Not in it

A cable or a monitor that is broken: the screen is black while it is away.

## Approaches

1. **A small helper at the kernel's file** (chosen).
2. In the shell: it may not write there, and there may be no shell yet.
3. A saved EDID (`drm.edid_firmware`): for one monitor only, and wrong for any
   other.
4. Changing the kernel or the compositor: not ours to write.
