#include "packagekit.h"
#include "logging.h"

#include <QDBusConnection>
#include <QDBusError>
#include <QDBusObjectPath>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>

using namespace Qt::StringLiterals;

const QString PackageKitTransaction::service = u"org.freedesktop.PackageKit"_s;
const QString PackageKitTransaction::path = u"/org/freedesktop/PackageKit"_s;
const QString PackageKitTransaction::transactionInterface = u"org.freedesktop.PackageKit.Transaction"_s;

namespace {
const QString properties = u"org.freedesktop.DBus.Properties"_s;
// PkExitEnum: failed; PkErrorEnum: internal error, not authorised.
constexpr uint exitFailed = 2;
constexpr uint errorInternal = 4;
constexpr uint errorNotAuthorized = 48;
} // namespace

PackageKitTransaction::PackageKitTransaction(QObject *parent)
    : QObject(parent)
    , m_watcher(service, QDBusConnection::systemBus(), QDBusServiceWatcher::WatchForUnregistration)
{
    // PackageKit ended with the transaction still running: it says no more.
    connect(&m_watcher, &QDBusServiceWatcher::serviceUnregistered, this, [this] {
        if (m_ended || m_path.isEmpty())
            return;
        qCWarning(lcSettings) << "updates: PackageKit went away";
        Q_EMIT error(errorInternal, u"The package system stopped before it had finished."_s);
        end(exitFailed);
    });
}

void PackageKitTransaction::run(const QString &method, const QVariantList &arguments)
{
    const QDBusMessage message = QDBusMessage::createMethodCall(service, path, service, u"CreateTransaction"_s);
    auto *watcher = new QDBusPendingCallWatcher(QDBusConnection::systemBus().asyncCall(message), this);
    connect(watcher, &QDBusPendingCallWatcher::finished, this, [this, watcher, method, arguments] {
        watcher->deleteLater();
        const QDBusPendingReply<QDBusObjectPath> reply = *watcher;
        if (reply.isError()) {
            refused(reply.reply());
            return;
        }
        listen(reply.value().path());
        // Nobody answers questions: a configuration file that was changed
        // here is kept, and polkit does not ask for a password.
        QDBusMessage hints = QDBusMessage::createMethodCall(service, m_path, transactionInterface, u"SetHints"_s);
        hints.setArguments({QStringList{u"interactive=false"_s, u"background=false"_s}});
        QDBusConnection::systemBus().asyncCall(hints);
        call(method, arguments);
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
    if (!m_ended && !m_path.isEmpty())
        QDBusConnection::systemBus().asyncCall(
            QDBusMessage::createMethodCall(service, m_path, transactionInterface, u"Cancel"_s));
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
    qCWarning(lcSettings) << "updates: PackageKit refused:" << why.name() << why.message();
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
    qCDebug(lcSettings).noquote() << "updates: PackageKit error" << code << details;
    Q_EMIT error(code, details);
}

void PackageKitTransaction::onRequireRestart(uint, const QString &)
{
    if (!m_ended)
        Q_EMIT restartRequired();
}

void PackageKitTransaction::onFinished(uint exit, uint)
{
    if (!m_ended)
        end(exit);
}

void PackageKitTransaction::onPropertiesChanged(const QString &interface, const QVariantMap &changed,
                                                const QStringList &)
{
    if (interface != transactionInterface || m_ended)
        return;
    m_properties.insert(changed);
    Q_EMIT this->changed();
}

void PackageKitTransaction::end(uint exit)
{
    m_ended = true;
    Q_EMIT finished(exit);
}
