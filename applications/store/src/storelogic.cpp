#include "storelogic.h"

#include "packagelogic.h"

#include <QRegularExpression>

#include <algorithm>

using namespace Qt::StringLiterals;

namespace storelogic {

bool isOurs(const QString &package)
{
    return package.startsWith(u"mfruitos-"_s);
}

bool anyIsOurs(const QStringList &packages)
{
    return std::any_of(packages.cbegin(), packages.cend(), isOurs);
}

namespace {
QString withoutEpoch(QString version)
{
    static const QRegularExpression epoch(u"^[0-9]+:"_s);
    return version.remove(epoch);
}

QString upstream(const QString &version)
{
    // Debian's own part comes after the last "-", and "+dfsg" and the like
    // say what Debian left out.
    static const QRegularExpression repacked(u"[+~.](dfsg|ds|repack)[0-9.]*$"_s);
    QString text = withoutEpoch(version);
    const qsizetype revision = text.lastIndexOf(u'-');
    if (revision > 0)
        text.truncate(revision);
    return text.remove(repacked);
}
} // namespace

QString versionText(const QString &version, const QString &other)
{
    const QString text = upstream(version);
    if (other.isEmpty() || other == version || upstream(other) != text)
        return text;
    return withoutEpoch(version);
}

QString problemText(Action action, const QString &name, uint code, const QString &details)
{
    using packagelogic::Problem;
    const bool removing = action == Action::Remove;
    switch (packagelogic::problemOf(code, details)) {
    case Problem::Interrupted:
        return u"An earlier installation was interrupted. In Terminal, type \u201Csudo dpkg --configure -a\u201D, "
               "then try again."_s;
    case Problem::Offline:
        return u"This computer is not connected to the internet."_s;
    case Problem::Unreachable:
    case Problem::Download:
        return u"%1 could not be downloaded. Check the internet connection, and that the date and time are right."_s
            .arg(name);
    case Problem::Lock:
        return u"Another program is installing software. Try again when it has finished."_s;
    case Problem::Space:
        return u"There is not enough free space for %1."_s.arg(name);
    case Problem::Untrusted:
        return u"%1 is not signed by someone this computer trusts, so it was not installed."_s.arg(name);
    case Problem::NotAllowed:
        return u"You may not install or remove apps here. An administrator can, at this computer\u2019s own screen."_s;
    case Problem::Conflict:
        return removing ? u"%1 cannot be removed: the computer needs it."_s.arg(name)
                        : u"%1 does not fit with what is on this computer at the moment, so nothing was changed."_s
                              .arg(name);
    case Problem::Other:
        break;
    }
    const QString words = packagelogic::firstWords(details);
    if (words.isEmpty())
        return u"The package system stopped with error %1."_s.arg(code);
    return words;
}

} // namespace storelogic
