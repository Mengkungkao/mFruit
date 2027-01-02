# The lock screen as on a tablet, and one movement from passcode to password

2027-01-02. Approved by the owner, who asked for a lock screen as on an iPad, a
change between the passcode and the password that looks as on a Mac or an iPad,
and for both to be smooth and fast.

## What it does

- **The lock screen opens on the wallpaper, with the date and a large clock.**
  A swipe up that follows the finger, a press, a click or a key blurs the
  wallpaper and brings the passcode or the password. What is typed while the
  time shows counts: the first digit is not lost. Once it is right, everything
  moves up and away, and the desktop is there. Left alone for 30 seconds, it
  goes back to the time and forgets what was typed.
- **With a touch screen, or with no keyboard**, the passcode is in the middle
  with its number buttons. **At a monitor with a keyboard**, the picture, the
  name and a small field are near the bottom, under the clock.
- **The six dots turn into the password field**, and back, in a quarter of a
  second, while the number buttons fade. The on-screen keyboard comes up in the
  same movement when it is needed. Asked to go back halfway, it turns round
  where it is.
- **The login screen** has the same look and the same movement, and starts at
  the passcode. It keeps its own background: whose wallpaper it is shows after
  they logged in. Since `mfruitos-greeter` 0.17, as the owner asked, the
  passcode is at the same place as on the lock screen on every screen, with the
  person's name over it, and Change User is at the top left.
- **Reduce Motion**: everything only fades, in its place.

## Approaches

1. **One number for the movement** (`mix`, from the passcode, 0, to the
   password, 1), from which every place, size and opacity follows. Picked: it
   can turn round at any moment without a jump, and nothing can be left behind.
2. QML states with transitions for each part. Each part has its own animation,
   and turning round halfway makes them end at different times.
3. Two pages that fade over each other. Simple, but it is not what was asked:
   the dots should become the field.

For the blur, the wallpaper is blurred once into a picture of its own, and that
fades in over the sharp one. Blurring again in each frame is too slow for the
Raspberry Pi 4. Without a graphics processor (Qt's software renderer) the
wallpaper stays sharp under the same veil.

## Not in it

Notifications or widgets on the lock screen, and a picture of its own for it.
