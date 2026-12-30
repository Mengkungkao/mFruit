// What the Software Update page decides from what PackageKit says, beside
// what its numbers mean (packagelogic.h of desktop/common). No D-Bus here.
#pragma once

#include "packagelogic.h"

#include <QList>
#include <QString>

namespace updatelogic {

struct Change {
    QString name;
    QString version;
    QString summary;
    packagelogic::Kind kind = packagelogic::Kind::None;

    bool operator==(const Change &) const = default;
};

// Whether the info of a package that GetUpdates lists is an update to install
// (its urgency), not one held back or a consequence of another.
bool isUpdate(uint info);

// mFruit OS's own first, then by name.
void order(QList<Change> &changes);

// An update of this package is in use only once the computer restarts: the
// kernel, firmware, and what the desktop runs on.
bool wantsRestart(const QString &name);

// What went wrong, for the page; details is PackageKit's or apt's text.
QString problemText(uint code, const QString &details);

} // namespace updatelogic
