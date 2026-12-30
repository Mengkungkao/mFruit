// A unit in the answer of systemd's ListUnitsByPatterns, a(ssssssouso).
#pragma once

#include <QDBusArgument>
#include <QDBusObjectPath>
#include <QList>
#include <QMetaType>
#include <QString>

struct SystemdUnit
{
    QString name;
    QString description;
    QString loadState;
    QString activeState;
    QString subState;
    QString following;
    QDBusObjectPath path;
    uint job = 0;
    QString jobType;
    QDBusObjectPath jobPath;
};
Q_DECLARE_METATYPE(SystemdUnit)

inline QDBusArgument &operator<<(QDBusArgument &out, const SystemdUnit &u)
{
    out.beginStructure();
    out << u.name << u.description << u.loadState << u.activeState << u.subState << u.following << u.path << u.job
        << u.jobType << u.jobPath;
    out.endStructure();
    return out;
}

inline const QDBusArgument &operator>>(const QDBusArgument &in, SystemdUnit &u)
{
    in.beginStructure();
    in >> u.name >> u.description >> u.loadState >> u.activeState >> u.subState >> u.following >> u.path >> u.job
        >> u.jobType >> u.jobPath;
    in.endStructure();
    return in;
}
