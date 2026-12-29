// For the tests: stand-ins for systemd, on either bus, for mfruitos-core and
// for the compositor's windows. They note what they are asked to do.
#pragma once

#include "appwindows.h"
#include "systemdunits.h"

#include <QDBusConnection>
#include <QDBusContext>
#include <QDBusMetaType>
#include <QObject>
#include <QVariantMap>

class MockSystemd : public QObject, protected QDBusContext
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.freedesktop.systemd1.Manager")

public:
    using QObject::QObject;

    // name tells the two apart in this program.
    bool start(const QString &address, const QString &name)
    {
        qDBusRegisterMetaType<SystemdUnit>();
        qDBusRegisterMetaType<QList<SystemdUnit>>();
        QDBusConnection bus = QDBusConnection::connectToBus(address, name);
        return bus.registerObject(QStringLiteral("/org/freedesktop/systemd1"), this,
                                  QDBusConnection::ExportScriptableSlots)
               && bus.registerService(QStringLiteral("org.freedesktop.systemd1"));
    }
    Q_INVOKABLE void reset()
    {
        m_units.clear();
        m_killed.clear();
        m_refusal.clear();
        m_asked = 0;
    }
    Q_INVOKABLE void setUnit(const QString &name, const QString &description) { m_units.insert(name, description); }
    // What it answers instead of ending a unit.
    Q_INVOKABLE void refuse(const QString &why) { m_refusal = why; }
    // "<unit> <who> <signal>".
    Q_INVOKABLE QStringList killed() const { return m_killed; }
    int asked() const { return m_asked; }

public Q_SLOTS:
    Q_SCRIPTABLE QList<SystemdUnit> ListUnitsByPatterns(const QStringList &states, const QStringList &patterns)
    {
        Q_UNUSED(states)
        Q_UNUSED(patterns)
        ++m_asked;
        QList<SystemdUnit> list;
        for (auto it = m_units.cbegin(); it != m_units.cend(); ++it) {
            SystemdUnit unit;
            unit.name = it.key();
            unit.description = it.value();
            unit.path = unit.jobPath = QDBusObjectPath(QStringLiteral("/"));
            list << unit;
        }
        return list;
    }
    Q_SCRIPTABLE void KillUnit(const QString &name, const QString &whom, int signal)
    {
        m_killed << QStringLiteral("%1 %2 %3").arg(name, whom).arg(signal);
        if (!m_refusal.isEmpty())
            sendErrorReply(QDBusError::AccessDenied, m_refusal);
    }

private:
    QMap<QString, QString> m_units;
    QStringList m_killed;
    QString m_refusal;
    int m_asked = 0;
};

class MockCore : public QObject, protected QDBusContext
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.mfruitos.Core1.Apps")

public:
    using QObject::QObject;

    bool start(const QString &address)
    {
        qDBusRegisterMetaType<QList<QVariantMap>>();
        m_bus = QDBusConnection::connectToBus(address, QStringLiteral("mockcore"));
        return m_bus.registerObject(QStringLiteral("/org/mfruitos/Core1"), this,
                                    QDBusConnection::ExportScriptableSlots | QDBusConnection::ExportScriptableSignals)
               && m_bus.registerService(QStringLiteral("org.mfruitos.Core1"));
    }
    Q_INVOKABLE void reset()
    {
        m_apps.clear();
        m_hidden.clear();
        m_asked.clear();
    }
    Q_INVOKABLE void addApp(const QString &id, const QString &name, const QString &icon = {}, bool terminal = false,
                            bool hidden = false)
    {
        const QVariantMap app{{QStringLiteral("id"), id},     {QStringLiteral("name"), name},
                              {QStringLiteral("icon"), icon}, {QStringLiteral("terminal"), terminal},
                              {QStringLiteral("noDisplay"), hidden}};
        (hidden ? m_hidden : m_apps).insert(id, app);
    }
    void announce() { Q_EMIT AppsChanged(); }
    QStringList asked() const { return m_asked; }

public Q_SLOTS:
    Q_SCRIPTABLE QList<QVariantMap> List()
    {
        m_asked << QStringLiteral("List");
        return m_apps.values();
    }
    Q_SCRIPTABLE QVariantMap Get(const QString &id)
    {
        m_asked << id;
        if (!m_apps.contains(id) && !m_hidden.contains(id))
            sendErrorReply(QStringLiteral("org.mfruitos.Core1.Error.NoSuchApp"), id);
        return m_apps.value(id, m_hidden.value(id));
    }

Q_SIGNALS:
    Q_SCRIPTABLE void AppsChanged();

private:
    QDBusConnection m_bus = QDBusConnection(QString());
    QMap<QString, QVariantMap> m_apps;
    QMap<QString, QVariantMap> m_hidden;
    QStringList m_asked;
};

class FakeWindows : public AppWindows
{
    Q_OBJECT

public:
    using AppWindows::AppWindows;

    QList<OpenWindow> windows() const override { return m_windows; }
    void close(int id) override { m_closed << id; }

    Q_INVOKABLE void reset()
    {
        m_windows.clear();
        m_closed.clear();
        Q_EMIT changed();
    }
    Q_INVOKABLE void add(int id, const QString &appId, const QString &title = {}, bool minimised = false)
    {
        m_windows.removeIf([id](const OpenWindow &w) { return w.id == id; });
        m_windows << OpenWindow{id, appId, title, minimised};
        Q_EMIT changed();
    }
    Q_INVOKABLE QList<int> closed() const { return m_closed; }

private:
    QList<OpenWindow> m_windows;
    QList<int> m_closed;
};
