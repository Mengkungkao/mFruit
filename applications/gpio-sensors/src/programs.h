// The programs the person takes along: saved in a folder of theirs, where
// Thonny opens them.
#pragma once

#include <QString>

namespace Programs {

// "GPIO Programs" in the person's Documents; the tests have their own.
extern QString folder;

// Saves it under this name, or with _2, _3 and so on after it: one that is
// there is never written over, as the person may have gone on with it. The
// same program again is the one that is there. Its path; "" with the error
// when it cannot be saved.
QString save(const QString &folder, const QString &name, const QString &text, QString &error);
QString save(const QString &name, const QString &text, QString &error);

} // namespace Programs
