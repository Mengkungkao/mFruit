#include "updatelogic.h"

#include <QLocale>
#include <QRegularExpression>
#include <QStringList>

#include <algorithm>
#include <tuple>

using namespace Qt::StringLiterals;

namespace updatelogic {

QString packageName(const QString &id)
{
    return id.section(u';', 0, 0);
}

QString packageVersion(const QString &id)
{
    static const QRegularExpression epoch(u"^[0-9]+:"_s);
    return id.section(u';', 1, 1).remove(epoch);
}

bool isUpdate(uint info)
{
    // Low, enhancement, normal, bug fix, important, security and critical;
    // unknown and available, for one that does not say.
    return (info >= 3 && info <= 8) || info == 26 || info == 0 || info == 2;
}

Kind kindOf(uint info)
{
    switch (info) {
    case 11: // updating
    case 20: // downgrading
        return Kind::Update;
    case 12: // installing
        return Kind::Install;
    case 13: // removing
    case 15: // obsoleting
        return Kind::Remove;
    default:
        return Kind::None;
    }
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

Phase phaseOf(uint status)
{
    switch (status) {
    case 8: // download
        return Phase::Downloading;
    case 2: // set-up
    case 6: // remove
    case 9: // install
    case 10: // update
    case 11: // clean-up
    case 16: // commit
        return Phase::Installing;
    case 30: // waiting for the lock
        return Phase::Waiting;
    default:
        return Phase::Preparing;
    }
}

QString sizeText(qulonglong bytes)
{
    if (bytes == 0)
        return {};
    const double size = double(bytes);
    if (size < 999'500)
        return u"%1 KB"_s.arg(std::max(1, qRound(size / 1e3)));
    if (size < 999.5e6)
        return u"%1 MB"_s.arg(qRound(size / 1e6));
    return u"%1 GB"_s.arg(QLocale().toString(size / 1e9, 'f', 1));
}

// The first line of apt's or dpkg's text that says what is wrong.
static QString firstWords(const QString &details)
{
    const QStringList lines = details.split(u'\n', Qt::SkipEmptyParts);
    QString words;
    for (const QString &line : lines) {
        if (line.trimmed().startsWith(u"E:"_s)) {
            words = line.trimmed().mid(2).trimmed();
            break;
        }
    }
    if (words.isEmpty() && !lines.isEmpty())
        words = lines.constFirst().trimmed();
    constexpr int most = 280;
    return words.size() > most ? words.left(most) + u'\u2026' : words;
}

QString problemText(uint code, const QString &details)
{
    // dpkg says so whatever was asked of it, until it is told to finish.
    if (details.contains(u"dpkg --configure -a"_s))
        return u"An earlier installation was interrupted. In Terminal, type \u201Csudo dpkg --configure -a\u201D, "
               "then check again."_s;
    switch (code) {
    case 2: // no network
        return u"This computer is not connected to the internet."_s;
    case 64: // cannot fetch the sources
    case 37: // a source is not available
        return u"Some of the places updates come from could not be reached. Check the internet connection, and that "
               "the date and time are right."_s;
    case 10: // a download failed
    case 43: // no more mirrors
        return u"The updates could not be downloaded. Check the internet connection, then check again."_s;
    case 26: // the lock
        return u"Another program is installing software. Try again when it has finished."_s;
    case 46: // no space
        return u"There is not enough free space for the updates."_s;
    case 5: // the signatures
    case 30:
    case 31:
    case 50:
    case 51:
        return u"Some of the updates are not signed by someone this computer trusts, so nothing was installed."_s;
    case 48: // polkit
        return u"You may not install updates here. The person at this computer\u2019s own screen can."_s;
    case 13: // dependencies
    case 20: // it would remove a part of the system
        return u"The updates do not fit together at the moment, so nothing was installed. Try again in a day or "
               "two."_s;
    default:
        break;
    }
    const QString words = firstWords(details);
    if (words.isEmpty())
        return u"The package system stopped with error %1."_s.arg(code);
    return words;
}

} // namespace updatelogic
