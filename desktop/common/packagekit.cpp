#include "packagekit.h"
#include "packagelogic.h"
#include "polkitask.h"

#include <QDBusConnection>
#include <QDBusError>
#include <QDBusObjectPath>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QLoggingCategory>

using namespace Qt::StringLiterals;
using namespace packagelogic;

// Warnings always; what PackageKit says is wrong at debug level.
Q_LOGGING_CATEGORY(lcPackageKit, "mfruit.packagekit", QtInfoMsg)

const QString PackageKitTransaction::service = u"org.freedesktop.PackageKit"_s;
const QString PackageKitTransaction::path = u"/org/freedesktop/PackageKit"_s;
const QString PackageKitTransaction::transactionInterface = u"org.freedesktop.PackageKit.Transaction"_s;

namespace {
const QString properties = u"org.freedesktop.DBus.Properties"_s;
} // namespace

PackageKitTransaction::PackageKitTransaction(QObject *parent)
    : QObject(parent)
    , m_watcher(service, QDBusConnection::systemBus(), QDBusServiceWatcher::WatchForUnregistration)
{
    m_retry.setSingleShot(true);
    connect(&m_retry, &QTimer::timeout, this, &PackageKitTransaction::start);
    m_queued.setSingleShot(true);
    connect(&m_queued, &QTimer::timeout, this, [this] { setWaiting(true); });
    // PackageKit ended with the transaction still running: it says no more.
    connect(&m_watcher, &QDBusServiceWatcher::serviceUnregistered, this, [this] {
        if (m_ended || m_path.isEmpty())
            return;
        qCWarning(lcPackageKit) << "PackageKit went away";
        Q_EMIT error(errorInternal, u"The package system stopped before it had finished."_s);
        end(exitFailed);
    });
}

void PackageKitTransaction::run(const QString &method, const QVariantList &arguments)
{
    m_method = method;
    m_arguments = arguments;
    start();
}

void PackageKitTransaction::start()
{
    if (m_polkitAction.isEmpty()) {
        create();
        return;
    }
    m_asking = true;
    PolkitAsk::ask(this, m_polkitAction, [this](PolkitAsk::Answer answer) {
        m_asking = false;
        // Cancelled meanwhile.
        if (m_ended)
            return;
        switch (answer) {
        case PolkitAsk::Answer::Allowed:
            create();
            // It cannot be cancelled until PackageKit says so.
            Q_EMIT changed();
            break;
        case PolkitAsk::Answer::Denied:
            Q_EMIT error(errorNotAuthorized, u"polkit did not allow it."_s);
            end(exitFailed);
            break;
        case PolkitAsk::Answer::Cancelled:
            end(exitCancelled);
            break;
        }
    });
}

void PackageKitTransaction::create()
{
    const QDBusMessage message = QDBusMessage::createMethodCall(service, path, service, u"CreateTransaction"_s);
    auto *watcher = new QDBusPendingCallWatcher(QDBusConnection::systemBus().asyncCall(message), this);
    connect(watcher, &QDBusPendingCallWatcher::finished, this, [this, watcher] {
        watcher->deleteLater();
        // Cancelled meanwhile.
        if (m_ended)
            return;
        const QDBusPendingReply<QDBusObjectPath> reply = *watcher;
        if (reply.isError()) {
            refused(reply.reply());
            return;
        }
        listen(reply.value().path());
        // No hints: PackageKit then asks nobody anything, and a configuration
        // file that was changed here is kept.
        call(m_method, m_arguments);
    });
}

void PackageKitTransaction::join(const QString &path)
{
    listen(path);
    QDBusMessage message = QDBusMessage::createMethodCall(service, m_path, properties, u"GetAll"_s);
    message.setArguments({transactionInterface});
    auto *watcher = new QDBusPendingCallWatcher(QDBusConnection::systemBus().asyncCall(message), this);
    connect(watcher, &QDBusPendingCallWatcher::finished, this, [this, watcher] {
        watcher->deleteLater();
        const QDBusPendingReply<QVariantMap> reply = *watcher;
        if (m_ended)
            return;
        // It ended before it could be asked.
        if (reply.isError()) {
            end(exitFailed);
            return;
        }
        // What changed since is newer.
        QVariantMap all = reply.value();
        all.insert(m_properties);
        m_properties = all;
        Q_EMIT changed();
    });
}

void PackageKitTransaction::cancel()
{
    if (m_ended)
        return;
    if (m_path.isEmpty()) {
        // Between two attempts, or before the first: there is none at
        // PackageKit yet.
        m_retry.stop();
        end(exitCancelled);
        return;
    }
    const QString attempt = m_path;
    const QDBusMessage message = QDBusMessage::createMethodCall(service, attempt, transactionInterface, u"Cancel"_s);
    auto *watcher = new QDBusPendingCallWatcher(QDBusConnection::systemBus().asyncCall(message), this);
    connect(watcher, &QDBusPendingCallWatcher::finished, this, [this, watcher, attempt] {
        watcher->deleteLater();
        if (watcher->isError()) {
            // That attempt had just ended, without the lock, and the next one
            // is on its way: not any more.
            if (!m_ended && m_path != attempt) {
                cancel();
                return;
            }
            qCWarning(lcPackageKit) << "cannot cancel:" << watcher->reply().errorMessage();
            return;
        }
        // One that tries to get the lock goes on for up to ten seconds, and
        // does nothing then: there is no need to wait for that.
        if (!m_ended && m_waiting) {
            stopListening();
            end(exitCancelled);
        }
    });
}

void PackageKitTransaction::listen(const QString &path)
{
    m_path = path;
    QDBusConnection bus = QDBusConnection::systemBus();
    bus.connect(service, m_path, transactionInterface, u"Package"_s, this, SLOT(onPackage(uint,QString,QString)));
    bus.connect(service, m_path, transactionInterface, u"ErrorCode"_s, this, SLOT(onErrorCode(uint,QString)));
    bus.connect(service, m_path, transactionInterface, u"RequireRestart"_s, this,
                SLOT(onRequireRestart(uint,QString)));
    bus.connect(service, m_path, transactionInterface, u"Finished"_s, this, SLOT(onFinished(uint,uint)));
    bus.connect(service, m_path, properties, u"PropertiesChanged"_s, this,
                SLOT(onPropertiesChanged(QString,QVariantMap,QStringList)));
}

void PackageKitTransaction::stopListening()
{
    QDBusConnection bus = QDBusConnection::systemBus();
    bus.disconnect(service, m_path, transactionInterface, u"Package"_s, this, SLOT(onPackage(uint,QString,QString)));
    bus.disconnect(service, m_path, transactionInterface, u"ErrorCode"_s, this, SLOT(onErrorCode(uint,QString)));
    bus.disconnect(service, m_path, transactionInterface, u"RequireRestart"_s, this,
                   SLOT(onRequireRestart(uint,QString)));
    bus.disconnect(service, m_path, transactionInterface, u"Finished"_s, this, SLOT(onFinished(uint,uint)));
    bus.disconnect(service, m_path, properties, u"PropertiesChanged"_s, this,
                   SLOT(onPropertiesChanged(QString,QVariantMap,QStringList)));
    m_path.clear();
}

void PackageKitTransaction::setWaiting(bool waiting)
{
    m_queued.stop();
    if (waiting == m_waiting)
        return;
    m_waiting = waiting;
    qCDebug(lcPackageKit) << m_method << (waiting ? "waits for another installation" : "goes on");
    Q_EMIT changed();
}

// Waiting begins with the lock, or a while behind another transaction, and
// ends when apt has its lock and works. An attempt that begins says little
// about it, so what was said before stands. PackageKit tries to get the lock
// once a second and loads apt's cache for each try, which says as little.
void PackageKitTransaction::followStatus()
{
    switch (status()) {
    case statusWaitingForLock:
        setWaiting(true);
        break;
    case statusWait:
        if (!m_waiting && !m_queued.isActive())
            m_queued.start(queuedMs);
        break;
    case statusLoadingCache:
        // It is its turn, though.
        m_queued.stop();
        break;
    case 0: // unknown
    case statusSetup:
    case statusFinished:
    case statusCancelling:
    case statusWaitingForAuthentication: // whether or not anybody is asked
        break;
    default:
        setWaiting(false);
    }
}

void PackageKitTransaction::call(const QString &method, const QVariantList &arguments)
{
    QDBusMessage message = QDBusMessage::createMethodCall(service, m_path, transactionInterface, method);
    message.setArguments(arguments);
    auto *watcher = new QDBusPendingCallWatcher(QDBusConnection::systemBus().asyncCall(message), this);
    connect(watcher, &QDBusPendingCallWatcher::finished, this, [this, watcher] {
        watcher->deleteLater();
        if (watcher->isError() && !m_ended)
            refused(watcher->reply());
    });
}

void PackageKitTransaction::refused(const QDBusMessage &reply)
{
    const QDBusError why(reply);
    qCWarning(lcPackageKit) << "PackageKit refused:" << why.name() << why.message();
    if (why.type() == QDBusError::ServiceUnknown || why.type() == QDBusError::Disconnected
        || why.type() == QDBusError::NoServer || why.type() == QDBusError::InvalidService) {
        m_ended = true;
        Q_EMIT missing();
        return;
    }
    Q_EMIT error(why.type() == QDBusError::AccessDenied ? errorNotAuthorized : errorInternal, why.message());
    end(exitFailed);
}

void PackageKitTransaction::onPackage(uint info, const QString &id, const QString &summary)
{
    // The upper half is how urgent the update is, which info says as well.
    if (!m_ended)
        Q_EMIT package(info & 0xffff, id, summary);
}

void PackageKitTransaction::onErrorCode(uint code, const QString &details)
{
    if (m_ended)
        return;
    qCDebug(lcPackageKit).noquote() << "error" << code << details;
    if (m_patient && lockHeld(details)) {
        m_locked = true;
        return;
    }
    Q_EMIT error(code, details);
}

void PackageKitTransaction::onRequireRestart(uint, const QString &)
{
    if (!m_ended)
        Q_EMIT restartRequired();
}

void PackageKitTransaction::onFinished(uint exit, uint)
{
    if (m_ended)
        return;
    if (m_locked) {
        m_locked = false;
        stopListening();
        m_properties.clear();
        m_retry.start(retryMs);
        setWaiting(true);
        return;
    }
    end(exit);
}

void PackageKitTransaction::onPropertiesChanged(const QString &interface, const QVariantMap &changed,
                                                const QStringList &)
{
    if (interface != transactionInterface || m_ended)
        return;
    m_properties.insert(changed);
    if (changed.contains(u"Status"_s))
        followStatus();
    Q_EMIT this->changed();
}

void PackageKitTransaction::end(uint exit)
{
    m_ended = true;
    m_queued.stop();
    Q_EMIT finished(exit);
}
