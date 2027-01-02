// The passcode of the person who is logged in, which mfruitos-system keeps and
// checks (org.mfruitos.System1.Passcode): only root may read it.
#pragma once

#include "passwordcheck.h"

// They have one, and it was not wrong too often. Seen from the files that
// mfruitos-system keeps, without starting it.
bool passcodeUsable();
// Whether it is theirs.
PasswordCheck::Answer askPasscode(const Secret &secret);
// Their password was right: after wrong passcodes the count starts again.
// mfruitos-system checks the password itself.
void renewPasscode(const Secret &password);
