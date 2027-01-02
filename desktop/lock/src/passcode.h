// The passcode of the person who is logged in, which mfruitos-system keeps and
// checks (org.mfruitos.System1.Passcode): only root may read it.
#pragma once

#include "passwordcheck.h"

// They have one, and it was not wrong too often. Seen from the files that
// mfruitos-system keeps, without starting it.
bool passcodeUsable();
// Whether it is theirs.
PasswordCheck::Answer askPasscode(const Secret &secret);
// Before a password is checked: counts it, and says whether it has to wait
// after the wrong ones before it. Without mfruitos-system nothing waits.
bool passwordWaits(const Secret &password);
// Their password was right: the wrong ones are forgotten, and the passcode
// can be used again. mfruitos-system checks the password itself.
void renewPasscode(const Secret &password);
