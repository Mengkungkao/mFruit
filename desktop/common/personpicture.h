// A person's round picture, which they chose in Settings. AccountsService
// keeps it, for the login screen, the lock screen and Settings.
#pragma once

#include <QString>
#include <QUrl>

namespace PersonPicture {

// Empty when there is none. Another picture has another address, so that an
// Image shows it at once. Only a PNG will do, which is what Settings makes:
// the login screen opens what anybody may have put there.
QUrl of(const QString &name);

// Where AccountsService keeps them; $MFRUIT_PERSON_PICTURES in the tests.
QString folder();

} // namespace PersonPicture
