// For the tests: a stand-in for BlueZ on MockBus' private bus, in this
// process: adapters, devices and their batteries, the search for devices,
// and pairing, which asks the agent registered with it as BlueZ would and
// stays open until the agent answers or the test ends it. (python-dbusmock's
// BlueZ cannot hold a pairing open, nor call an agent.)
#pragma once

#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusVirtualObject>
#include <QHash>
#include <QMap>
#include <QStringList>
#include <QVariantMap>

using BluezInterfaces = QMap<QString, QVariantMap>;

class MockBluez : public QDBusVirtualObject
{
    Q_OBJECT

public:
    explicit MockBluez(const QDBusConnection &bus, QObject *parent = nullptr);

    QString introspect(const QString &path) const override;
    bool handleMessage(const QDBusMessage &message, const QDBusConnection &connection) override;

    // BlueZ on the bus, or gone from it.
    Q_INVOKABLE bool start();
    Q_INVOKABLE void stop();
    // No adapters, devices or calls, and nothing that fails.
    Q_INVOKABLE void reset();

    Q_INVOKABLE QString addAdapter(const QString &name = QStringLiteral("hci0"), bool powered = true);
    Q_INVOKABLE void setAdapter(const QString &path, const QString &property, const QVariant &value);
    Q_INVOKABLE QVariant adapterProperty(const QString &path, const QString &property) const;
    // A device of an adapter's; more has properties besides its name.
    Q_INVOKABLE QString addDevice(const QString &adapter, const QString &name, const QVariantMap &more = {});
    Q_INVOKABLE void removeDevice(const QString &path);
    Q_INVOKABLE void setDevice(const QString &path, const QString &property, const QVariant &value);
    Q_INVOKABLE QVariant deviceProperty(const QString &path, const QString &property) const;
    Q_INVOKABLE bool hasDevice(const QString &path) const;
    // Its battery, 0 to 100; -1 takes it away.
    Q_INVOKABLE void setBattery(const QString &path, int percentage);
    // Its sound goes over Bluetooth, as a connected speaker's, or no longer.
    Q_INVOKABLE void setSound(const QString &path, bool on);

    // What Pair does from now on: "works" (nothing to ask), "authorize",
    // "type" (a passkey to type on the device), "type-pin" (a PIN to type on
    // it), "compare", "pin", "number", or "hold" (nothing until
    // finishPairing or failPairing).
    Q_INVOKABLE void setPairing(const QString &kind) { m_kind = kind; }
    // The passkey again, with so many of its keys typed on the device.
    Q_INVOKABLE void typed(int keys);
    Q_INVOKABLE void finishPairing();
    Q_INVOKABLE void failPairing(const QString &error, const QString &message = {});
    // BlueZ gives up its question to the agent.
    Q_INVOKABLE void cancelQuestion();
    // What the agent last answered: "yes", the PIN, or the error's name.
    Q_INVOKABLE QString answer() const { return m_answer; }
    // The next calls of a method fail so ("" error: they work again).
    Q_INVOKABLE void fail(const QString &method, const QString &error, const QString &message = {});
    // A method's next call is not answered until release().
    Q_INVOKABLE void holdCall(const QString &method) { m_held = method; }
    Q_INVOKABLE void release();

    // Every call that changes something: "Pair /org/bluez/hci0/dev_1".
    Q_INVOKABLE QStringList calls() const { return m_calls; }
    Q_INVOKABLE void clearCalls() { m_calls.clear(); }
    // An agent is registered.
    Q_INVOKABLE bool hasAgent() const { return !m_agentPath.isEmpty(); }
    // Asks the agent as BlueZ, about a device; answer() has what it said.
    Q_INVOKABLE void ask(const QString &method, const QVariantList &arguments);
    QString agentService() const { return m_agentService; }
    QString agentPath() const { return m_agentPath; }

private:
    void act(const QDBusMessage &message);
    void pair(const QDBusMessage &message);
    void propertiesChanged(const QString &path, const QString &interface, const QVariantMap &changed);
    void interfacesAdded(const QString &path, const BluezInterfaces &interfaces);
    void interfacesRemoved(const QString &path, const QStringList &interfaces);
    void callAgent(const QString &method, const QVariantList &arguments, bool finishes);

    QDBusConnection m_bus;
    QMap<QString, QVariantMap> m_adapters;
    QMap<QString, QVariantMap> m_devices;
    QMap<QString, int> m_batteries;
    // The devices with sound, by path.
    QStringList m_sounds;
    QHash<QString, QPair<QString, QString>> m_failures;
    QStringList m_calls;
    QString m_kind;
    QString m_answer;
    QString m_agentService;
    QString m_agentPath;
    QDBusMessage m_pair;
    QString m_pairing;
    QString m_held;
    QList<QDBusMessage> m_heldCalls;
    int m_next = 1;
};
