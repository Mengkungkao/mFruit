// Who is logged in, as the login screen and the lock screen show them.
//
//     Label { text: Person.realName }
//
// refresh() looks again, after the page about them changed something.
#pragma once

#include "account.h"
#include "personpicture.h"

#include <QObject>
#include <QUrl>
#include <QtQml/qqmlregistration.h>

#include <functional>

class Person : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON
    Q_PROPERTY(QString name READ name NOTIFY changed)
    Q_PROPERTY(QString realName READ realName NOTIFY changed)
    Q_PROPERTY(QString initials READ initials NOTIFY changed)
    Q_PROPERTY(QUrl picture READ picture NOTIFY changed)

public:
    explicit Person(QObject *parent = nullptr) : QObject(parent) { refresh(); }

    QString name() const { return m_account.name; }
    QString realName() const { return m_account.realName; }
    QString initials() const { return m_account.initials; }
    QUrl picture() const { return m_picture; }

    Q_INVOKABLE void refresh()
    {
        m_account = ask();
        m_picture = PersonPicture::of(m_account.name);
        Q_EMIT changed();
    }

    // The tests have their own.
    static inline std::function<Account()> ask = &Account::me;

Q_SIGNALS:
    void changed();

private:
    Account m_account;
    QUrl m_picture;
};
