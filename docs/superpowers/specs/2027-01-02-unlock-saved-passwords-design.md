# The screen that opens the saved passwords

The owner asked for it on 2027-01-02: GNOME's "Authentication required"
window, which Chromium brings up after a login with the passcode, should look
like mFruit OS, take the passcode or the password, and fade into the app once
it is right.

## Why it comes up

`gnome-keyring` keeps the passwords of apps in a file that the login password
encrypts. A login with the password opens it. A login with the passcode
cannot: the passcode is not that password
([passcode design](2027-01-01-passcode-design.md)). So the first app that
wants a saved password is asked for it, in a window of GNOME's library, which
is small, looks different and is not made for a finger.

## What the person sees

```
  Chromium                     Q  wifi  bt  vol  18:50
                        (lock)
               Unlock Saved Passwords
   An app wants to use the passwords saved on this computer.
              ( ••••••••                 > )
                       Cancel
```

- The screen under the status bar is covered by the blurred wallpaper. The
  field has the keyboard, and the on-screen keyboard comes as for any field.
- Right: the screen fades and the app is there.
- Wrong: the field shakes, says so, and is empty for the next try.
- Cancel or Escape: the app goes on without its saved passwords.
- It does not say which app asks, because `gnome-keyring` does not tell.
- Other questions that come the same way look the same: another keyring, a new
  password (typed twice), or a plain yes or no, in the words of the program
  that asks.

## Approaches

| | For | Against |
|---|---|---|
| **In the shell, with GNOME's library `libgcr`** (chosen) | The way GNOME Shell does it: nothing in `gnome-keyring` or the apps changes, and the password is encrypted on the bus | The shell needs one more library |
| The protocol written by ourselves | No library | Cryptography of our own, for nothing |
| GNOME's window with a theme | Least work | Still a small window among others, with no way to a passcode |

## How

- **`KeyringPrompter`** (shell, C++) has the name
  `org.gnome.keyring.SystemPrompter` on the session bus, which `gnome-keyring`
  asks. `GcrSystemPrompter` answers there; each of its prompts is a small
  GObject of ours that hands the question on. No other program is given the
  name while the shell runs.
- **`KeyringAgent`** (shell, C++) knows nothing of D-Bus: what is asked, what
  is being checked, and what went wrong.
- **`KeyringScreen.qml`** is the layer-shell surface and **`KeyringPanel.qml`**
  what is on it, with the login screen's password field.
- The password is never logged. The copy that waits for the program is in
  memory that is not swapped to the card, and is overwritten afterwards.
- It waits while an administrator's password is asked for.

## The passcode here

The owner chose A on 2027-01-02, and it is built
([design](2027-01-02-wrong-tries-design.md)). To open the saved passwords
with the passcode, the computer has to keep their key encrypted with six
digits. Someone with the SD card can try all million of them, and then read
every saved password.

- **A**: both open them, with that risk.
- **B**: only the password does, as before.

The screen has the passcode's dots and number buttons (`PasscodePane`), which
the login and lock screens share, and a line that changes to the password.

## Tests

- `tst_keyring`: the agent alone; a program that asks with GNOME's library on
  a private bus; and the real `gnome-keyring`, in a home of the test's own,
  with a wrong and then the right password.
- `tst_keyringpanel.qml`: the keyboard, a finger, wrong passwords, and that it
  fits the HAT upright and lying and a monitor, with and without the on-screen
  keyboard.
- In the session test, `gnome-keyring` asks the installed shell.
- On the Raspberry Pi: a login with the passcode, then Chromium.
