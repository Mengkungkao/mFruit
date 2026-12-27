#include "packagelogic.h"

#include <QLocale>
#include <QRegularExpression>
#include <QStringList>

#include <algorithm>

using namespace Qt::StringLiterals;

namespace packagelogic {

QString packageName(const QString &id)
{
    return id.section(u';', 0, 0);
}

QString packageVersion(const QString &id)
{
    static const QRegularExpression epoch(u"^[0-9]+:"_s);
    return id.section(u';', 1, 1).remove(epoch);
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
    case statusWaitingForLock:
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

bool lockHeld(const QString &details)
{
    // "Could not get lock /var/lib/dpkg/lock-frontend. It is held by process
    // 3121 (apt)", or "- open (11: Resource temporarily unavailable)" when apt
    // cannot tell whose it is. The words are translated; the lock's file, the
    // process and the error's number (EAGAIN) are not. Another error's number,
    // such as "(13: Permission denied)", is no process: a colon follows it.
    static const QRegularExpression held(uR"(/lock(-frontend)?\b[^\n]*(\(11: |\b\d+\b(?!:)))"_s);
    return held.match(details).hasMatch() || details.contains(u"Unable to lock package database"_s);
}

Problem problemOf(uint code, const QString &details)
{
    // dpkg says so whatever was asked of it, until it is told to finish.
    if (details.contains(u"dpkg --configure -a"_s))
        return Problem::Interrupted;
    if (lockHeld(details))
        return Problem::Lock;
    switch (code) {
    case 2:
        return Problem::Offline;
    case 64: // cannot fetch the sources
    case 37: // a source is not available
        return Problem::Unreachable;
    case 10: // a download failed
    case 43: // no more mirrors
        return Problem::Download;
    case 26:
        return Problem::Lock;
    case 46:
        return Problem::Space;
    case 5:
    case 30:
    case 31:
    case 50:
    case 51:
        return Problem::Untrusted;
    case errorNotAuthorized:
        return Problem::NotAllowed;
    case 13: // dependencies
    case 20: // it would remove a part of the system
        return Problem::Conflict;
    default:
        return Problem::Other;
    }
}

QString firstWords(const QString &details)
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

} // namespace packagelogic
