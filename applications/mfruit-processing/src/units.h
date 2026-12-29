// Whose a process is, and which app or service it belongs to, from its
// control group. systemd keeps each service, app and login in a group of its
// own (a unit), with every process that it starts:
//
//   /system.slice/ssh.service                                    a service
//   /user.slice/user-1000.slice/session-3.scope                  a login
//   /user.slice/user-1000.slice/user@1000.service/
//       app.slice/app-mfruit-vlc-1f2e.scope                      an app
#pragma once

#include <QString>
#include <QStringList>

namespace Units {

struct Unit
{
    // "ssh.service", or empty when the process is in none.
    QString name;
    // The group up to the unit, without the groups it made in itself.
    QString group;
    // The number of the person it belongs to; -1 for the computer's own.
    int user = -1;
    // Run by the person's own systemd (user@1000.service), which the person
    // can ask to end it.
    bool personal = false;
};

Unit unitOf(const QString &group);

// The desktop files an app's unit can stand for, most likely first, by
// systemd's convention for apps, as mfruitos-core reads it (platform/core/src/
// units.h): app-<launcher>-<ID>-<random>.scope and
// app-<launcher>-<ID>@<random>.service; and those that D-Bus starts,
// dbus-<name>-<ID>@<number>.service. None for any other unit.
QStringList appIds(const QString &unit);

} // namespace Units
