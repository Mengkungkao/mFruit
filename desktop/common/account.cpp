#include "account.h"

#include "personname.h"

#include <QLoggingCategory>
#include <QProcess>

#include <pwd.h>
#include <unistd.h>

using namespace Qt::StringLiterals;

Q_LOGGING_CATEGORY(lcAccount, "mfruit.account", QtInfoMsg)

Account Account::from(const QString &name, const QString &gecos)
{
    const QString realName = PersonName::realName(name, gecos);
    return {name, realName, PersonName::initials(realName)};
}

Account Account::me()
{
    const passwd *entry = getpwuid(getuid());
    if (!entry)
        return {};
    return from(QString::fromLocal8Bit(entry->pw_name), QString::fromLocal8Bit(entry->pw_gecos));
}

Account::Password Account::passwordFrom(const QByteArray &said, const QString &name)
{
    // "alice P 2026-12-30 0 99999 7 -1": P for a password, NP for none, L for
    // a locked one.
    const QList<QByteArray> words = said.simplified().split(' ');
    if (words.size() < 2 || words.at(0) != name.toLocal8Bit())
        return Unknown;
    if (words.at(1) == "P")
        return Usable;
    return words.at(1) == "NP" || words.at(1) == "L" ? None : Unknown;
}

Account::Password Account::password(const QString &program) const
{
    QProcess passwd;
    QProcessEnvironment environment = QProcessEnvironment::systemEnvironment();
    environment.insert(u"LC_ALL"_s, u"C"_s);
    passwd.setProcessEnvironment(environment);
    passwd.start(program, {u"-S"_s, name}, QIODevice::ReadOnly);
    if (!passwd.waitForFinished(5000) || passwd.exitStatus() != QProcess::NormalExit || passwd.exitCode() != 0) {
        qCWarning(lcAccount) << "account: passwd does not say whether there is a password -" << passwd.errorString()
                          << passwd.readAllStandardError().trimmed();
        return Unknown;
    }
    return passwordFrom(passwd.readAllStandardOutput(), name);
}
