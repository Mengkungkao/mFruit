// For the tests: a stand-in for mfruitos-core on the session bus, which only
// notes what it was asked to start.
#pragma once

#include <QDBusConnection>
#include <QDBusContext>
#include <QObject>
#include <QStringList>

class MockCore : public QObject, protected QDBusContext
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.mfruitos.Core1.Apps")

public:
    using QObject::QObject;

    bool start()
    {
        QDBusConnection bus = QDBusConnection::connectToBus(qEnvironmentVariable("DBUS_SESSION_BUS_ADDRESS"),
                                                            QStringLiteral("mockcore"));
        return bus.registerObject(QStringLiteral("/org/mfruitos/Core1"), this,
                                  QDBusConnection::ExportScriptableSlots)
               && bus.registerService(QStringLiteral("org.mfruitos.Core1"));
    }

    // The desktop files it was asked to start, and whether it does.
    Q_INVOKABLE QStringList launched() const { return m_launched; }
    Q_INVOKABLE void reset(bool refuse = false)
    {
        m_launched.clear();
        m_refuse = refuse;
    }

public Q_SLOTS:
    Q_SCRIPTABLE uint Launch(const QString &id)
    {
        m_launched << id;
        if (m_refuse)
            sendErrorReply(QStringLiteral("org.mfruitos.Core1.Error.NoSuchApp"), QStringLiteral("no such app"));
        return 42;
    }

private:
    QStringList m_launched;
    bool m_refuse = false;
};
