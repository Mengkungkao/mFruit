# A passcode for the login and lock screens

Asked for and approved by the owner on 2027-01-01.

## Why

On a touch screen, and above all on a small one, a password is slow to type.
Six digits on large round buttons are not. With a monitor and a keyboard the
same six digits are typed.

## What it is

- Six digits, for the login screen and the lock screen. The sixth one submits.
  A wrong passcode shakes the dots and clears them.
- The number buttons show when a touch screen is there, or when no keyboard is
  connected. Digits from a keyboard always work.
- "Use Password" goes to the password, and "Use Passcode" back.
- Settings > Lock Screen turns it on, changes it and turns it off. Each asks
  for the person's password first.
- The password stays what it was: for administration, for SSH and on a console
  the passcode does nothing.
- After ten wrong tries in a row (five until 2027-01-02) only the password
  works, until it has been used once. The count survives a power cut. From the
  fourth on, the next try waits
  ([design](2027-01-02-wrong-tries-design.md)).

## Approaches

1. **A passcode beside the password** (chosen). It opens the desktop only.
2. The password itself as six digits. Nothing to build, but SSH and `sudo`
   would then be protected by six digits too.
3. The password kept on the disk, encrypted with the passcode, so that the
   login also opens the person's keyring. Six digits are worked out in a short
   time by whoever has the SD card, and then they have the password.

## How

- `/var/lib/mfruitos-passcode` holds a file for each person, by number, which
  only root reads: their name and the passcode's yescrypt hash. Beside it are
  the count of wrong tries, and a mark that the password is needed. That the
  files are there is for anyone to see: so the login screen knows what to show
  without starting a service.
- `mfruitos-system` has the code. `/usr/libexec/mfruitos-passcode` is its
  program for PAM: `/etc/pam.d/mfruitos-login` runs it, as root, before the
  password is checked, and only for someone who has a passcode.
- The lock screen runs as the person, so it asks `mfruitos-system`, over
  `org.mfruitos.System1.Passcode`. The service answers for the caller only.
- After a right password the count starts again. The lock screen hands the
  password over for that, and the service checks it before it believes it.
- Setting and removing it takes the person's own password, of an administrator
  too. Until 2027-01-02 polkit asked for it; now it comes with the call, as the
  saved passwords need it ([design](2027-01-02-wrong-tries-design.md)).

## What it does not do

- It did not open the keyring at first. Since 2027-01-02 it does
  ([design](2027-01-02-wrong-tries-design.md)).
- Six digits do not stop someone who has the SD card. Neither does the
  password: the card is not encrypted.
