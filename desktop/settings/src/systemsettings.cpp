#include "systemsettings.h"
#include "logging.h"
#include "packagelogic.h"

#include <QDBusArgument>
#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QDBusVariant>

#include <limits>
#include <pwd.h>
#include <unistd.h>

using namespace Qt::StringLiterals;

namespace {
const QString service = u"org.mfruitos.System1"_s;
const QString path = u"/org/mfruitos/System1"_s;
const QString interface = u"org.mfruitos.System1.Settings"_s;
const QString power = u"org.mfruitos.System1.Power"_s;
const QString storage = u"org.mfruitos.System1.Storage"_s;
const QString properties = u"org.freedesktop.DBus.Properties"_s;
// For a change, no limit: someone may be typing a password, and
// mfruitos-system itself stops waiting for raspi-config in the end.
constexpr int noLimit = std::numeric_limits<int>::max();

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
    QDBusConnection::systemBus().connect(service, path, properties, u"PropertiesChanged"_s, this,
                                         SLOT(onPropertiesChanged(QString,QVariantMap,QStringList)));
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
    readRestartNeeded();
}

QString SystemSettings::userName()
{
    const passwd *entry = getpwuid(getuid());
    return entry ? QString::fromLocal8Bit(entry->pw_name) : QString();
}

void SystemSettings::readRestartNeeded()
{
    QDBusMessage message = QDBusMessage::createMethodCall(service, path, properties, u"Get"_s);
    message << power << u"RestartNeeded"_s;
    auto *watcher = new QDBusPendingCallWatcher(QDBusConnection::systemBus().asyncCall(message), this);
    connect(watcher, &QDBusPendingCallWatcher::finished, this, [this, watcher] {
        watcher->deleteLater();
        const QDBusPendingReply<QDBusVariant> reply = *watcher;
        if (!reply.isError())
            setRestartNeeded(reply.value().variant().toStringList());
    });
}

void SystemSettings::onPropertiesChanged(const QString &interface, const QVariantMap &changed, const QStringList &)
{
    const auto needed = changed.constFind(u"RestartNeeded"_s);
    if (interface == power && needed != changed.cend())
        setRestartNeeded(plain(*needed).toStringList());
}

void SystemSettings::setRestartNeeded(const QStringList &names)
{
    if (names == m_restartNeeded)
        return;
    m_restartNeeded = names;
    qCDebug(lcSettings).noquote() << "system: waiting for a restart:"
                                  << (names.isEmpty() ? u"nothing"_s : names.join(u", "_s));
    Q_EMIT restartNeededChanged();
}

void SystemSettings::readThrottled()
{
    // One at a time: the answer may take longer than the next look.
    if (m_askingThrottled)
        return;
    m_askingThrottled = true;
    const QDBusMessage message = QDBusMessage::createMethodCall(service, path, power, u"GetThrottled"_s);
    auto *watcher = new QDBusPendingCallWatcher(QDBusConnection::systemBus().asyncCall(message), this);
    connect(watcher, &QDBusPendingCallWatcher::finished, this, [this, watcher] {
        watcher->deleteLater();
        m_askingThrottled = false;
        const QDBusPendingReply<uint> reply = *watcher;
        const int flags = reply.isError() ? -1 : int(reply.value() & 0x7fffffff);
        if (flags == m_throttled)
            return;
        m_throttled = flags;
        qCDebug(lcSettings).noquote() << "system: the firmware's flags:"
                                      << (flags < 0 ? reply.error().message() : u"0x"_s + QString::number(flags, 16));
        Q_EMIT throttledChanged();
    });
}

void SystemSettings::restart()
{
    const QString name = u"restart"_s;
    QDBusMessage message = QDBusMessage::createMethodCall(service, path, power, u"Reboot"_s);
    message.setInteractiveAuthorizationAllowed(true);
    setBusy(name, true);
    qCDebug(lcSettings) << "system: restarting the computer";
    auto *watcher = new QDBusPendingCallWatcher(QDBusConnection::systemBus().asyncCall(message, noLimit), this);
    connect(watcher, &QDBusPendingCallWatcher::finished, this, [this, watcher, name] {
        watcher->deleteLater();
        const QDBusPendingReply<> reply = *watcher;
        if (!reply.isError())
            return;
        setBusy(name, false);
        onRefused(name, reply.error());
    });
}

void SystemSettings::set(const QString &name, const QVariant &value)
{
    QDBusMessage message = QDBusMessage::createMethodCall(service, path, interface, u"Set"_s);
    message << name << QVariant::fromValue(QDBusVariant(value));
    // Polkit may ask for a password.
    message.setInteractiveAuthorizationAllowed(true);
    setBusy(name, true);
    qCDebug(lcSettings).noquote() << "system: setting" << name << "to" << value.toString();
    // raspi-config can take a while (turning VNC on installs it).
    auto *watcher = new QDBusPendingCallWatcher(QDBusConnection::systemBus().asyncCall(message, noLimit), this);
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
    auto *watcher = new QDBusPendingCallWatcher(QDBusConnection::systemBus().asyncCall(message, noLimit), this);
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

void SystemSettings::clearPackages()
{
    const QString name = u"packages"_s;
    if (m_busy.contains(name))
        return;
    QDBusMessage message = QDBusMessage::createMethodCall(service, path, storage, u"ClearPackages"_s);
    message.setInteractiveAuthorizationAllowed(true);
    setBusy(name, true);
    auto *watcher = new QDBusPendingCallWatcher(QDBusConnection::systemBus().asyncCall(message, noLimit), this);
    connect(watcher, &QDBusPendingCallWatcher::finished, this, [this, watcher, name] {
        watcher->deleteLater();
        setBusy(name, false);
        const QDBusPendingReply<> reply = *watcher;
        if (reply.isError()) {
            onRefused(name, reply.error());
            return;
        }
        qCDebug(lcSettings) << "system: cleared the downloaded packages";
        Q_EMIT done(name, false);
    });
}

void SystemSettings::onRefused(const QString &name, const QDBusError &error)
{
    const QString kind = error.name();
    // The person put the password prompt away: they know.
    if (kind == u"org.mfruitos.System1.Error.Cancelled"_s) {
        qCDebug(lcSettings).noquote() << "system: cancelled:" << name;
        return;
    }
    const bool denied = kind == u"org.freedesktop.DBus.Error.AccessDenied"_s
                        || kind == u"org.freedesktop.DBus.Error.InteractiveAuthorizationRequired"_s;
    const QString message = denied ? u"Only an administrator can change this."_s
                            : kind == u"org.freedesktop.DBus.Error.ServiceUnknown"_s
                                ? u"mFruit OS's system service is not installed."_s
                            : packagelogic::lockHeld(error.message())
                                ? u"Something is being installed or updated. Try again when it is done."_s
                                : error.message();
    qCWarning(lcSettings).noquote() << "system: refused:" << name << "-" << error.message();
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
