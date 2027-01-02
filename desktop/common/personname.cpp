#include "personname.h"

#include <QRegularExpression>
#include <QStringList>

QString PersonName::realName(const QString &name, const QString &gecos)
{
    const QString first = gecos.section(QLatin1Char(','), 0, 0).trimmed();
    // cloud-init's own words for everybody whose name it was not told
    // (default_user in Raspberry Pi OS's /etc/cloud/cloud.cfg).
    return first.isEmpty() || first == QLatin1String("Raspberry Pi OS") ? name : first;
}

QString PersonName::initials(const QString &realName)
{
    const QStringList words = realName.split(QRegularExpression(QStringLiteral("\\s+")), Qt::SkipEmptyParts);
    QString initials;
    for (const QString &word : words) {
        if (initials.size() == 2)
            break;
        initials.append(word.at(0).toUpper());
    }
    return initials.isEmpty() ? QStringLiteral("?") : initials;
}
