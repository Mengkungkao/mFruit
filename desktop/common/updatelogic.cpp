#include "updatelogic.h"

#include <QRegularExpression>

#include <algorithm>
#include <tuple>

using namespace Qt::StringLiterals;

namespace updatelogic {

bool isUpdate(uint info)
{
    // Low, enhancement, normal, bug fix, important, security and critical;
    // unknown and available, for one that does not say.
    return (info >= 3 && info <= 8) || info == 26 || info == 0 || info == 2;
}

void order(QList<Change> &changes)
{
    const auto key = [](const Change &change) {
        return std::make_tuple(!change.name.startsWith(u"mfruitos-"_s), change.name.toLower());
    };
    std::sort(changes.begin(), changes.end(),
              [&key](const Change &a, const Change &b) { return key(a) < key(b); });
}

bool wantsRestart(const QString &name)
{
    static const QRegularExpression names(
        u"^(linux-image-.*|raspi-firmware|firmware-.*|.*-firmware|rpi-eeprom"
        "|systemd|libsystemd0|udev|libc6|dbus|dbus-broker"
        "|labwc|libwlroots-.*|greetd"
        "|mfruitos-(shell|session|greeter|settings|core|system|theme|desktop-theme|boot-config))$"_s);
    return names.match(name).hasMatch();
}

QString problemText(uint code, const QString &details)
{
    using packagelogic::Problem;
    switch (packagelogic::problemOf(code, details)) {
    case Problem::Interrupted:
        return u"An earlier installation was interrupted. In Terminal, type \u201Csudo dpkg --configure -a\u201D, "
               "then check again."_s;
    case Problem::Offline:
        return u"This computer is not connected to the internet."_s;
    case Problem::Unreachable:
        return u"Some of the places updates come from could not be reached. Check the internet connection, and that "
               "the date and time are right."_s;
    case Problem::Download:
        return u"The updates could not be downloaded. Check the internet connection, then check again."_s;
    case Problem::Lock:
        return u"Another program is installing software. Try again when it has finished."_s;
    case Problem::Space:
        return u"There is not enough free space for the updates."_s;
    case Problem::Untrusted:
        return u"Some of the updates are not signed by someone this computer trusts, so nothing was installed."_s;
    case Problem::NotAllowed:
        return u"You may not install updates here. The person at this computer\u2019s own screen can."_s;
    case Problem::Conflict:
        return u"The updates do not fit together at the moment, so nothing was installed. Try again in a day or "
               "two."_s;
    case Problem::Other:
        break;
    }
    const QString words = packagelogic::firstWords(details);
    if (words.isEmpty())
        return u"The package system stopped with error %1."_s.arg(code);
    return words;
}

} // namespace updatelogic
