// Small helpers for reading D-Bus properties without blocking the shell.
#pragma once

#include <QDBusArgument>
#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusObjectPath>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QVariantMap>

namespace dbus {

inline const QString propertiesInterface = QStringLiteral("org.freedesktop.DBus.Properties");

// Calls Properties.GetAll on the system bus and hands the result (empty on
// an error) to done, in context's thread, unless context is gone.
template<typename Done>
void getAll(QObject *context, const QString &service, const QString &path, const QString &interface, Done done)
{
    QDBusMessage message = QDBusMessage::createMethodCall(service, path, propertiesInterface, QStringLiteral("GetAll"));
    message << interface;
    auto *watcher = new QDBusPendingCallWatcher(QDBusConnection::systemBus().asyncCall(message), context);
    QObject::connect(watcher, &QDBusPendingCallWatcher::finished, context, [watcher, done] {
        watcher->deleteLater();
        const QDBusPendingReply<QVariantMap> reply = *watcher;
        done(reply.isValid() ? reply.value() : QVariantMap(), reply.isValid());
    });
}

// An object path from a property value.
inline QString path(const QVariant &value)
{
    return value.value<QDBusObjectPath>().path();
}

// An a{sv} from a message argument, whichever way QtDBus gave it.
inline QVariantMap map(const QVariant &value)
{
    if (value.canConvert<QDBusArgument>()) {
        QVariantMap out;
        value.value<QDBusArgument>() >> out;
        return out;
    }
    return value.toMap();
}

// A list of object paths from a property value, whichever way QtDBus gave it.
inline QStringList paths(const QVariant &value)
{
    QList<QDBusObjectPath> list;
    if (value.canConvert<QDBusArgument>())
        value.value<QDBusArgument>() >> list;
    else
        list = value.value<QList<QDBusObjectPath>>();
    QStringList out;
    for (const QDBusObjectPath &p : std::as_const(list))
        out << p.path();
    return out;
}

} // namespace dbus
