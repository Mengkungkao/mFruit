// For the tests: stand-ins for mfruitos-system's People and for
// AccountsService on MockBus' private bus, in this process, with a folder for
// the pictures and a passwd of the test's own. It has a connection of its own.
#pragma once

#include "account.h"

#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusVirtualObject>
#include <QHash>
#include <QTemporaryDir>

class MockPeople : public QDBusVirtualObject
{
    Q_OBJECT

public:
    explicit MockPeople(QObject *parent = nullptr);

    QString introspect(const QString &path) const override;
    bool handleMessage(const QDBusMessage &message, const QDBusConnection &connection) override;

    Q_INVOKABLE bool start();
    // Ann, who is logged in and whose password is "apple pie", Bob, a standard
    // user, and Cleo, an administrator; nothing was called and nothing fails.
    Q_INVOKABLE void reset();
    // From now on this method fails so: "Cancelled", "AccessDenied", or with
    // anything else the message.
    Q_INVOKABLE void fail(const QString &method, const QString &how) { m_failures.insert(method, how); }
    // "Add dora Dora secret1 false", in the order they came.
    Q_INVOKABLE QStringList calls() const { return m_calls; }
    Q_INVOKABLE QString password() const;
    // A picture to choose, wide and red in the middle.
    Q_INVOKABLE QString picture();

private:
    struct Somebody {
        uint uid;
        QString login;
        QString name;
        bool administrator;
        bool loggedIn;
    };

    bool answer(const QDBusMessage &message);

    QDBusConnection m_bus;
    QTemporaryDir m_folder;
    QList<Somebody> m_people;
    QHash<QString, QString> m_failures;
    QStringList m_calls;
};
