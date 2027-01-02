# Users in Settings

Approved by the owner on 2027-01-02.

## What it is

A page opened by tapping the account at the top of Settings, and found by the
search. It is not another row in the list.

**Your account**: the picture (a photo, or the initials), the name that is seen
(the login name and the files stay as they are), the password (the old one, and
the new one twice), and the passcode, which opens Lock Screen.

**Other users**: everybody else, as Standard or Administrator, and Add User…:
a name, a login name that is suggested from it, a password twice, and the type.
Tapping a person changes their name or type, gives them a new password, or
deletes them. Deleting asks whether to keep their files, and keeping is chosen
already.

The picture is shown in Settings, on the login screen and on the lock screen.

## Safety

- Changing anybody but yourself asks for an administrator's password, every
  time (polkit's `org.mfruitos.system1.users`, without `_keep`).
- Nobody can delete themselves, somebody who is logged in, or the only
  administrator; nor can the only administrator become a standard user.
- New people's folders are for them only.

## Approaches

1. **Settings calls AccountsService itself.** The least code. But
   AccountsService deletes anybody it is told to, gives new people no access to
   the camera or the GPIO pins, and leaves a deleted person's kept files to
   whoever gets their number next.
2. **Our service runs adduser, usermod and userdel.** Everything in one place,
   but it does again what AccountsService does already, pictures included.
3. **Our service checks, calls AccountsService, and finishes** (chosen). The
   interface is `org.mfruitos.System1.People`.

A person's own name and picture go to AccountsService directly, which allows
them without a password. Their own password goes through `passwd`, which asks
for the old one and keeps the keyring's password the same.

## Left out

Switching between people without logging out, guests, and parental controls.

## Known limits

- Somebody who gets a new password from an administrator still needs the old
  one for the passwords saved in their keyring.
- The new person's login name is refused when `/home` already has a folder of
  that name, such as the kept files of somebody deleted.
