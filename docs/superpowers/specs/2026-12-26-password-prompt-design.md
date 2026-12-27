# The password prompt

Prompt 06, task 2, what was left of it: "a non-admin user gets a password
prompt". The owner approved this design on 2026-12-26, as part of the shell,
with the quiet Cancel in Settings.

## Why

Someone who is not an administrator is refused by Settings today, with no way
for an administrator to type a password. polkit asks for one through an
authentication agent, and the desktop session has none. Other apps that ask
polkit for permission fail in the same way, for administrators too.

## What the person sees

```
                 (lock)
        Administrator Password
  A password is needed to change the time zone.
  [ AR  Alex Rivera                        v ]
  [ ••••••••                                 ]
        Cancel      |       Allow
```

- The screen under the status bar dims, and the prompt takes the keyboard.
  Nothing else of the shell opens over it. A window cannot cover it.
- It says what the password is for, in the words of the polkit action.
- It shows whose password it wants. With several administrators, the row
  opens a list to choose from. The person at the screen comes first if they
  are one.
- A wrong password: "That password did not work. Try again."
- Cancel or Escape: nothing changes, and Settings says nothing.
- A right password is kept five minutes for the same app and the same kind of
  change. That is polkit's `auth_admin_keep`, as before.
- With the on-screen keyboard up, the prompt moves to the middle of what is
  left, and leaves out the lock and then the person when that is little.
- When the app that asked is closed, the prompt goes away.
- Two apps that ask at once are asked for one after the other.

## Approaches

| | For | Against |
|---|---|---|
| **In the shell** (chosen) | Looks like the desktop, is over everything, no extra program | A crash of the shell while it asks refuses the change |
| A program of its own | Keeps the password out of the shell | One more Qt program always running |
| Debian's `lxpolkit`, `mate-polkit` or `lxqt-policykit` | Least work | Looks different, and is a window that can end up behind others |

## How

- **`PolkitAgent`** (shell, C++) registers the shell with polkit as the
  authentication agent of the login session, through polkit's own library
  `libpolkit-agent-1`. The library runs polkit's helper, which checks the
  password with PAM as root; the shell has no privileges. It starts after
  the shell, never blocks it for polkit to start, and tries again a few times
  if the session has an agent that has not quite gone.
- **`PasswordAgent`** (shell, C++) knows nothing of polkit: the requests
  waiting, who can answer, what is being checked, and what went wrong. It
  can be tested with a stand-in for the check. **Tests never run polkit's
  helper on the computer that builds them.**
- **`PasswordPrompt.qml`** is the layer-shell surface, on the overlay layer
  with the keyboard. Its exclusive zone is 0, so the compositor keeps it
  clear of the status bar and of squeekboard, whose zone is its height.
  **`PasswordPanel.qml`** is what is on it.
- The password is never logged or kept. The copy the shell makes to send it is
  overwritten afterwards; Qt's text field can only be emptied.
- **`mfruitos-system`** answers a prompt that was put away with
  `org.mfruitos.System1.Error.Cancelled`, not `AccessDenied`: polkit says so
  with the detail `polkit.dismissed`. Settings then says nothing.
- **Wi-Fi** goes to NetworkManager, which does not say that a prompt was put
  away, and QtDBus waits 25 seconds, less than it takes to type a password.
  So before joining a new network or forgetting one, Settings asks polkit
  itself for NetworkManager's action (`settings.modify.system`), and only
  then NetworkManager, for which polkit still has the answer. When polkit
  cannot be asked, NetworkManager decides, as before.
- The messages of `org.mfruitos.system1.policy` say it in plainer words.

## Left out

- Fingerprints and security keys: PAM may ask for them, but the prompt only
  has a text field.
- The login screen.
- Which app asked: an app could give another's name.
- Restart and Shut Down in Control Centre stay not interactive: an app that
  blocks them, such as an update being installed, is not to be overruled by a
  password there.

## Tests

- C++: `PasswordAgent` with a stand-in check; `PolkitAgent`'s listener called
  as polkit's library calls it.
- QML: the panel with the mouse and the keyboard, at small heights too.
- `mfruitos-system` and Settings against stand-ins that say "dismissed".
- CI's desktop session: a person who is not an administrator changes the time
  zone in Settings: cancelled, a wrong password, then the right one, checked by
  the real helper and PAM; polkit's daemon is a stand-in, as a container has no
  login session. And with squeekboard up.
- On a Pi (`tests/device/password.sh`): the real polkit in a real login, with
  an account made for the test and removed again.
