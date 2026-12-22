#include "power.h"

#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>

namespace
{
const QString service = QStringLiteral("org.freedesktop.login1");
const QString path = QStringLiteral("/org/freedesktop/login1");
const QString manager = QStringLiteral("org.freedesktop.login1.Manager");
} // namespace

Power::Power(QObject *parent)
    : QObject(parent)
{
    ask(QStringLiteral("CanPowerOff"), &m_canPowerOff);
    ask(QStringLiteral("CanReboot"), &m_canReboot);
}

// "yes", or "challenge" (polkit will ask), mean it can be done.
void Power::ask(const QString &method, bool *answer)
{
    const QDBusMessage message = QDBusMessage::createMethodCall(service, path, manager, method);
    auto *watcher = new QDBusPendingCallWatcher(QDBusConnection::systemBus().asyncCall(message), this);
    connect(watcher, &QDBusPendingCallWatcher::finished, this, [this, answer](QDBusPendingCallWatcher *call) {
        const QDBusPendingReply<QString> reply = *call;
        const bool can = reply.isValid() && (reply.value() == QLatin1String("yes") || reply.value() == QLatin1String("challenge"));
        if (can != *answer) {
            *answer = can;
            Q_EMIT capabilitiesChanged();
        }
        call->deleteLater();
    });
}

void Power::call(const QString &method)
{
    QDBusMessage message = QDBusMessage::createMethodCall(service, path, manager, method);
    message << false; // not interactive: the greeter has no polkit agent
    auto *watcher = new QDBusPendingCallWatcher(QDBusConnection::systemBus().asyncCall(message), this);
    connect(watcher, &QDBusPendingCallWatcher::finished, this, [this](QDBusPendingCallWatcher *call) {
        const QDBusPendingReply<> reply = *call;
        if (reply.isError())
            Q_EMIT failed(reply.error().message());
        call->deleteLater();
    });
}

void Power::powerOff()
{
    call(QStringLiteral("PowerOff"));
}

void Power::reboot()
{
    call(QStringLiteral("Reboot"));
}
