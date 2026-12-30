// How the login screen and the lock screen name a person, from the password
// database.
#pragma once

#include <QString>

namespace PersonName {

// The first field of GECOS ("Alice Liddell,,,"), or the login name.
QString realName(const QString &name, const QString &gecos);
// One or two letters, for the round picture.
QString initials(const QString &realName);

} // namespace PersonName
