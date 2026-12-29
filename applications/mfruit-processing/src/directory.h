// What things are called: the installed apps, systemd's words for its units,
// and the people. Activity fills it in from mfruitos-core and systemd as they
// answer; Tally reads it.
#pragma once

#include <QHash>
#include <QString>
#include <QStringList>

struct AppInfo
{
    // The desktop file, such as "org.thonny.Thonny.desktop".
    QString id;
    QString name;
    // A name in the icon theme, or a file.
    QString icon;
    bool terminal = false;
    // What its windows call themselves, when that is not the desktop file's
    // name (StartupWMClass).
    QString windowClass;
};

struct Directory
{
    // By desktop file.
    QHash<QString, AppInfo> apps;
    // systemd's descriptions of the computer's units and of the person's.
    QHash<QString, QString> systemUnits;
    QHash<QString, QString> personalUnits;
    // The person who looks.
    int me = -1;
    // Other people's names, by number.
    QHash<int, QString> people;

    // The first of these that is installed, or null.
    const AppInfo *app(const QStringList &ids) const;
    // An app by the name of a service: rustdesk.service is RustDesk's.
    const AppInfo *appOfService(const QString &unit) const;
    // "You", "System" or a name.
    QString who(int user) const;

    // The names of people from the computer's list (getpwuid): those who can
    // log in, not the accounts of services.
    static QString nameOf(int user);
};
