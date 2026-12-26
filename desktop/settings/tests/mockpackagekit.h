// For the tests: a stand-in for PackageKit on MockBus' private bus, in this
// process, which installs nothing: transactions that get the lists, list the
// updates a test gives it, simulate installing them, and install them, at
// once or step by step as the test says.
#pragma once

#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusVirtualObject>
#include <QHash>
#include <QMap>
#include <QStringList>
#include <QTemporaryDir>
#include <QVariantMap>

class MockPackageKit : public QDBusVirtualObject
{
    Q_OBJECT

public:
    // On a connection of its own: BlueZ's stand-in has MockBus' to itself.
    explicit MockPackageKit(QObject *parent = nullptr);

    // The files SoftwareUpdates reads, in a folder of the tests' own. Call
    // it before anything makes one, with or without the stand-in.
    static void isolate();
    // The system says a restart is needed, or not; the daily check's count,
    // or none (-1); and Settings' own note removed.
    Q_INVOKABLE static void setFiles(bool rebootRequired, int count);

    QString introspect(const QString &path) const override;
    bool handleMessage(const QDBusMessage &message, const QDBusConnection &connection) override;

    Q_INVOKABLE bool start();
    Q_INVOKABLE void stop();
    // No updates, no calls, nothing that fails or waits.
    Q_INVOKABLE void reset();

    // An update there is: its new version, what it is, and PackageKit's info
    // (5 normal, 8 security, 9 held back).
    Q_INVOKABLE void addUpdate(const QString &name, const QString &version, const QString &summary, uint info = 5);
    // What installing them does besides: "install" or "remove" another.
    Q_INVOKABLE void addConsequence(const QString &what, const QString &name, const QString &version = {});
    Q_INVOKABLE void setDownloadSize(double bytes) { m_downloadSize = qulonglong(bytes); }

    // What a method does from now on: fails so, or (code 0) works again.
    // simulate stands for UpdatePackages when it only simulates.
    Q_INVOKABLE void fail(const QString &method, uint code, const QString &details = {});
    // The next transaction of a method waits for the calls below.
    Q_INVOKABLE void hold(const QString &method) { m_held << method; }
    Q_INVOKABLE bool holding() const { return !m_holding.isEmpty(); }
    // The one that waits: what it is doing (PackageKit's status and percent),
    // and on which package.
    Q_INVOKABLE void step(uint status, uint percentage, bool allowCancel, const QString &package = {});
    // It wants a restart, and it ends: works, or fails with a code.
    Q_INVOKABLE void requireRestart();
    Q_INVOKABLE void finish(uint code = 0, const QString &details = {});

    // An installation started by someone else, that waits for the calls above.
    Q_INVOKABLE void startForeign();

    // "RefreshCache", "GetUpdates", "simulate a b", "UpdatePackages a b",
    // "Cancel", in order.
    Q_INVOKABLE QStringList calls() const { return m_calls; }
    Q_INVOKABLE void clearCalls() { m_calls.clear(); }
    // The hints of the last transaction, and the flags UpdatePackages had.
    Q_INVOKABLE QStringList hints() const { return m_hints; }
    Q_INVOKABLE double flags() const { return double(m_flags); }

private:
    struct Package {
        uint info;
        QString id;
        QString summary;
    };

    void emitSignal(const QString &path, const QString &name, const QVariantList &arguments);
    void emitPackage(const QString &path, const Package &package);
    void setProperties(const QString &path, const QVariantMap &properties);
    void run(const QString &path, const QString &method);
    void end(QString path, const QString &method, uint code, const QString &details);
    void finished(QString path, uint exit);
    static QString id(const QString &name, const QString &version);

    QDBusConnection m_bus;
    QList<Package> m_updates;
    QList<Package> m_consequences;
    qulonglong m_downloadSize = 0;
    QHash<QString, QPair<uint, QString>> m_failures;
    QStringList m_held;
    QString m_holding;
    QString m_holdingMethod;
    QMap<QString, QVariantMap> m_transactions;
    QStringList m_calls;
    QStringList m_hints;
    qulonglong m_flags = 0;
    int m_next = 1;
};
