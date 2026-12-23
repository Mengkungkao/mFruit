#include "network.h"
#include "dbusutil.h"
#include "logging.h"

#include <QDBusServiceWatcher>
#include <QDBusVariant>

using namespace Qt::StringLiterals;

namespace {
const QString service = u"org.freedesktop.NetworkManager"_s;
const QString managerPath = u"/org/freedesktop/NetworkManager"_s;
const QString managerInterface = u"org.freedesktop.NetworkManager"_s;
const QString activeInterface = u"org.freedesktop.NetworkManager.Connection.Active"_s;
const QString wirelessInterface = u"org.freedesktop.NetworkManager.Device.Wireless"_s;
const QString accessPointInterface = u"org.freedesktop.NetworkManager.AccessPoint"_s;
const char *propertiesChangedSlot = SLOT(onPropertiesChanged(QString, QVariantMap, QStringList));
} // namespace

Network::Network(QObject *parent)
    : QObject(parent)
    , m_watcher(new QDBusServiceWatcher(service, QDBusConnection::systemBus(),
                                        QDBusServiceWatcher::WatchForOwnerChange, this))
{
    connect(m_watcher, &QDBusServiceWatcher::serviceOwnerChanged, this, &Network::refresh);
    QDBusConnection::systemBus().connect(service, managerPath, dbus::propertiesInterface, u"PropertiesChanged"_s,
                                         this, propertiesChangedSlot);
    refresh();
}

void Network::onPropertiesChanged(const QString &interface, const QVariantMap &changed, const QStringList &)
{
    if (interface == managerInterface && changed.contains(u"WirelessEnabled"_s))
        setWifi(changed.value(u"WirelessEnabled"_s).toBool());
    if (interface == accessPointInterface) {
        // The signal strength, as it changes: no need to read the rest again.
        if (changed.contains(u"Strength"_s) || changed.contains(u"Ssid"_s)) {
            const int strength = changed.value(u"Strength"_s, m_strength).toInt();
            const QString name = changed.contains(u"Ssid"_s)
                                     ? QString::fromUtf8(changed.value(u"Ssid"_s).toByteArray())
                                     : m_name;
            set(true, m_kind, strength, name);
        }
        return;
    }
    static const QStringList watched = {
        u"PrimaryConnection"_s, u"PrimaryConnectionType"_s, u"State"_s, // the manager
        u"Type"_s, u"Devices"_s, u"Id"_s,                               // the connection
        u"ActiveAccessPoint"_s,                                         // the Wi-Fi device
    };
    for (const QString &key : watched) {
        if (changed.contains(key)) {
            refresh();
            return;
        }
    }
}

void Network::follow(QString &current, const QString &path)
{
    const QString wanted = path == u"/"_s ? QString() : path;
    if (current == wanted)
        return;
    QDBusConnection bus = QDBusConnection::systemBus();
    if (!current.isEmpty())
        bus.disconnect(service, current, dbus::propertiesInterface, u"PropertiesChanged"_s, this, propertiesChangedSlot);
    current = wanted;
    if (!current.isEmpty())
        bus.connect(service, current, dbus::propertiesInterface, u"PropertiesChanged"_s, this, propertiesChangedSlot);
}

void Network::refresh()
{
    const int generation = ++m_generation;
    dbus::getAll(this, service, managerPath, managerInterface, [this, generation](const QVariantMap &props, bool ok) {
        if (generation != m_generation)
            return;
        if (!ok) {
            follow(m_connectionPath, {});
            follow(m_devicePath, {});
            follow(m_accessPointPath, {});
            set(false, u"none"_s, 0, {});
            return;
        }
        setWifi(props.value(u"WirelessEnabled"_s).toBool());
        const QString primary = dbus::path(props.value(u"PrimaryConnection"_s));
        if (primary.isEmpty() || primary == u"/"_s) {
            follow(m_connectionPath, {});
            follow(m_devicePath, {});
            follow(m_accessPointPath, {});
            set(true, u"none"_s, 0, {});
            return;
        }
        readConnection(primary);
    });
}

void Network::readConnection(const QString &path)
{
    follow(m_connectionPath, path);
    const int generation = m_generation;
    dbus::getAll(this, service, path, activeInterface, [this, generation](const QVariantMap &props, bool ok) {
        if (generation != m_generation)
            return;
        const QString type = props.value(u"Type"_s).toString();
        const QString id = props.value(u"Id"_s).toString();
        const QStringList devices = dbus::paths(props.value(u"Devices"_s));
        if (!ok || type != u"802-11-wireless"_s || devices.isEmpty()) {
            follow(m_devicePath, {});
            follow(m_accessPointPath, {});
            const QString kind = !ok ? u"none"_s : type == u"802-3-ethernet"_s ? u"ethernet"_s : u"other"_s;
            set(true, kind, 0, id);
            return;
        }
        m_connectionName = id; // until the access point says its name
        readDevice(devices.first());
    });
}

void Network::readDevice(const QString &path)
{
    follow(m_devicePath, path);
    const int generation = m_generation;
    dbus::getAll(this, service, path, wirelessInterface, [this, generation](const QVariantMap &props, bool) {
        if (generation != m_generation)
            return;
        const QString accessPoint = dbus::path(props.value(u"ActiveAccessPoint"_s));
        if (accessPoint.isEmpty() || accessPoint == u"/"_s) {
            follow(m_accessPointPath, {});
            set(true, u"wifi"_s, 0, m_connectionName);
            return;
        }
        readAccessPoint(accessPoint);
    });
}

void Network::readAccessPoint(const QString &path)
{
    follow(m_accessPointPath, path);
    const int generation = m_generation;
    dbus::getAll(this, service, path, accessPointInterface, [this, generation](const QVariantMap &props, bool) {
        if (generation != m_generation)
            return;
        const QString ssid = QString::fromUtf8(props.value(u"Ssid"_s).toByteArray());
        set(true, u"wifi"_s, props.value(u"Strength"_s).toInt(), ssid.isEmpty() ? m_connectionName : ssid);
    });
}

void Network::set(bool available, const QString &kind, int strength, const QString &name)
{
    strength = qBound(0, strength, 100);
    if (available == m_available && kind == m_kind && strength == m_strength && name == m_name)
        return;
    m_available = available;
    m_kind = kind;
    m_strength = strength;
    m_name = name;
    qCDebug(lcStatus).noquote() << "network:" << (available ? kind : u"unavailable"_s) << "strength" << strength
                                << "name" << name;
    Q_EMIT changed();
}

void Network::setWifi(bool enabled)
{
    if (enabled == m_wifiEnabled)
        return;
    m_wifiEnabled = enabled;
    qCDebug(lcStatus) << "network: wifi" << (enabled ? "on" : "off");
    Q_EMIT changed();
}

void Network::setWifiEnabled(bool enabled)
{
    qCDebug(lcControl) << "control centre: wifi" << (enabled ? "on" : "off");
    QDBusMessage message = QDBusMessage::createMethodCall(service, managerPath, dbus::propertiesInterface, u"Set"_s);
    message << managerInterface << u"WirelessEnabled"_s << QVariant::fromValue(QDBusVariant(enabled));
    auto *watcher = new QDBusPendingCallWatcher(QDBusConnection::systemBus().asyncCall(message), this);
    connect(watcher, &QDBusPendingCallWatcher::finished, this, [watcher, enabled] {
        watcher->deleteLater();
        const QDBusPendingReply<> reply = *watcher;
        if (reply.isError())
            qCWarning(lcControl).noquote() << "NetworkManager did not turn Wi-Fi" << (enabled ? "on:" : "off:")
                                           << reply.error().message();
    });
}
