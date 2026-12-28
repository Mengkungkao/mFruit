// What PackageKit's numbers and package names mean (pk-enum.h of PackageKit
// 1.3), for Settings' Software Update and mFruit Store. No D-Bus here.
#pragma once

#include <QString>

namespace packagelogic {

// Roles, filters, transaction flags, exits, infos and errors.
constexpr uint roleGetUpdates = 9;
constexpr uint roleInstallPackages = 11;
constexpr uint roleRefreshCache = 13;
constexpr uint roleRemovePackages = 14;
constexpr uint roleResolve = 17;
constexpr uint roleUpdatePackages = 22;
constexpr qulonglong filterNone = 1u << 1;
constexpr qulonglong filterInstalled = 1u << 2;
// Of this computer's own architecture, or of none.
constexpr qulonglong filterArchitecture = 1u << 18;
constexpr qulonglong flagOnlyTrusted = 1u << 1;
constexpr qulonglong flagSimulate = 1u << 2;
constexpr uint exitSuccess = 1;
constexpr uint exitFailed = 2;
constexpr uint exitCancelled = 3;
constexpr uint infoInstalled = 1;
constexpr uint infoAvailable = 2;
constexpr uint infoBlocked = 9;
constexpr uint statusWait = 1;
constexpr uint statusSetup = 2;
constexpr uint statusFinished = 18;
constexpr uint statusCancelling = 19;
constexpr uint statusLoadingCache = 27;
constexpr uint statusWaitingForLock = 30;
constexpr uint statusWaitingForAuthentication = 31;
constexpr uint errorInternal = 4;
constexpr uint errorPackageNotFound = 8;
constexpr uint errorNeededBySystem = 20;
constexpr uint errorCancelled = 17;
constexpr uint errorNotAuthorized = 48;

// What a transaction does to a package.
enum class Kind { None, Update, Install, Remove };

// Of a package identifier, "name;version;architecture;where from".
QString packageName(const QString &id);
// Without the epoch ("1:").
QString packageVersion(const QString &id);

// What a package's info says in a simulated transaction.
Kind kindOf(uint info);

enum class Phase { Preparing, Waiting, Downloading, Installing }; // or removing
Phase phaseOf(uint status);

// "84 MB", or "" for nothing.
QString sizeText(qulonglong bytes);

// Whether what apt says is that another program has its lock now. PackageKit
// has one error for that and for everything else that keeps it from opening
// apt's cache, such as an interrupted dpkg, which waiting does not repair.
bool lockHeld(const QString &details);

// What went wrong, in kinds that a program has words of its own for.
enum class Problem {
    Offline,     // no network
    Unreachable, // the archives, or one of them
    Download,    // of a package
    Lock,        // another program has it
    Space,       // no room on the card
    Untrusted,   // the signatures
    NotAllowed,  // polkit says no
    Conflict,    // the packages do not fit together
    Interrupted, // an earlier installation, which dpkg has to finish
    Other,       // see firstWords
};
Problem problemOf(uint code, const QString &details);

// The first line of apt's or dpkg's text that says what is wrong; "" when
// there is no text.
QString firstWords(const QString &details);

} // namespace packagelogic
