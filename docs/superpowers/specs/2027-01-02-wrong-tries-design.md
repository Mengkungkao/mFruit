# The passcode for saved passwords, waits after wrong tries, and erasing

Asked for by the owner on 2027-01-02, who approved this design the same day.
Steps 1 and 2 of the order of work below are built, with the lock on Settings'
Lock Screen page; step 3 is not.

## What the owner asked for

- The passcode opens the saved passwords too (A in the
  [unlock screen's design](2027-01-02-unlock-saved-passwords-design.md)).
- After ten wrong passcodes, only the password.
- After ten wrong passwords, the computer erases.
- Waits between wrong tries as Apple has them: ten minutes, one hour, two
  hours.
- At the tenth wrong password a warning that all data will be erased (added
  with the approval).
- Settings > Lock Screen opens only after the passcode or the password (added
  while step 1 was built).

## What the person sees

| Wrong in a row | Apple's wait | Ours |
|---|---|---|
| 1 to 3 | none | none |
| 4 | 1 minute | 1 minute |
| 5 | 5 minutes | 5 minutes |
| 6 | 15 minutes | 10 minutes |
| 7 | 1 hour | 1 hour |
| 8 | 3 hours | 2 hours |
| 9 | 8 hours | 2 hours |
| 10 | locked, or erased if that is turned on | passcode: only the password works; password: erased if that is turned on, else 2 hours after every further try |

Source: Apple Platform Security, "Passcodes and passwords", read on
2027-01-02.

- Ten wrong tries take at least 5 hours and 16 minutes.
- The screen says "Locked" and how long still. While the passcode waits, the
  password works: who knows it is the owner.
- The same wrong one twice in a row counts once, as with Apple.
- Turning the computer off does not help: the wait starts again at the next
  start. A Raspberry Pi 4 has no clock that runs without power, so it is
  measured by how long the computer has been on.
- A right password forgets all wrong tries.
- With erasing turned on, the last three tries each say how many are left and
  what happens then. At the tenth a warning counts down before anything is
  erased, and the right password stops it.
- A wrong password counts at the login screen and the lock screen; a passcode
  there, on Settings' Lock Screen page and for the saved passwords. A password
  typed in polkit's prompt, in `sudo`, over SSH, in Settings or for the saved
  passwords does not count.

## How the waits work

- `mfruitos-system` counts, in `/var/lib/mfruitos-passcode` beside the
  passcode (`platform/system/src/tries.c`). Only root reads the counts. How
  long somebody still waits is for anyone to see, so that both screens show it
  without asking.
- A wait is measured with the kernel's clock since the start, sleep included,
  and its number for this start. After a restart the number is another one and
  the wait begins again. `mfruitos-waits.service` takes a wait away when it is
  over, so that one that was served does not come back.
- The last wrong one is remembered as a keyed hash in `/run`, to see that it is
  the same again. It is gone with the power.
- The login screen's PAM file asks before it looks at a password, so nobody
  gets past a wait with another greeter. The lock screen asks the service.
- If the files cannot be read or written: the passcode then needs the password,
  and a password is still checked. A full card locks nobody out.

## The lock on Settings > Lock Screen

- The page shows six dots, as the login screen does, and "Use Password". Its
  settings appear after the right one. It asks again each time it is opened.
- The passcode goes to `mfruitos-system` and counts as on the lock screen. The
  password is asked for by polkit, in the desktop's own password window
  (`org.mfruitos.system1.confirm`, never remembered).
- Somebody without a password sees the page straight away: there is nothing to
  ask for.
- It keeps somebody at an unlocked screen from changing them in Settings. It is
  no protection from a program that already runs as the person: the time until
  the screen turns off is an ordinary setting of theirs. Changing the passcode
  takes the password in `mfruitos-system` itself, whatever asks.

## Erasing

- A switch in Settings > Lock Screen, "Erase After 10 Wrong Passwords". **Off
  until the person turns it on**, as with Apple, with their password and a
  warning: mFruit OS has no backup.
- It deletes what belongs to that person: everything in their home folder,
  with app data and the browser's logins, the saved passwords and the
  passcode. Saved Wi-Fi passwords go too. Then the card is told that the space
  is free (`fstrim`), so that it can drop it.
- It does not touch other people on the computer, mFruit OS or the apps. The
  account and its password stay, so whoever tried the passwords cannot use the
  computer afterwards. Who has forgotten the password writes the card anew.
- Once it has begun, pulling the plug does not save anything: it goes on at
  the next start, before the login screen.
- Only tries at the login screen and the lock screen count. SSH, `sudo` and
  the administrator's password prompt do not, so nobody on the network can
  erase the computer.

## The passcode and the saved passwords

- The login password is never kept. The keyring gets a random key of its own,
  and that key is kept twice, in a file that only root reads
  (`/var/lib/mfruitos-passcode/1000.keyring`): encrypted with the password, and
  encrypted with the passcode. yescrypt makes the encryption's key from either,
  with a salt of its own, and AES-256-GCM of libgcrypt does the rest.
- At a login, `mfruitos-passcode` opens the key while PAM checks what was typed,
  and hands it to `gnome-keyring` once the session has started one. It is a
  program that PAM runs (`pam_exec`), as for the passcode itself, and not a
  module of ours: a fault in it cannot take greetd down. `gnome-keyring` is
  asked at its control socket, as its own PAM module does it, by a process that
  runs as the person.
- On the unlock screen the shell asks `mfruitos-system`, with the passcode or
  the password (`Open`), and hands the key on.
- While the person is logged in, the key is in memory for root only. So another
  passcode, or a password that was changed with `passwd`, gets it the first time
  it is used at the login or the lock screen. Logging out takes it away.
- Turning the passcode off gives the keyring the password back.
- Before the keyring is changed, a copy is kept until the next login that
  opened it.
- Setting, changing and removing the passcode need the password itself, to
  encrypt with. So Settings asks for it on its own sheet and hands it over with
  the call, where polkit asked before; `mfruitos-system` checks it.
- A passcode from before this opens the two screens, as it did. It opens the
  saved passwords after it was changed once: the key is made then, when the
  password is there.
- Nothing is changed for who has no passcode, nor where the saved passwords
  have another password than the login.
- Losing the file with the key is losing the saved passwords. So it stays when
  the package is purged, and the steps for an administrator leave it alone.

## What it does not do

Whoever takes the SD card out reads the files without typing anything,
because the card is not encrypted; waits and erasing are for someone who types
at the screen. With the card, the six digits are worked out in a short time
and with them the saved passwords. Encrypting each person's home folder would
stop both, and make erasing immediate and final. It is a project of its own,
and the next one worth doing here.

## Approaches to erasing

| | For | Against |
|---|---|---|
| **The person's own things, the account stays** (chosen) | Others lose nothing; a thief cannot use the computer | Who forgot the password writes the card anew |
| Everything, back to the first setup | Like a new phone | Hits everyone on the computer, and a thief gets a working one |
| A button "Erase" for anyone after ten tries | A way back without another computer | Any visitor could erase it |

## Order of work, each on its own

1. Waits and ten tries, for the passcode and the password.
2. The passcode opens the saved passwords.
3. Erasing, last. It is tested in containers with made-up people only, and on
   the Raspberry Pi with a test account, never with the owner's.
