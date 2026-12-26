// One transaction of PackageKit (org.freedesktop.PackageKit on the system
// bus): a question or an installation, which PackageKit runs as root, with
// apt, and reports on as it goes.
//
//     auto *transaction = new PackageKitTransaction(this);
//     connect(transaction, &PackageKitTransaction::finished, ...);
//     transaction->run(u"GetUpdates"_s, {filter});
//
// An installation goes on without the program that asked for it; join()
// follows one that is running.
#pragma once

#include <QDBusMessage>
#include <QDBusServiceWatcher>
#include <QObject>
#include <QStringList>
#include <QVariantMap>

class PackageKitTransaction : public QObject
{
    Q_OBJECT

public:
    explicit PackageKitTransaction(QObject *parent = nullptr);

    // Makes a transaction and calls a method of it.
    void run(const QString &method, const QVariantList &arguments);
    // Follows the one at path.
    void join(const QString &path);
    void cancel();

    // PackageKit's numbers: what it is doing, and 0 to 100, or 101 when it
    // does not know.
    uint status() const { return m_properties.value(QStringLiteral("Status")).toUInt(); }
    uint percentage() const { return m_properties.value(QStringLiteral("Percentage"), 101u).toUInt(); }
    bool cancellable() const { return m_properties.value(QStringLiteral("AllowCancel")).toBool(); }
    qulonglong downloadSize() const { return m_properties.value(QStringLiteral("DownloadSizeRemaining")).toULongLong(); }
    bool ended() const { return m_ended; }

    static const QString service;
    static const QString path;
    static const QString transactionInterface;

Q_SIGNALS:
    // status, percentage, cancellable or downloadSize.
    void changed();
    void package(uint info, const QString &id, const QString &summary);
    void error(uint code, const QString &details);
    void restartRequired();
    // The last signal: exit is PackageKit's (1 is success).
    void finished(uint exit);
    // Instead of finished: there is no PackageKit.
    void missing();

private Q_SLOTS:
    void onPackage(uint info, const QString &id, const QString &summary);
    void onErrorCode(uint code, const QString &details);
    void onRequireRestart(uint type, const QString &id);
    void onFinished(uint exit, uint runtime);
    void onPropertiesChanged(const QString &interface, const QVariantMap &changed, const QStringList &invalidated);

private:
    void listen(const QString &path);
    void call(const QString &method, const QVariantList &arguments);
    void refused(const QDBusMessage &reply);
    void end(uint exit);

    QString m_path;
    QVariantMap m_properties;
    QDBusServiceWatcher m_watcher;
    bool m_ended = false;
};
