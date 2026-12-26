// What the Software Update page decides from what PackageKit says: its
// numbers (pk-enum.h of PackageKit), names, sizes and words. No D-Bus here.
#pragma once

#include <QList>
#include <QString>

namespace updatelogic {

// PackageKit's roles, transaction flags and exits, where Settings uses them.
constexpr uint roleGetUpdates = 9;
constexpr uint roleRefreshCache = 13;
constexpr uint roleUpdatePackages = 22;
constexpr qulonglong filterNone = 1u << 1;
constexpr qulonglong flagOnlyTrusted = 1u << 1;
constexpr qulonglong flagSimulate = 1u << 2;
constexpr uint exitSuccess = 1;
constexpr uint exitCancelled = 3;
constexpr uint errorCancelled = 17;
constexpr uint infoBlocked = 9;

// What an update does to a package.
enum class Kind { None, Update, Install, Remove };

struct Change {
    QString name;
    QString version;
    QString summary;
    Kind kind = Kind::None;

    bool operator==(const Change &) const = default;
};

// Of a package identifier, "name;version;architecture;where from".
QString packageName(const QString &id);
// Without the epoch ("1:").
QString packageVersion(const QString &id);

// Whether the info of a package that GetUpdates lists is an update to install
// (its urgency), not one held back or a consequence of another.
bool isUpdate(uint info);
// What a package's info says in a simulated installation.
Kind kindOf(uint info);

// mFruit OS's own first, then by name.
void order(QList<Change> &changes);

// An update of this package is in use only once the computer restarts: the
// kernel, firmware, and what the desktop runs on.
bool wantsRestart(const QString &name);

enum class Phase { Preparing, Waiting, Downloading, Installing };
Phase phaseOf(uint status);

// "84 MB", or "" for nothing.
QString sizeText(qulonglong bytes);

// What went wrong, for the page; details is PackageKit's or apt's text.
QString problemText(uint code, const QString &details);

} // namespace updatelogic
