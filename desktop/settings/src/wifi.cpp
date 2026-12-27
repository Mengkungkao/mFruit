#include "wifi.h"
#include "logging.h"
#include "polkitask.h"

#include <QDBusArgument>
#include <QDBusConnection>
#include <QDBusMetaType>
#include <QDBusObjectPath>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QDBusServiceWatcher>
#include <QDBusVariant>
#include <QSet>
#include <memory>

using namespace Qt::StringLiterals;
using namespace WifiLogic;

namespace {
const QString service = u"org.freedesktop.NetworkManager"_s;
const QString managerPath = u"/org/freedesktop/NetworkManager"_s;
const QString settingsPath = u"/org/freedesktop/NetworkManager/Settings"_s;
const QString managerInterface = u"org.freedesktop.NetworkManager"_s;
const QString deviceInterface = u"org.freedesktop.NetworkManager.Device"_s;
const QString wirelessInterface = u"org.freedesktop.NetworkManager.Device.Wireless"_s;
const QString accessPointInterface = u"org.freedesktop.NetworkManager.AccessPoint"_s;
const QString addressesInterface = u"org.freedesktop.NetworkManager.IP4Config"_s;
const QString activeInterface = u"org.freedesktop.NetworkManager.Connection.Active"_s;
const QString settingsInterface = u"org.freedesktop.NetworkManager.Settings"_s;
const QString connectionInterface = u"org.freedesktop.NetworkManager.Settings.Connection"_s;
const QString propertiesInterface = u"org.freedesktop.DBus.Properties"_s;
// What polkit calls adding, changing and forgetting networks for everyone on
// the computer.
const QString changeNetworks = u"org.freedesktop.NetworkManager.settings.modify.system"_s;
const QString notAdministrator = u"Only an administrator can change the network settings."_s;
constexpr uint deviceTypeWifi = 2;
constexpr int scanInterval = 10000;

QDBusConnection bus()
{
    return QDBusConnection::systemBus();
}

// Calls a method and hands the reply (or the error) to done, unless context
// has gone.
template<typename Done>
void call(QObject *context, const QString &path, const QString &interface, const QString &method,
          const QVariantList &arguments, Done done)
{
    QDBusMessage message = QDBusMessage::createMethodCall(service, path, interface, method);
    message.setArguments(arguments);
    message.setInteractiveAuthorizationAllowed(true);
    auto *watcher = new QDBusPendingCallWatcher(bus().asyncCall(message), context);
    QObject::connect(watcher, &QDBusPendingCallWatcher::finished, context, [watcher, done] {
        watcher->deleteLater();
        done(watcher->reply());
    });
}

template<typename Done>
void getAll(QObject *context, const QString &path, const QString &interface, Done done)
{
    call(context, path, propertiesInterface, u"GetAll"_s, {interface}, [done](const QDBusMessage &reply) {
        QVariantMap map;
        if (reply.type() == QDBusMessage::ReplyMessage && !reply.arguments().isEmpty())
            reply.arguments().constFirst().value<QDBusArgument>() >> map;
        done(map, reply.type() == QDBusMessage::ReplyMessage);
    });
}

QString path(const QVariant &value)
{
    const QString p = value.value<QDBusObjectPath>().path();
    return p == u"/"_s ? QString() : p;
}

QStringList paths(const QVariant &value)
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

QVariantList pathArguments(const QStringList &list)
{
    QVariantList out;
    for (const QString &p : list)
        out << QVariant::fromValue(QDBusObjectPath(p.isEmpty() ? u"/"_s : p));
    return out;
}

AccessPoint accessPoint(const QVariantMap &props)
{
    return {props.value(u"Ssid"_s).toByteArray(), props.value(u"Strength"_s).toInt(),
            security(props.value(u"Flags"_s).toUInt(), props.value(u"WpaFlags"_s).toUInt(),
                     props.value(u"RsnFlags"_s).toUInt()),
            props.value(u"Frequency"_s).toUInt()};
}

// The addresses in NetworkManager's aa{sv}, its AddressData and NameserverData.
QStringList addresses(const QVariant &value)
{
    QStringList out;
    if (!value.canConvert<QDBusArgument>())
        return out;
    const QDBusArgument argument = value.value<QDBusArgument>();
    argument.beginArray();
    while (!argument.atEnd()) {
        QVariantMap map;
        argument >> map;
        out << map.value(u"address"_s).toString();
    }
    argument.endArray();
    return out;
}

QString errorText(const QDBusMessage &reply)
{
    const QString name = reply.errorName();
    if (name.endsWith(u".PermissionDenied"_s) || name == u"org.freedesktop.DBus.Error.AccessDenied"_s
        || name == u"org.freedesktop.DBus.Error.InteractiveAuthorizationRequired"_s)
        return notAdministrator;
    if (name == u"org.freedesktop.DBus.Error.ServiceUnknown"_s)
        return u"NetworkManager is not running."_s;
    return reply.errorMessage();
}
} // namespace

// WifiNetworks ---------------------------------------------------------------

int WifiNetworks::rowCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : static_cast<int>(m_rows.size());
}

QVariant WifiNetworks::data(const QModelIndex &index, int role) const
{
    if (!checkIndex(index, CheckIndexOption::IndexIsValid | CheckIndexOption::ParentIsInvalid))
        return {};
    const Row &row = m_rows.at(index.row());
    switch (role) {
    case Qt::DisplayRole:
    case SsidRole:
        return row.network.ssid;
    case StrengthRole:
        return row.network.strength;
    case BarsRole:
        return bars(row.network.strength);
    case SecurityRole:
        return row.network.security;
    case SecuredRole:
        return needsPassword(row.network.security);
    case SupportedRole:
        return supported(row.network.security);
    case KnownRole:
        return row.known;
    case JoiningRole:
        return row.joining;
    default:
        return {};
    }
}

QHash<int, QByteArray> WifiNetworks::roleNames() const
{
    return {{SsidRole, "ssid"},         {StrengthRole, "strength"},   {BarsRole, "bars"},
            {SecurityRole, "security"}, {SecuredRole, "secured"},     {SupportedRole, "supported"},
            {KnownRole, "known"},       {JoiningRole, "joining"}};
}

void WifiNetworks::update(const QList<Row> &rows)
{
    // Both lists are in the order of their names: walk them together,
    // taking out the rows that went and putting in the ones that came.
    const qsizetype before = m_rows.size();
    qsizetype i = 0;
    qsizetype j = 0;
    while (i < m_rows.size() || j < rows.size()) {
        const bool haveOld = i < m_rows.size();
        const bool haveNew = j < rows.size();
        if (haveOld && haveNew && m_rows[i].network.rawSsid == rows[j].network.rawSsid) {
            if (!(m_rows[i] == rows[j])) {
                m_rows[i] = rows[j];
                Q_EMIT dataChanged(index(int(i)), index(int(i)));
            }
            ++i;
            ++j;
        } else if (haveOld && (!haveNew || lessByName(m_rows[i].network.ssid, rows[j].network.ssid)
                               || (m_rows[i].network.ssid == rows[j].network.ssid
                                   && m_rows[i].network.rawSsid < rows[j].network.rawSsid))) {
            beginRemoveRows({}, int(i), int(i));
            m_rows.removeAt(i);
            endRemoveRows();
        } else {
            beginInsertRows({}, int(i), int(i));
            m_rows.insert(i, rows[j]);
            endInsertRows();
            ++i;
            ++j;
        }
    }
    if (m_rows.size() != before)
        Q_EMIT countChanged();
}

// Wifi -------------------------------------------------------------------------

Wifi::Wifi(QObject *parent)
    : QObject(parent)
    , m_watcher(new QDBusServiceWatcher(service, bus(), QDBusServiceWatcher::WatchForOwnerChange, this))
    , m_networks(new WifiNetworks(this))
{
    qDBusRegisterMetaType<NMSettings>();
    connect(m_watcher, &QDBusServiceWatcher::serviceOwnerChanged, this, &Wifi::refresh);
    // One subscription each, for every object of NetworkManager's: the slots
    // pick out the ones that matter by their paths.
    bus().connect(service, {}, propertiesInterface, u"PropertiesChanged"_s, this,
                  SLOT(onPropertiesChanged(QString, QVariantMap, QStringList, QDBusMessage)));
    bus().connect(service, managerPath, managerInterface, u"DeviceAdded"_s, this, SLOT(onDeviceAdded(QDBusMessage)));
    bus().connect(service, managerPath, managerInterface, u"DeviceRemoved"_s, this,
                  SLOT(onDeviceAdded(QDBusMessage)));
    bus().connect(service, {}, wirelessInterface, u"AccessPointAdded"_s, this,
                  SLOT(onAccessPointAdded(QDBusMessage)));
    bus().connect(service, {}, wirelessInterface, u"AccessPointRemoved"_s, this,
                  SLOT(onAccessPointRemoved(QDBusMessage)));
    bus().connect(service, settingsPath, settingsInterface, u"NewConnection"_s, this, SLOT(onConnectionsChanged()));
    bus().connect(service, settingsPath, settingsInterface, u"ConnectionRemoved"_s, this,
                  SLOT(onConnectionsChanged()));
    bus().connect(service, {}, connectionInterface, u"Updated"_s, this, SLOT(onConnectionUpdated(QDBusMessage)));

    m_scanTimer.setInterval(scanInterval);
    connect(&m_scanTimer, &QTimer::timeout, this, &Wifi::scan);
    // NetworkManager says when a scan is done (LastScan); in case it does
    // not, the spinner stops after a while.
    m_scanDone.setSingleShot(true);
    m_scanDone.setInterval(8000);
    connect(&m_scanDone, &QTimer::timeout, this, [this] {
        if (m_scanning) {
            m_scanning = false;
            emitChanged();
        }
    });
    refresh();
}

int Wifi::currentStrength() const
{
    return m_accessPoints.value(currentAccessPoint()).strength;
}

QString Wifi::currentSecurity() const
{
    return m_accessPoints.value(currentAccessPoint()).security;
}

QString Wifi::band() const
{
    return WifiLogic::band(m_accessPoints.value(currentAccessPoint()).frequency);
}

QString Wifi::currentAccessPoint() const
{
    return m_activeAccessPoint.isEmpty() ? m_activeSpecific : m_activeAccessPoint;
}

QString Wifi::joining() const
{
    if (!m_asking.isEmpty())
        return m_asking;
    if (m_attempt)
        return m_attempt->ssid;
    return m_deviceState >= StatePrepare && m_deviceState < StateActivated ? m_activating : QString();
}

QString Wifi::summary() const
{
    if (!m_available || m_device.isEmpty())
        return {};
    if (!m_enabled)
        return u"Off"_s;
    return m_current.isEmpty() ? u"Not Connected"_s : m_current;
}

QStringList Wifi::known() const
{
    QSet<QString> names;
    for (const Saved &saved : m_saved)
        names.insert(QString::fromUtf8(saved.ssid));
    QStringList list(names.cbegin(), names.cend());
    std::sort(list.begin(), list.end(), lessByName);
    return list;
}

void Wifi::setActive(bool active)
{
    if (active == m_active)
        return;
    m_active = active;
    if (active) {
        scan();
        m_scanTimer.start();
    } else {
        m_scanTimer.stop();
    }
    Q_EMIT activeChanged();
}

void Wifi::emitChanged()
{
    Q_EMIT changed();
}

// Reading NetworkManager -------------------------------------------------------

void Wifi::refresh()
{
    ++m_generation;
    readManager();
    readConnections();
}

void Wifi::readManager()
{
    const int generation = m_generation;
    getAll(this, managerPath, managerInterface, [this, generation](const QVariantMap &props, bool ok) {
        if (generation != m_generation)
            return;
        if (ok != m_available)
            qCDebug(lcSettings) << "wifi: NetworkManager" << (ok ? "runs" : "does not run");
        m_available = ok;
        if (!ok) {
            setDevice({});
            m_saved.clear();
            updateNetworks();
            emitChanged();
            return;
        }
        m_enabled = props.value(u"WirelessEnabled"_s).toBool();
        m_hardwareEnabled = props.value(u"WirelessHardwareEnabled"_s, true).toBool();
        emitChanged();
        pickDevice(paths(props.value(u"Devices"_s)));
    });
}

// The first Wi-Fi device NetworkManager manages.
void Wifi::pickDevice(const QStringList &devices)
{
    const int generation = m_generation;
    auto found = std::make_shared<QStringList>();
    auto left = std::make_shared<qsizetype>(devices.size());
    if (devices.isEmpty()) {
        setDevice({});
        return;
    }
    for (qsizetype i = 0; i < devices.size(); ++i) {
        const QString device = devices.at(i);
        getAll(this, device, deviceInterface, [this, generation, devices, device, found, left](const QVariantMap &props,
                                                                                               bool) {
            if (generation != m_generation)
                return;
            if (props.value(u"DeviceType"_s).toUInt() == deviceTypeWifi && props.value(u"Managed"_s, true).toBool())
                found->append(device);
            if (--*left > 0)
                return;
            // The first in NetworkManager's order.
            for (const QString &d : devices) {
                if (found->contains(d)) {
                    setDevice(d);
                    return;
                }
            }
            setDevice({});
        });
    }
}

void Wifi::setDevice(const QString &path)
{
    if (path != m_device) {
        if (!m_device.isEmpty())
            bus().disconnect(service, m_device, deviceInterface, u"StateChanged"_s, this,
                             SLOT(onStateChanged(uint, uint, uint)));
        m_device = path;
        m_accessPoints.clear();
        m_activeAccessPoint.clear();
        m_activeSpecific.clear();
        m_activeConnection.clear();
        m_currentConnection.clear();
        m_hardwareAddress.clear();
        readAddresses({});
        m_deviceState = 0;
        if (!m_device.isEmpty())
            bus().connect(service, m_device, deviceInterface, u"StateChanged"_s, this,
                          SLOT(onStateChanged(uint, uint, uint)));
        qCDebug(lcSettings).noquote() << "wifi: device" << (path.isEmpty() ? u"none"_s : path);
    }
    updateCurrent();
    updateNetworks();
    // hasDevice, at least, changed.
    emitChanged();
    if (!m_device.isEmpty())
        readDevice();
}

void Wifi::readDevice()
{
    const int generation = m_generation;
    const QString device = m_device;
    getAll(this, device, deviceInterface, [this, generation, device](const QVariantMap &props, bool ok) {
        if (generation != m_generation || device != m_device || !ok)
            return;
        m_deviceState = props.value(u"State"_s).toUInt();
        m_activeConnection = path(props.value(u"ActiveConnection"_s));
        readActive(m_activeConnection);
        readAddresses(path(props.value(u"Ip4Config"_s)));
        getAll(this, device, wirelessInterface, [this, generation, device](const QVariantMap &wireless, bool) {
            if (generation != m_generation || device != m_device)
                return;
            m_activeAccessPoint = path(wireless.value(u"ActiveAccessPoint"_s));
            m_hardwareAddress = wireless.value(u"HwAddress"_s).toString();
            readAccessPoints(paths(wireless.value(u"AccessPoints"_s)));
        });
    });
}

// The name, the access point and the settings of the connection the device
// uses.
void Wifi::readActive(const QString &active)
{
    if (active.isEmpty()) {
        m_currentConnection.clear();
        m_activating.clear();
        m_activeSpecific.clear();
        return;
    }
    getAll(this, active, activeInterface, [this, active](const QVariantMap &props, bool) {
        if (active != m_activeConnection)
            return;
        m_activating = props.value(u"Id"_s).toString();
        m_activeSpecific = path(props.value(u"SpecificObject"_s));
        m_currentConnection = path(props.value(u"Connection"_s));
        if (!m_activeSpecific.isEmpty() && !m_accessPoints.contains(m_activeSpecific))
            readAccessPoint(m_activeSpecific);
        updateCurrent();
        updateNetworks();
        emitChanged();
    });
}

// The computer's address on the network: config is NetworkManager's object
// with it, "" for none.
void Wifi::readAddresses(const QString &config)
{
    m_addresses = config;
    if (config.isEmpty()) {
        setAddresses({});
        return;
    }
    getAll(this, config, addressesInterface, [this, config](const QVariantMap &props, bool) {
        if (config == m_addresses)
            setAddresses(props);
    });
}

void Wifi::setAddresses(const QVariantMap &config)
{
    m_address = addresses(config.value(u"AddressData"_s)).value(0);
    m_router = config.value(u"Gateway"_s).toString();
    m_dns = addresses(config.value(u"NameserverData"_s)).join(u", "_s);
    emitChanged();
}

void Wifi::readAccessPoints(const QStringList &list)
{
    const QSet<QString> wanted(list.cbegin(), list.cend());
    for (auto it = m_accessPoints.begin(); it != m_accessPoints.end();) {
        if (!wanted.contains(it.key()))
            it = m_accessPoints.erase(it);
        else
            ++it;
    }
    for (const QString &ap : list) {
        if (!m_accessPoints.contains(ap))
            readAccessPoint(ap);
    }
    const QString current = currentAccessPoint();
    if (!current.isEmpty() && !wanted.contains(current))
        readAccessPoint(current);
    updateCurrent();
    updateNetworks();
    emitChanged();
}

void Wifi::readAccessPoint(const QString &ap)
{
    const int generation = m_generation;
    getAll(this, ap, accessPointInterface, [this, generation, ap](const QVariantMap &props, bool ok) {
        if (generation != m_generation || !ok)
            return;
        m_accessPoints.insert(ap, accessPoint(props));
        updateCurrent();
        updateNetworks();
        if (ap == currentAccessPoint())
            emitChanged();
    });
}

void Wifi::readConnections()
{
    const int generation = m_generation;
    call(this, settingsPath, settingsInterface, u"ListConnections"_s, {},
         [this, generation](const QDBusMessage &reply) {
             if (generation != m_generation || reply.type() != QDBusMessage::ReplyMessage)
                 return;
             const QStringList list = paths(reply.arguments().value(0));
             const QSet<QString> wanted(list.cbegin(), list.cend());
             bool removed = false;
             for (auto it = m_saved.begin(); it != m_saved.end();) {
                 if (!wanted.contains(it.key())) {
                     it = m_saved.erase(it);
                     removed = true;
                 } else {
                     ++it;
                 }
             }
             for (const QString &connection : list) {
                 if (!m_saved.contains(connection))
                     readConnection(connection, generation);
             }
             if (removed) {
                 updateNetworks();
                 emitChanged();
             }
         });
}

void Wifi::readConnection(const QString &connection, int generation)
{
    call(this, connection, connectionInterface, u"GetSettings"_s, {},
         [this, generation, connection](const QDBusMessage &reply) {
             if (generation != m_generation || reply.type() != QDBusMessage::ReplyMessage)
                 return;
             NMSettings settings;
             reply.arguments().value(0).value<QDBusArgument>() >> settings;
             const QVariantMap wireless = settings.value(u"802-11-wireless"_s);
             const QString mode = wireless.value(u"mode"_s, u"infrastructure"_s).toString();
             if (settings.value(u"connection"_s).value(u"type"_s).toString() != u"802-11-wireless"_s
                 || mode != u"infrastructure"_s) {
                 if (m_saved.remove(connection)) {
                     updateNetworks();
                     emitChanged();
                 }
                 return;
             }
             // NetworkManager leaves autoconnect out when it is on.
             m_saved.insert(connection, {wireless.value(u"ssid"_s).toByteArray(),
                                         settings.value(u"connection"_s).value(u"id"_s).toString(),
                                         settings.value(u"connection"_s).value(u"autoconnect"_s, true).toBool()});
             updateNetworks();
             emitChanged();
         });
}

// Working out what to show -------------------------------------------------------

void Wifi::updateCurrent()
{
    QString current;
    const QString ap = currentAccessPoint();
    if (m_deviceState == StateActivated && !ap.isEmpty()) {
        current = QString::fromUtf8(m_accessPoints.value(ap).ssid);
        if (current.isEmpty())
            current = m_activating;
    }
    if (current != m_current) {
        m_current = current;
        qCDebug(lcSettings).noquote() << "wifi: joined to" << (current.isEmpty() ? u"nothing"_s : current);
        emitChanged();
    }
}

void Wifi::updateNetworks()
{
    QSet<QByteArray> knownNames;
    for (const Saved &saved : std::as_const(m_saved))
        knownNames.insert(saved.ssid);
    const QByteArray currentRaw = m_accessPoints.value(currentAccessPoint()).ssid;
    const QString joiningName = joining();
    QList<WifiNetworks::Row> rows;
    for (const Network &network : WifiLogic::networks(m_accessPoints.values())) {
        if (!m_current.isEmpty() && network.rawSsid == currentRaw)
            continue;
        rows.append({network, knownNames.contains(network.rawSsid), network.ssid == joiningName});
    }
    if (!m_enabled || m_device.isEmpty())
        rows.clear();
    const bool same = rows.size() == m_networks->rows().size()
                      && std::equal(rows.cbegin(), rows.cend(), m_networks->rows().cbegin());
    m_networks->update(rows);
    if (!same && lcSettings().isDebugEnabled()) {
        QStringList names;
        for (const auto &row : std::as_const(rows))
            names << row.network.ssid;
        qCDebug(lcSettings).noquote() << "wifi:" << names.size() << "networks:" << names.join(u", "_s);
    }
}

// Signals -------------------------------------------------------------------------

void Wifi::onPropertiesChanged(const QString &interface, const QVariantMap &changed, const QStringList &,
                               const QDBusMessage &message)
{
    const QString from = message.path();
    if (from == managerPath && interface == managerInterface) {
        bool update = false;
        if (changed.contains(u"WirelessEnabled"_s)) {
            m_enabled = changed.value(u"WirelessEnabled"_s).toBool();
            qCDebug(lcSettings) << "wifi:" << (m_enabled ? "on" : "off");
            update = true;
        }
        if (changed.contains(u"WirelessHardwareEnabled"_s)) {
            m_hardwareEnabled = changed.value(u"WirelessHardwareEnabled"_s).toBool();
            update = true;
        }
        if (update) {
            updateNetworks();
            emitChanged();
        }
        if (changed.contains(u"Devices"_s))
            pickDevice(paths(changed.value(u"Devices"_s)));
        return;
    }
    if (!m_device.isEmpty() && from == m_device) {
        if (interface == deviceInterface) {
            if (changed.contains(u"State"_s))
                m_deviceState = changed.value(u"State"_s).toUInt();
            if (changed.contains(u"ActiveConnection"_s)) {
                m_activeConnection = path(changed.value(u"ActiveConnection"_s));
                readActive(m_activeConnection);
            }
            if (changed.contains(u"Ip4Config"_s))
                readAddresses(path(changed.value(u"Ip4Config"_s)));
            updateCurrent();
            updateNetworks();
            emitChanged();
        } else if (interface == wirelessInterface) {
            if (changed.contains(u"ActiveAccessPoint"_s)) {
                m_activeAccessPoint = path(changed.value(u"ActiveAccessPoint"_s));
                if (!m_activeAccessPoint.isEmpty() && !m_accessPoints.contains(m_activeAccessPoint))
                    readAccessPoint(m_activeAccessPoint);
                updateCurrent();
                updateNetworks();
            }
            if (changed.contains(u"AccessPoints"_s))
                readAccessPoints(paths(changed.value(u"AccessPoints"_s)));
            if (changed.contains(u"HwAddress"_s)) {
                m_hardwareAddress = changed.value(u"HwAddress"_s).toString();
                emitChanged();
            }
            if (changed.contains(u"LastScan"_s) && m_scanning) {
                m_scanning = false;
                m_scanDone.stop();
                emitChanged();
            }
        }
        return;
    }
    if (interface == accessPointInterface && m_accessPoints.contains(from)) {
        AccessPoint &ap = m_accessPoints[from];
        if (changed.contains(u"Strength"_s))
            ap.strength = changed.value(u"Strength"_s).toInt();
        if (changed.contains(u"Ssid"_s))
            ap.ssid = changed.value(u"Ssid"_s).toByteArray();
        if (changed.contains(u"Frequency"_s))
            ap.frequency = changed.value(u"Frequency"_s).toUInt();
        updateCurrent();
        updateNetworks();
        if (from == currentAccessPoint())
            emitChanged();
        return;
    }
    if (interface == addressesInterface && from == m_addresses) {
        // Not all of them may have changed.
        readAddresses(from);
        return;
    }
    if (from == settingsPath && interface == settingsInterface && changed.contains(u"Connections"_s))
        readConnections();
}

void Wifi::onDeviceAdded(const QDBusMessage &)
{
    readManager();
}

void Wifi::onAccessPointAdded(const QDBusMessage &message)
{
    if (message.path() != m_device || message.arguments().isEmpty())
        return;
    const QString ap = message.arguments().constFirst().value<QDBusObjectPath>().path();
    if (!m_accessPoints.contains(ap))
        readAccessPoint(ap);
}

void Wifi::onAccessPointRemoved(const QDBusMessage &message)
{
    if (message.path() != m_device || message.arguments().isEmpty())
        return;
    if (m_accessPoints.remove(message.arguments().constFirst().value<QDBusObjectPath>().path())) {
        updateCurrent();
        updateNetworks();
    }
}

void Wifi::onStateChanged(uint state, uint, uint reason)
{
    m_deviceState = state;
    if (m_attempt) {
        if (state == StateActivated)
            endAttempt(true, reason);
        else if (state == StateFailed)
            endAttempt(false, reason);
    }
    updateCurrent();
    updateNetworks();
    emitChanged();
}

void Wifi::onConnectionsChanged()
{
    readConnections();
}

void Wifi::onConnectionUpdated(const QDBusMessage &message)
{
    if (m_saved.contains(message.path()))
        readConnection(message.path(), m_generation);
}

// Asking NetworkManager -------------------------------------------------------------

void Wifi::setEnabled(bool enabled)
{
    if (enabled == m_enabled)
        return;
    qCDebug(lcSettings) << "wifi: turning" << (enabled ? "on" : "off");
    // Shown at once; NetworkManager's word puts it right.
    m_enabled = enabled;
    updateNetworks();
    emitChanged();
    call(this, managerPath, propertiesInterface, u"Set"_s,
         {managerInterface, u"WirelessEnabled"_s, QVariant::fromValue(QDBusVariant(enabled))},
         [this, enabled](const QDBusMessage &reply) {
             if (reply.type() == QDBusMessage::ReplyMessage)
                 return;
             qCWarning(lcSettings).noquote() << "wifi: NetworkManager did not turn Wi-Fi" << (enabled ? "on:" : "off:")
                                             << reply.errorMessage();
             Q_EMIT failed({}, errorText(reply));
             readManager();
         });
}

void Wifi::scan()
{
    if (m_device.isEmpty() || !m_enabled)
        return;
    m_scanning = true;
    m_scanDone.start();
    emitChanged();
    call(this, m_device, wirelessInterface, u"RequestScan"_s, {QVariantMap()}, [this](const QDBusMessage &reply) {
        // NetworkManager turns down scans too close together: the last
        // one's results stand.
        if (reply.type() == QDBusMessage::ErrorMessage) {
            qCDebug(lcSettings).noquote() << "wifi: no scan:" << reply.errorMessage();
            m_scanning = false;
            m_scanDone.stop();
            emitChanged();
        }
    });
}

QString Wifi::passwordProblem(const QString &security, const QString &password) const
{
    return WifiLogic::passwordProblem(security, password);
}

QString Wifi::securityOf(const QString &ssid) const
{
    for (const auto &row : m_networks->rows()) {
        if (row.network.ssid == ssid)
            return row.network.security;
    }
    if (ssid == m_current)
        return currentSecurity();
    return {};
}

QStringList Wifi::savedPaths(const QString &ssid) const
{
    QStringList list;
    const QByteArray raw = ssid.toUtf8();
    for (auto it = m_saved.cbegin(); it != m_saved.cend(); ++it) {
        if (it->ssid == raw)
            list << it.key();
    }
    list.sort();
    return list;
}

// The strongest access point with the name.
QString Wifi::accessPointFor(const QString &ssid) const
{
    const QByteArray raw = ssid.toUtf8();
    QString best;
    int strength = -1;
    for (auto it = m_accessPoints.cbegin(); it != m_accessPoints.cend(); ++it) {
        if (it->ssid == raw && it->strength > strength) {
            best = it.key();
            strength = it->strength;
        }
    }
    return best;
}

void Wifi::join(const QString &ssid, const QString &password)
{
    if (m_device.isEmpty())
        return;
    const QString security = securityOf(ssid);
    if (!supported(security)) {
        Q_EMIT failed(ssid, security == u"wep"_s
                                ? u"“%1” uses WEP, an old kind of security that mFruit OS does not join."_s.arg(ssid)
                                : u"“%1” needs a user name as well as a password, which Settings cannot ask for yet."_s
                                      .arg(ssid));
        return;
    }
    const QStringList saved = savedPaths(ssid);
    if (!saved.isEmpty() && password.isEmpty()) {
        qCDebug(lcSettings).noquote() << "wifi: joining" << ssid << "as before";
        startAttempt({ssid, security, saved.constFirst(), {}, false});
        call(this, managerPath, managerInterface, u"ActivateConnection"_s,
             pathArguments({saved.constFirst(), m_device, accessPointFor(ssid)}),
             [this, ssid](const QDBusMessage &reply) {
                 if (reply.type() != QDBusMessage::ReplyMessage) {
                     callFailed(ssid, u"join"_s, reply);
                     return;
                 }
                 if (m_attempt && m_attempt->ssid == ssid)
                     m_attempt->active = path(reply.arguments().value(0));
             });
        return;
    }
    if (needsPassword(security) && password.isEmpty()) {
        qCDebug(lcSettings).noquote() << "wifi: asking for the password of" << ssid;
        Q_EMIT passwordNeeded(ssid, security, false);
        return;
    }
    const QString problem = WifiLogic::passwordProblem(security, password);
    if (!problem.isEmpty()) {
        Q_EMIT failed(ssid, problem);
        return;
    }
    joinNew(ssid, security, password, false);
}

void Wifi::joinHidden(const QString &ssid, const QString &security, const QString &password)
{
    if (m_device.isEmpty() || ssid.isEmpty())
        return;
    if (security != u"open"_s && security != u"psk"_s && security != u"sae"_s) {
        Q_EMIT failed(ssid, u"Settings cannot join a network secured so."_s);
        return;
    }
    const QString problem = WifiLogic::passwordProblem(security, password);
    if (!problem.isEmpty()) {
        Q_EMIT failed(ssid, problem);
        return;
    }
    joinNew(ssid, security, password, true);
}

// Asks polkit whether the person may add the network, then joins it.
void Wifi::joinNew(const QString &ssid, const QString &security, const QString &password, bool hidden)
{
    if (!m_asking.isEmpty())
        return;
    m_asking = ssid;
    updateNetworks();
    emitChanged();
    PolkitAsk::ask(this, changeNetworks, [this, ssid, security, password, hidden](PolkitAsk::Answer answer) {
        m_asking.clear();
        if (answer == PolkitAsk::Answer::Allowed && !m_device.isEmpty()) {
            // A new password for a network joined before: the old connection goes.
            if (!hidden) {
                for (const QString &old : savedPaths(ssid))
                    deleteConnection(old);
            }
            addAndActivate(ssid, connectionSettings(ssid.toUtf8(), security, password, hidden), security,
                           hidden ? QString() : accessPointFor(ssid));
            return;
        }
        updateNetworks();
        emitChanged();
        if (answer == PolkitAsk::Answer::Denied)
            Q_EMIT failed(ssid, notAdministrator);
    });
}

void Wifi::addAndActivate(const QString &ssid, const NMSettings &settings, const QString &security,
                          const QString &accessPoint)
{
    qCDebug(lcSettings).noquote() << "wifi: joining" << ssid << u"for the first time (%1)"_s.arg(security);
    startAttempt({ssid, security, {}, {}, true});
    call(this, managerPath, managerInterface, u"AddAndActivateConnection"_s,
         {QVariant::fromValue(settings), QVariant::fromValue(QDBusObjectPath(m_device)),
          QVariant::fromValue(QDBusObjectPath(accessPoint.isEmpty() ? u"/"_s : accessPoint))},
         [this, ssid](const QDBusMessage &reply) {
             if (reply.type() != QDBusMessage::ReplyMessage) {
                 callFailed(ssid, u"join"_s, reply);
                 return;
             }
             const QString connection = path(reply.arguments().value(0));
             if (!m_attempt || m_attempt->ssid != ssid) {
                 if (m_failedNew == ssid && !connection.isEmpty())
                     deleteConnection(connection);
                 m_failedNew.clear();
                 return;
             }
             m_attempt->connection = connection;
             m_attempt->active = path(reply.arguments().value(1));
             // Activated before the reply came (as a stand-in may).
             if (m_deviceState == StateActivated && m_activeConnection == m_attempt->active)
                 endAttempt(true, 0);
         });
}

void Wifi::startAttempt(const Attempt &attempt)
{
    m_attempt = attempt;
    updateNetworks();
    emitChanged();
}

void Wifi::endAttempt(bool ok, uint reason)
{
    if (!m_attempt)
        return;
    const Attempt attempt = *m_attempt;
    // Another connection's state, not this one's.
    if (!attempt.active.isEmpty() && !m_activeConnection.isEmpty() && m_activeConnection != attempt.active && ok)
        return;
    m_attempt.reset();
    if (ok) {
        qCDebug(lcSettings).noquote() << "wifi: joined" << attempt.ssid;
        Q_EMIT joined(attempt.ssid);
    } else {
        qCDebug(lcSettings).noquote() << "wifi: could not join" << attempt.ssid << "- reason" << reason;
        // A network not joined is not kept.
        if (attempt.created && !attempt.connection.isEmpty())
            deleteConnection(attempt.connection);
        else if (attempt.created)
            m_failedNew = attempt.ssid;
        if (wrongPassword(reason) && needsPassword(attempt.security))
            Q_EMIT passwordNeeded(attempt.ssid, attempt.security, true);
        else
            Q_EMIT failed(attempt.ssid, failureMessage(reason));
    }
    updateNetworks();
    emitChanged();
}

void Wifi::forget(const QString &ssid)
{
    PolkitAsk::ask(this, changeNetworks, [this, ssid](PolkitAsk::Answer answer) {
        if (answer == PolkitAsk::Answer::Allowed) {
            const QStringList saved = savedPaths(ssid);
            qCDebug(lcSettings).noquote() << "wifi: forgetting" << ssid << "(" << saved.size() << "connection(s))";
            for (const QString &connection : saved)
                deleteConnection(connection);
        } else if (answer == PolkitAsk::Answer::Denied) {
            Q_EMIT failed({}, notAdministrator);
        }
    });
}

void Wifi::setAutoJoin(bool on)
{
    const QString connection = m_currentConnection;
    const auto saved = m_saved.find(connection);
    if (saved == m_saved.end() || saved->autoJoin == on)
        return;
    // Shown at once; the connection's settings put it right.
    saved->autoJoin = on;
    emitChanged();
    PolkitAsk::ask(this, changeNetworks, [this, connection, on](PolkitAsk::Answer answer) {
        if (answer == PolkitAsk::Answer::Allowed) {
            writeAutoJoin(connection, on);
            return;
        }
        readConnection(connection, m_generation);
        if (answer == PolkitAsk::Answer::Denied)
            Q_EMIT failed({}, notAdministrator);
    });
}

// NetworkManager takes all of a connection's settings at once: the ones it
// has, with this one changed. It does not give the password, and keeps the
// one it has when none comes back.
void Wifi::writeAutoJoin(const QString &connection, bool on)
{
    const auto failedToWrite = [this, connection](const QDBusMessage &reply) {
        qCWarning(lcSettings).noquote() << "wifi: could not change" << connection << "-" << reply.errorMessage();
        readConnection(connection, m_generation);
        Q_EMIT failed({}, errorText(reply));
    };
    call(this, connection, connectionInterface, u"GetSettings"_s, {},
         [this, connection, on, failedToWrite](const QDBusMessage &reply) {
             if (reply.type() != QDBusMessage::ReplyMessage) {
                 failedToWrite(reply);
                 return;
             }
             NMSettings settings;
             reply.arguments().value(0).value<QDBusArgument>() >> settings;
             settings[u"connection"_s].insert(u"autoconnect"_s, on);
             qCDebug(lcSettings).noquote() << "wifi: auto-join" << (on ? "on:" : "off:")
                                           << settings.value(u"connection"_s).value(u"id"_s).toString();
             call(this, connection, connectionInterface, u"Update"_s, {QVariant::fromValue(settings)},
                  [failedToWrite](const QDBusMessage &updated) {
                      if (updated.type() != QDBusMessage::ReplyMessage)
                          failedToWrite(updated);
                  });
         });
}

void Wifi::deleteConnection(const QString &connection)
{
    call(this, connection, connectionInterface, u"Delete"_s, {}, [this, connection](const QDBusMessage &reply) {
        if (reply.type() == QDBusMessage::ReplyMessage) {
            if (m_saved.remove(connection)) {
                updateNetworks();
                emitChanged();
            }
            return;
        }
        qCWarning(lcSettings).noquote() << "wifi: could not delete" << connection << "-" << reply.errorMessage();
        Q_EMIT failed({}, errorText(reply));
    });
}

void Wifi::callFailed(const QString &ssid, const QString &what, const QDBusMessage &reply)
{
    qCWarning(lcSettings).noquote() << "wifi: could not" << what << ssid << "-" << reply.errorName()
                                    << reply.errorMessage();
    if (m_attempt && m_attempt->ssid == ssid)
        m_attempt.reset();
    updateNetworks();
    emitChanged();
    Q_EMIT failed(ssid, errorText(reply));
}
