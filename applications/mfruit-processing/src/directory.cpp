#include "directory.h"

#include <QByteArray>

#include <pwd.h>
#include <unistd.h>

using namespace Qt::StringLiterals;

namespace {
// Debian's numbers for people; below are the accounts of services, above what
// systemd makes up for them.
bool isPerson(int user)
{
    return user >= 1000 && user < 60000;
}
} // namespace

const AppInfo *Directory::app(const QStringList &ids) const
{
    for (const QString &id : ids) {
        const auto found = apps.constFind(id);
        if (found != apps.constEnd())
            return &found.value();
    }
    return nullptr;
}

const AppInfo *Directory::appOfService(const QString &unit) const
{
    return unit.endsWith(".service"_L1) ? app({unit.chopped(8) + u".desktop"_s}) : nullptr;
}

QString Directory::who(int user) const
{
    if (!isPerson(user))
        return u"System"_s;
    if (user == me)
        return u"You"_s;
    const QString name = people.value(user);
    return name.isEmpty() ? u"Person %1"_s.arg(user) : name;
}

QString Directory::nameOf(int user)
{
    if (!isPerson(user))
        return {};
    passwd entry{};
    passwd *found = nullptr;
    QByteArray buffer(16384, '\0');
    if (getpwuid_r(uid_t(user), &entry, buffer.data(), size_t(buffer.size()), &found) != 0 || found == nullptr)
        return {};
    // "Anna Smith,room,phone": the name is the first part.
    const QString full = QString::fromUtf8(found->pw_gecos).section(u',', 0, 0).trimmed();
    return full.isEmpty() ? QString::fromUtf8(found->pw_name) : full;
}
