#include "keyboardwatch.h"

#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QDBusServiceWatcher>
#include <QDBusVariant>

using namespace Qt::StringLiterals;

namespace {
const QString service = u"sm.puri.OSK0"_s;
const QString path = u"/sm/puri/OSK0"_s;
const QString interface = u"sm.puri.OSK0"_s;
const QString properties = u"org.freedesktop.DBus.Properties"_s;
} // namespace

KeyboardWatch::KeyboardWatch(QObject *parent)
    : QObject(parent)
{
    QDBusConnection bus = QDBusConnection::sessionBus();
    auto *watcher = new QDBusServiceWatcher(service, bus, QDBusServiceWatcher::WatchForOwnerChange, this);
    connect(watcher, &QDBusServiceWatcher::serviceRegistered, this, &KeyboardWatch::read);
    connect(watcher, &QDBusServiceWatcher::serviceUnregistered, this, [this] { setShown(false); });
    bus.connect(service, path, properties, u"PropertiesChanged"_s, this,
                SLOT(propertiesChanged(QString, QVariantMap, QStringList)));
    read();
}

void KeyboardWatch::read()
{
    QDBusMessage message = QDBusMessage::createMethodCall(service, path, properties, u"Get"_s);
    message << interface << u"Visible"_s;
    message.setAutoStartService(false);
    auto *watcher = new QDBusPendingCallWatcher(QDBusConnection::sessionBus().asyncCall(message), this);
    connect(watcher, &QDBusPendingCallWatcher::finished, this, [this, watcher] {
        watcher->deleteLater();
        const QDBusPendingReply<QDBusVariant> reply = *watcher;
        // With no keyboard running there is no answer, and nothing to say.
        if (!reply.isError())
            setShown(reply.value().variant().toBool());
    });
}

void KeyboardWatch::propertiesChanged(const QString &changedInterface, const QVariantMap &changed,
                                      const QStringList &invalidated)
{
    if (changedInterface != interface)
        return;
    if (changed.contains(u"Visible"_s))
        setShown(changed.value(u"Visible"_s).toBool());
    else if (invalidated.contains(u"Visible"_s))
        read();
}

void KeyboardWatch::setShown(bool shown)
{
    if (shown == m_shown)
        return;
    m_shown = shown;
    Q_EMIT shownChanged(shown);
}
