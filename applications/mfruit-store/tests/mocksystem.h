// For the tests: a stand-in for mfruitos-system on the tests' system bus,
// which only counts how often it was asked to restart the computer.
#pragma once

#include <QDBusConnection>
#include <QDBusContext>
#include <QObject>

class MockSystem : public QObject, protected QDBusContext
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.mfruitos.System1.Power")

public:
    using QObject::QObject;

    bool start()
    {
        QDBusConnection bus = QDBusConnection::connectToBus(qEnvironmentVariable("DBUS_SYSTEM_BUS_ADDRESS"),
                                                            QStringLiteral("mocksystem"));
        return bus.registerObject(QStringLiteral("/org/mfruitos/System1"), this, QDBusConnection::ExportScriptableSlots)
               && bus.registerService(QStringLiteral("org.mfruitos.System1"));
    }

    Q_INVOKABLE int restarts() const { return m_restarts; }
    Q_INVOKABLE void reset(bool refuse = false)
    {
        m_restarts = 0;
        m_refuse = refuse;
    }

public Q_SLOTS:
    Q_SCRIPTABLE void Reboot()
    {
        ++m_restarts;
        if (m_refuse)
            sendErrorReply(QDBusError::AccessDenied, QStringLiteral("not allowed"));
    }

private:
    int m_restarts = 0;
    bool m_refuse = false;
};
