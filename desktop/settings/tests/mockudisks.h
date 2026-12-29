// For the tests: a stand-in for UDisks on MockBus' private bus, in this
// process, with drives and the volumes on them; and one for mfruitos-core,
// which opens apps. It has a connection of its own: MockBluez answers for
// every path of the one it is given.
#pragma once

#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusVirtualObject>
#include <QHash>
#include <QMap>
#include <QStringList>
#include <QVariantMap>

using DiskInterfaceMap = QMap<QString, QVariantMap>;

class MockUDisks : public QDBusVirtualObject
{
    Q_OBJECT

public:
    // Once MockBus has started.
    explicit MockUDisks(QObject *parent = nullptr);

    QString introspect(const QString &path) const override;
    bool handleMessage(const QDBusMessage &message, const QDBusConnection &connection) override;

    Q_INVOKABLE bool start();
    // The computer's own card, no other drives, no calls and nothing fails.
    Q_INVOKABLE void reset();

    // A drive; more has properties besides its name and that it is on USB.
    Q_INVOKABLE QString addDrive(const QString &model, const QVariantMap &more = {});
    // A volume of a drive's, open in mount if that is not "".
    Q_INVOKABLE QString addVolume(const QString &drive, const QString &label, double size,
                                  const QString &mount = {});
    // Pulled out.
    Q_INVOKABLE void removeDrive(const QString &path);
    // From now on a method answers with an error, "DeviceBusy", or nothing
    // until letGo().
    Q_INVOKABLE void fail(const QString &method, const QString &error) { m_failures.insert(method, error); }
    Q_INVOKABLE void hold(const QString &method) { m_holds.insert(method); }
    Q_INVOKABLE void letGo();
    // "Unmount sda1", "PowerOff stick", "Launch vlc.desktop file:///..." in
    // the order they came.
    Q_INVOKABLE QStringList calls() const { return m_calls; }

private:
    bool answer(const QDBusMessage &message);
    void send(const QString &path, const QString &interface, const QString &name, const QVariantList &arguments);

    QDBusConnection m_bus;
    QMap<QString, DiskInterfaceMap> m_objects;
    QHash<QString, QString> m_failures;
    QSet<QString> m_holds;
    QList<QDBusMessage> m_held;
    QStringList m_calls;
    int m_next = 0;
};
