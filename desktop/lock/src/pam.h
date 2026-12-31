// Asks PAM whether this is the person's password, as the person: pam_unix has
// its own small helper, unix_chkpwd, read the hash. It says yes only when PAM
// says so; anything else keeps the lock.
#pragma once

#include "passwordcheck.h"

// service is a file in /etc/pam.d, or in folder, which the tests give.
PasswordCheck::Answer askPam(const char *service, const char *user, const Secret &secret,
                             const char *folder = nullptr);
