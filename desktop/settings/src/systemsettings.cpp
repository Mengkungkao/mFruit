#include "systemsettings.h"
#include "logging.h"

#include <QDBusArgument>
#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QDBusVariant>

using namespace Qt::StringLiterals;

namespace {
const QString service = u"org.mfruitos.System1"_s;
const QString path = u"/org/mfruitos/System1"_s;
const QString interface = u"org.mfruitos.System1.Settings"_s;

QVariantMap toMap(const QVariant &value)
{
    if (value.canConvert<QDBusArgument>()) {
        QVariantMap map;
        value.value<QDBusArgument>() >> map;
        return map;
    }
    return value.toMap();
}

// D-Bus gives a variant inside a variant for v in a{sv}: take it out.
QVariant plain(const QVariant &value)
{
    if (value.canConvert<QDBusVariant>())
        return value.value<QDBusVariant>().variant();
    return value;
}
} // namespace

SystemSettings::SystemSettings(QObject *parent)
    : QObject(parent)
{
    QDBusConnection::systemBus().connect(service, path, interface, u"Changed"_s, this,
                                         SLOT(onChanged(QVariantMap)));
    refresh();
}

void SystemSettings::refresh()
{
    const QDBusMessage message = QDBusMessage::createMethodCall(service, path, interface, u"GetAll"_s);
    auto *watcher = new QDBusPendingCallWatcher(QDBusConnection::systemBus().asyncCall(message), this);
    connect(watcher, &QDBusPendingCallWatcher::finished, this, [this, watcher] {
        watcher->deleteLater();
        const QDBusMessage reply = watcher->reply();
        const bool ok = reply.type() == QDBusMessage::ReplyMessage && !reply.arguments().isEmpty();
        if (!ok)
            qCDebug(lcSettings).noquote() << "system: not available:" << reply.errorMessage();
        const bool missing = reply.errorName() == u"org.freedesktop.DBus.Error.ServiceUnknown"_s;
        if (ok != m_available || missing != m_missing) {
            m_available = ok;
            m_missing = missing;
            Q_EMIT availableChanged();
        }
        if (!ok)
            return;
        QVariantMap values;
        const QVariantMap read = toMap(reply.arguments().at(0));
        for (auto it = read.cbegin(); it != read.cend(); ++it) {
            values.insert(it.key(), plain(it.value()));
            qCDebug(lcSettings).noquote() << "system:" << it.key() << plain(it.value()).toString();
        }
        if (values != m_values) {
            m_values = values;
            Q_EMIT valuesChanged();
        }
    });
}

void SystemSettings::set(const QString &name, const QVariant &value)
{
    QDBusMessage message = QDBusMessage::createMethodCall(service, path, interface, u"Set"_s);
    message << name << QVariant::fromValue(QDBusVariant(value));
    // Polkit may ask for a password, when something on the desktop can.
    message.setInteractiveAuthorizationAllowed(true);
    setBusy(name, true);
    qCDebug(lcSettings).noquote() << "system: setting" << name << "to" << value.toString();
    // raspi-config can take a while (turning VNC on installs it).
    auto *watcher = new QDBusPendingCallWatcher(QDBusConnection::systemBus().asyncCall(message, 15 * 60 * 1000), this);
    connect(watcher, &QDBusPendingCallWatcher::finished, this, [this, watcher, name, value] {
        watcher->deleteLater();
        setBusy(name, false);
        const QDBusPendingReply<bool> reply = *watcher;
        if (reply.isError()) {
            onRefused(name, reply.error());
            return;
        }
        // The service sends Changed too; this is in case the signal is
        // missed, or the value read back differs from the one asked for.
        if (m_values.value(name) != value) {
            m_values.insert(name, value);
            Q_EMIT valuesChanged();
        }
        qCDebug(lcSettings).noquote() << "system: set" << name << "to" << value.toString()
                                      << (reply.value() ? "(restart needed)" : "");
        Q_EMIT done(name, reply.value());
    });
}

void SystemSettings::setTime(const QDateTime &time)
{
    const QString name = u"time"_s;
    QDBusMessage message = QDBusMessage::createMethodCall(service, path, interface, u"SetTime"_s);
    message << qlonglong(time.toMSecsSinceEpoch() * 1000);
    message.setInteractiveAuthorizationAllowed(true);
    setBusy(name, true);
    // Long enough to type a password in.
    auto *watcher = new QDBusPendingCallWatcher(QDBusConnection::systemBus().asyncCall(message, 5 * 60 * 1000), this);
    connect(watcher, &QDBusPendingCallWatcher::finished, this, [this, watcher, name] {
        watcher->deleteLater();
        setBusy(name, false);
        const QDBusPendingReply<> reply = *watcher;
        if (reply.isError()) {
            onRefused(name, reply.error());
            return;
        }
        qCDebug(lcSettings) << "system: set the clock";
        Q_EMIT done(name, false);
    });
}

void SystemSettings::onRefused(const QString &name, const QDBusError &error)
{
    const QString kind = error.name();
    const bool denied = kind == u"org.freedesktop.DBus.Error.AccessDenied"_s
                        || kind == u"org.freedesktop.DBus.Error.InteractiveAuthorizationRequired"_s;
    const QString message = denied ? u"Only an administrator can change this."_s
                            : kind == u"org.freedesktop.DBus.Error.ServiceUnknown"_s
                                ? u"mFruit OS's system service is not installed."_s
                                : error.message();
    qCWarning(lcSettings).noquote() << "system: could not set" << name << "-" << error.message();
    Q_EMIT failed(name, message, denied);
}

void SystemSettings::onChanged(const QVariantMap &values)
{
    bool changed = false;
    for (auto it = values.cbegin(); it != values.cend(); ++it) {
        const QVariant value = plain(it.value());
        if (m_values.value(it.key()) != value) {
            m_values.insert(it.key(), value);
            changed = true;
        }
    }
    if (changed)
        Q_EMIT valuesChanged();
}

void SystemSettings::setBusy(const QString &name, bool busy)
{
    if (busy == m_busy.contains(name))
        return;
    if (busy)
        m_busy.append(name);
    else
        m_busy.removeAll(name);
    Q_EMIT busyChanged();
}
