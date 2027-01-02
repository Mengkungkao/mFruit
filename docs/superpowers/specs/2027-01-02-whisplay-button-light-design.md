# The Whisplay HAT's button and light

Decided with the owner on 2027-01-02, who has seen and approved the three
buttons.

## Why

The HAT has a button and an RGB light that nothing in mFruit OS uses. The
button is the one part of the device to reach without looking; the light can
be seen with the screen off.

## The button

| The person | What happens |
|---|---|
| Presses it | The desktop locks and the screen turns off |
| Presses it while the screen is off | The screen turns on, at the lock screen |
| Holds it for 3 seconds | The screen dims, with three round buttons and nothing else: Log Out, Restart, Shut Down |
| Presses it while those show, or taps beside them | They go, and nothing else happens |

- Each of the three asks once more, as in Control Centre.
- They come up on every screen: the one in use may not be the HAT's.
- Locked, or at the login screen, the button only turns the screen on, so that
  nobody shuts the computer down without the passcode or the password.

## The light

The first in this list that is so:

| Light | Meaning |
|---|---|
| Blinking red | Security warning, until its notification is closed |
| Green | The camera is in use |
| Orange | The microphone is in use |
| Steady blue | Files are being copied |
| Off | None of these |

- **Warning:** five wrong passwords within ten minutes (login, administrator
  rights, SSH), or an SSH login from a device that has not logged in to this
  computer before. It cannot see every attack, and does not say so.
- **Copying:** reading or writing a USB drive or a memory card, and files over
  SSH (scp, sftp, rsync). Not a browser's downloads.

## How

- **The kernel drives the pins.** An overlay in `mfruitos-whisplay-drivers`
  gives the light to `leds-gpio` (and green to `pwm-gpio`, as orange needs a
  part of it) and the button to `gpio-keys`. Names follow PiSugar's demo:
  `whisplay:red`, `whisplay:green`, `whisplay:blue`, and the input device
  `whisplay-button`.
- **Pins:** 23, 24, 25 are driven and 17 is only read. The owner allowed these
  four, for this HAT only; the overlay loads only when its EEPROM is there.
- **The button** is read by the shell, as the person at the screen; udev gives
  them that one device, and the compositor leaves it alone.
- **The light** belongs to a small service of root's, so that an app can
  neither turn it off nor imitate it.
- **The microphone:** the kernel's state of each capture device
  (`/proc/asound`). **The camera:** whether it streams; this has to be tested
  with a camera, and none is connected to the owner's Raspberry Pi.

## Approaches

- **Programs that set the pins themselves**, as PiSugar's older demo does: no
  overlay, but any program can then take the pins. Dropped.
- **The kernel's drivers** (chosen): the pins are claimed, and there is no
  driver of ours to keep.
- **Holding opens Control Centre's Power page**: proposed first; the owner
  prefers the dimmed screen with only the three buttons, as on a tablet.
