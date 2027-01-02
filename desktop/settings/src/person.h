// Who is logged in, as the login screen and the lock screen name them.
//
//     Label { text: Person.realName }
#pragma once

#include "account.h"

#include <QObject>
#include <QtQml/qqmlregistration.h>

class Person : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON
    Q_PROPERTY(QString realName READ realName CONSTANT)
    Q_PROPERTY(QString initials READ initials CONSTANT)

public:
    using QObject::QObject;

    QString realName() const { return m_account.realName; }
    QString initials() const { return m_account.initials; }

private:
    const Account m_account = Account::me();
};
