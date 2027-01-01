// The person who is logged in: whom the lock screen names, and whether they
// have a password to unlock it with, which the shell and Settings ask too.
#pragma once

#include <QByteArray>
#include <QString>

struct Account {
    // None: there is none, or it is locked, and nobody could unlock with it.
    enum Password { Usable, None, Unknown };

    QString name;
    QString realName;
    QString initials;

    static Account from(const QString &name, const QString &gecos);
    // Who runs this program, by the user ID and not by what the environment
    // says; without a name when the computer does not know them.
    static Account me();

    // What passwd(1) says of the person themselves, which anyone may ask.
    Password password(const QString &program = QStringLiteral("/usr/bin/passwd")) const;
    static Password passwordFrom(const QByteArray &said, const QString &name);
};
