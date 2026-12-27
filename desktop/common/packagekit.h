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
//
// PackageKit does one installation at a time and lets the others wait. When
// something else has apt's lock, such as apt in a terminal, it tries for ten
// seconds and gives up. A patient transaction then asks again, until it gets
// the lock or is cancelled, and says nothing of the attempts that failed.
#pragma once

#include <QDBusMessage>
#include <QDBusServiceWatcher>
#include <QObject>
#include <QStringList>
#include <QTimer>
#include <QVariantList>
#include <QVariantMap>

class PackageKitTransaction : public QObject
{
    Q_OBJECT

public:
    explicit PackageKitTransaction(QObject *parent = nullptr);

    // Before run(): asks again for as long as another program has apt's lock.
    void setPatient(bool patient) { m_patient = patient; }
    // Before run(): polkit may have the desktop ask for a password. A
    // configuration file that was changed on this computer is kept either way.
    void setInteractive(bool interactive) { m_interactive = interactive; }

    // Makes a transaction and calls a method of it.
    void run(const QString &method, const QVariantList &arguments);
    // Follows the one at path.
    void join(const QString &path);
    // It ends with exitCancelled, unless PackageKit no longer lets it.
    void cancel();

    // Something else is being installed, and this waits for it.
    bool waiting() const { return m_waiting; }
    // Somebody was asked for a password. An error that says it is not allowed
    // then means that they put the prompt away, or did not know it.
    bool askedForPassword() const { return m_askedForPassword; }

    // PackageKit's numbers: what it is doing, and 0 to 100, or 101 when it
    // does not know.
    uint status() const { return m_properties.value(QStringLiteral("Status")).toUInt(); }
    uint percentage() const { return m_properties.value(QStringLiteral("Percentage"), 101u).toUInt(); }
    bool cancellable() const
    {
        return m_waiting || m_properties.value(QStringLiteral("AllowCancel")).toBool();
    }
    qulonglong downloadSize() const { return m_properties.value(QStringLiteral("DownloadSizeRemaining")).toULongLong(); }
    bool ended() const { return m_ended; }

    static const QString service;
    static const QString path;
    static const QString transactionInterface;

    // How long until it asks again, and until one that PackageKit has put
    // behind another counts as waiting: each does for a moment. For tests.
    static inline int retryMs = 2000;
    static inline int queuedMs = 1000;

Q_SIGNALS:
    // status, percentage, cancellable, waiting or downloadSize.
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
    void start();
    void listen(const QString &path);
    void stopListening();
    void setWaiting(bool waiting);
    void followStatus();
    void call(const QString &method, const QVariantList &arguments);
    void refused(const QDBusMessage &reply);
    void end(uint exit);

    QString m_path;
    QVariantMap m_properties;
    QDBusServiceWatcher m_watcher;
    // What run() was asked, to ask it again.
    QString m_method;
    QVariantList m_arguments;
    // Until it asks again, and until it counts as waiting its turn.
    QTimer m_retry;
    QTimer m_queued;
    bool m_patient = false;
    bool m_interactive = false;
    bool m_waiting = false;
    bool m_askedForPassword = false;
    // This attempt found the lock taken.
    bool m_locked = false;
    bool m_ended = false;
};
