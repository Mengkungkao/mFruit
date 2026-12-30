#include "bluetooth.h"
#include "bluetoothagent.h"
#include "logging.h"
#include "rfkill.h"

#include <QDBusArgument>
#include <QDBusConnection>
#include <QDBusMetaType>
#include <QDBusObjectPath>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QDBusServiceWatcher>
#include <QDBusVariant>
#include <QMap>
#include <algorithm>

using namespace Qt::StringLiterals;
using BluetoothLogic::Device;

using BluezInterfaceMap = QMap<QString, QVariantMap>;
using BluezObjectMap = QMap<QDBusObjectPath, BluezInterfaceMap>;

namespace {
const QString service = u"org.bluez"_s;
const QString managerPath = u"/org/bluez"_s;
const QString adapterInterface = u"org.bluez.Adapter1"_s;
const QString deviceInterface = u"org.bluez.Device1"_s;
const QString batteryInterface = u"org.bluez.Battery1"_s;
const QString transportInterface = u"org.bluez.MediaTransport1"_s;
const QString agentManagerInterface = u"org.bluez.AgentManager1"_s;
const QString objectManagerInterface = u"org.freedesktop.DBus.ObjectManager"_s;
const QString propertiesInterface = u"org.freedesktop.DBus.Properties"_s;

// The person may have to find a code and type it.
constexpr int pairTimeout = 120000;
constexpr int connectTimeout = 60000;
constexpr int defaultTimeout = 25000;
// Some keyboards drop the link once they are paired, and are back soon after.
constexpr int reconnectDelay = 2000;
// How long BlueZ may take to see that rfkill's block has gone.
constexpr int unblockTimeout = 3000;
// How long a search goes on that disturbs a speaker's sound: once through all
// channels, which takes BlueZ a little over ten seconds, and a moment for the
// names. BlueZ rests for five seconds then, and would start again.
constexpr int oneSearch = 12000;
// BlueZ may not be ready to search right after an adapter turned on.
constexpr int discoveryRetryInterval = 2000;

QDBusConnection bus()
{
    return QDBusConnection::systemBus();
}

bool failedReply(const QDBusMessage &reply)
{
    return reply.type() != QDBusMessage::ReplyMessage;
}

// Calls a method of BlueZ's and hands the reply (or the error) to done,
// unless context has gone.
template<typename Done>
void call(QObject *context, const QString &path, const QString &interface, const QString &method,
          const QVariantList &arguments, int timeout, Done done)
{
    QDBusMessage message = QDBusMessage::createMethodCall(service, path, interface, method);
    message.setArguments(arguments);
    auto *watcher = new QDBusPendingCallWatcher(bus().asyncCall(message, timeout), context);
    QObject::connect(watcher, &QDBusPendingCallWatcher::finished, context, [watcher, done] {
        watcher->deleteLater();
        done(watcher->reply());
    });
}

QVariant objectPath(const QString &path)
{
    return QVariant::fromValue(QDBusObjectPath(path));
}

// BlueZ's PowerState for an adapter that rfkill blocks.
bool blocked(const QVariantMap &adapter)
{
    return adapter.value(u"PowerState"_s).toString() == u"off-blocked"_s;
}

int percentage(const QVariantMap &battery)
{
    return battery.value(u"Percentage"_s, -1).toInt();
}

bool lessByName(const Device &a, const Device &b)
{
    const int order = QString::compare(a.name, b.name, Qt::CaseInsensitive);
    return order != 0 ? order < 0 : a.path < b.path;
}
} // namespace

// BluetoothDevices -------------------------------------------------------------

int BluetoothDevices::rowCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : static_cast<int>(m_rows.size());
}

QVariant BluetoothDevices::data(const QModelIndex &index, int role) const
{
    if (!checkIndex(index, CheckIndexOption::IndexIsValid | CheckIndexOption::ParentIsInvalid))
        return {};
    const Row &row = m_rows.at(index.row());
    switch (role) {
    case Qt::DisplayRole:
    case NameRole:
        return row.device.name;
    case PathRole:
        return row.device.path;
    case StatusRole:
        return BluetoothLogic::status(row.device, row.doing);
    case ConnectedRole:
        return row.device.connected;
    case BatteryRole:
        return row.device.battery;
    case BusyRole:
        return !row.doing.isEmpty();
    default:
        return {};
    }
}

QHash<int, QByteArray> BluetoothDevices::roleNames() const
{
    return {{PathRole, "path"},           {NameRole, "name"},       {StatusRole, "status"},
            {ConnectedRole, "connected"}, {BatteryRole, "battery"}, {BusyRole, "busy"}};
}

void BluetoothDevices::update(QList<Row> rows)
{
    std::sort(rows.begin(), rows.end(), [](const Row &a, const Row &b) { return lessByName(a.device, b.device); });
    const qsizetype before = m_rows.size();
    // The rows that went, or whose new name puts them elsewhere.
    for (qsizetype i = m_rows.size() - 1; i >= 0; --i) {
        const bool stays = std::any_of(rows.cbegin(), rows.cend(), [&](const Row &row) {
            return row.device.path == m_rows[i].device.path && row.device.name == m_rows[i].device.name;
        });
        if (!stays) {
            beginRemoveRows({}, int(i), int(i));
            m_rows.removeAt(i);
            endRemoveRows();
        }
    }
    // What is left is in the new order: change it, and put in the new ones.
    for (qsizetype i = 0; i < rows.size(); ++i) {
        if (i < m_rows.size() && m_rows[i].device.path == rows[i].device.path) {
            if (!(m_rows[i] == rows[i])) {
                m_rows[i] = rows[i];
                Q_EMIT dataChanged(index(int(i)), index(int(i)));
            }
        } else {
            beginInsertRows({}, int(i), int(i));
            m_rows.insert(i, rows[i]);
            endInsertRows();
        }
    }
    if (m_rows.size() != before)
        Q_EMIT countChanged();
}

// Bluetooth ----------------------------------------------------------------------

Bluetooth::Bluetooth(QObject *parent)
    : QObject(parent)
    , m_watcher(new QDBusServiceWatcher(service, bus(), QDBusServiceWatcher::WatchForOwnerChange, this))
    , m_agent(new BluetoothAgent(this))
    , m_paired(new BluetoothDevices(this))
    , m_nearby(new BluetoothDevices(this))
{
    qDBusRegisterMetaType<BluezInterfaceMap>();
    qDBusRegisterMetaType<BluezObjectMap>();
    connect(m_watcher, &QDBusServiceWatcher::serviceOwnerChanged, this,
            [this](const QString &, const QString &, const QString &owner) { ownerChanged(owner); });
    bus().connect(service, u"/"_s, objectManagerInterface, u"InterfacesAdded"_s, this,
                  SLOT(onInterfacesAdded(QDBusMessage)));
    bus().connect(service, u"/"_s, objectManagerInterface, u"InterfacesRemoved"_s, this,
                  SLOT(onInterfacesRemoved(QDBusMessage)));
    // Every object of BlueZ's: no path.
    bus().connect(service, {}, propertiesInterface, u"PropertiesChanged"_s, this,
                  SLOT(onPropertiesChanged(QString, QVariantMap, QStringList, QDBusMessage)));

    connect(m_agent, &BluetoothAgent::codeShown, this, [this](const QString &code, int typed) {
        m_question = true;
        Q_EMIT codeShown(m_pairing->name, code, typed);
    });
    connect(m_agent, &BluetoothAgent::codeToCompare, this, [this](const QString &code) {
        m_question = true;
        Q_EMIT codeToCompare(m_pairing->name, code);
    });
    connect(m_agent, &BluetoothAgent::pinNeeded, this, [this](bool number) {
        m_question = true;
        Q_EMIT pinNeeded(m_pairing->name, number);
    });
    connect(m_agent, &BluetoothAgent::questionOver, this, &Bluetooth::endQuestion);

    m_unblockWait.setSingleShot(true);
    m_unblockWait.setInterval(unblockTimeout);
    connect(&m_unblockWait, &QTimer::timeout, this, [this] {
        qCWarning(lcSettings) << "bluetooth: still blocked after rfkill unblocked it";
        m_unblocking.clear();
        turned();
        Q_EMIT failed({}, u"power"_s, u"A switch on this computer keeps Bluetooth off."_s);
    });
    m_discoveryRetry.setSingleShot(true);
    m_discoveryRetry.setInterval(discoveryRetryInterval);
    connect(&m_discoveryRetry, &QTimer::timeout, this, &Bluetooth::updateDiscovery);
    m_searchTime.setSingleShot(true);
    m_searchTime.setInterval(oneSearch);
    connect(&m_searchTime, &QTimer::timeout, this, &Bluetooth::updateDiscovery);
    readAll();
}

// What BlueZ has -------------------------------------------------------------------

void Bluetooth::ownerChanged(const QString &owner)
{
    qCDebug(lcSettings) << "bluetooth: BlueZ" << (owner.isEmpty() ? "stopped" : "started");
    forgetAll();
    if (!owner.isEmpty())
        readAll();
}

void Bluetooth::forgetAll()
{
    ++m_generation;
    m_available = false;
    m_adapters.clear();
    m_devices.clear();
    m_batteries.clear();
    m_transports.clear();
    m_searchTime.stop();
    m_turning.reset();
    m_turnsLeft = 0;
    m_unblocking.clear();
    m_unblockWait.stop();
    m_discoveryOn.clear();
    m_discoveryAsked = false;
    m_discoveryRetry.stop();
    m_agent->setBluez({});
    if (m_pairing)
        endPairing(u"org.freedesktop.DBus.Error.ServiceUnknown"_s, {});
    m_doing.clear();
    update();
}

void Bluetooth::readAll()
{
    const int generation = ++m_generation;
    // BlueZ's own name on the bus: only it may ask the agent.
    QDBusMessage owner = QDBusMessage::createMethodCall(u"org.freedesktop.DBus"_s, u"/org/freedesktop/DBus"_s,
                                                        u"org.freedesktop.DBus"_s, u"GetNameOwner"_s);
    owner << service;
    auto *watcher = new QDBusPendingCallWatcher(bus().asyncCall(owner), this);
    connect(watcher, &QDBusPendingCallWatcher::finished, this, [this, watcher, generation] {
        watcher->deleteLater();
        const QDBusPendingReply<QString> reply = *watcher;
        if (generation == m_generation && reply.isValid())
            m_agent->setBluez(reply.value());
    });
    call(this, u"/"_s, objectManagerInterface, u"GetManagedObjects"_s, {}, defaultTimeout,
         [this, generation](const QDBusMessage &message) {
             if (generation != m_generation)
                 return;
             const QDBusPendingReply<BluezObjectMap> reply = message;
             if (!reply.isValid()) {
                 qCDebug(lcSettings).noquote() << "bluetooth: no BlueZ:" << reply.error().message();
                 return;
             }
             m_available = true;
             const BluezObjectMap objects = reply.value();
             for (auto it = objects.cbegin(); it != objects.cend(); ++it) {
                 const QString path = it.key().path();
                 if (it->contains(adapterInterface))
                     m_adapters.insert(path, it->value(adapterInterface));
                 if (it->contains(deviceInterface))
                     m_devices.insert(path, it->value(deviceInterface));
                 if (it->contains(batteryInterface))
                     m_batteries.insert(path, percentage(it->value(batteryInterface)));
                 if (it->contains(transportInterface))
                     m_transports.insert(path);
             }
             update();
         });
}

void Bluetooth::onInterfacesAdded(const QDBusMessage &message)
{
    // Until the first answer, GetManagedObjects will have it.
    if (!m_available || message.arguments().size() < 2)
        return;
    const QString path = message.arguments().at(0).value<QDBusObjectPath>().path();
    BluezInterfaceMap interfaces;
    message.arguments().at(1).value<QDBusArgument>() >> interfaces;
    if (interfaces.contains(adapterInterface))
        m_adapters.insert(path, interfaces.value(adapterInterface));
    if (interfaces.contains(deviceInterface))
        m_devices.insert(path, interfaces.value(deviceInterface));
    if (interfaces.contains(batteryInterface))
        m_batteries.insert(path, percentage(interfaces.value(batteryInterface)));
    if (interfaces.contains(transportInterface))
        m_transports.insert(path);
    update();
}

void Bluetooth::onInterfacesRemoved(const QDBusMessage &message)
{
    if (!m_available || message.arguments().size() < 2)
        return;
    const QString path = message.arguments().at(0).value<QDBusObjectPath>().path();
    const QStringList interfaces = message.arguments().at(1).toStringList();
    if (interfaces.contains(adapterInterface))
        m_adapters.remove(path);
    if (interfaces.contains(deviceInterface))
        m_devices.remove(path);
    if (interfaces.contains(batteryInterface))
        m_batteries.remove(path);
    if (interfaces.contains(transportInterface))
        m_transports.remove(path);
    if (m_unblocking.remove(path))
        turned();
    update();
}

void Bluetooth::onPropertiesChanged(const QString &interface, const QVariantMap &changed, const QStringList &,
                                    const QDBusMessage &message)
{
    // The ones used here: the signal strength alone changes many times a
    // second while BlueZ looks for devices.
    static const QStringList used{u"Powered"_s, u"PowerState"_s, u"Name"_s,      u"Alias"_s,
                                  u"Paired"_s,  u"Connected"_s,  u"Percentage"_s};
    if (!std::any_of(used.cbegin(), used.cend(), [&](const QString &name) { return changed.contains(name); }))
        return;
    const QString path = message.path();
    if (interface == batteryInterface && m_batteries.contains(path)) {
        m_batteries[path] = percentage(changed);
    } else if (interface == adapterInterface && m_adapters.contains(path)) {
        m_adapters[path].insert(changed);
        powerUnblocked();
    } else if (interface == deviceInterface && m_devices.contains(path)) {
        m_devices[path].insert(changed);
    } else {
        return;
    }
    update();
}

bool Bluetooth::adapterOn(const QString &path) const
{
    return m_adapters.value(path).value(u"Powered"_s).toBool();
}

QString Bluetooth::adapter() const
{
    QStringList paths = m_adapters.keys();
    paths.sort();
    const auto on = std::find_if(paths.cbegin(), paths.cend(), [this](const QString &path) { return adapterOn(path); });
    return on != paths.cend() ? *on : paths.value(0);
}

Device Bluetooth::deviceAt(const QString &path) const
{
    return BluetoothLogic::device(path, m_devices.value(path), m_batteries.value(path, -1));
}

bool Bluetooth::powered() const
{
    return m_turning.value_or(adapterOn(adapter()));
}

QString Bluetooth::summary() const
{
    QList<Device> devices;
    for (auto it = m_devices.cbegin(); it != m_devices.cend(); ++it)
        devices << deviceAt(it.key());
    std::sort(devices.begin(), devices.end(), lessByName);
    return BluetoothLogic::summary(hasAdapter(), powered(), devices);
}

void Bluetooth::update()
{
    const QString used = adapter();
    QList<BluetoothDevices::Row> paired;
    QList<BluetoothDevices::Row> nearby;
    qsizetype connected = 0;
    for (auto it = m_devices.cbegin(); it != m_devices.cend(); ++it) {
        const Device device = deviceAt(it.key());
        connected += device.connected ? 1 : 0;
        if (device.paired)
            paired << BluetoothDevices::Row{device, m_doing.value(device.path)};
        else if (device.named && powered() && device.path.startsWith(used + u'/'))
            nearby << BluetoothDevices::Row{device, m_doing.value(device.path)};
    }
    m_paired->update(paired);
    m_nearby->update(nearby);
    // How many, not which: the nearby ones are other people's.
    const QString line = u"%1, %2 paired, %3 connected, %4 nearby%5"_s
                             .arg(!m_available     ? u"no BlueZ"_s
                                  : !hasAdapter() ? u"no adapter"_s
                                  : powered()     ? u"on"_s
                                                  : u"off"_s)
                             .arg(paired.size())
                             .arg(connected)
                             .arg(nearby.size())
                             .arg(discovering() ? u", searching"_s : QString())
        + (searchDisturbs() ? u", with sound"_s : QString());
    if (line != m_logged) {
        m_logged = line;
        qCDebug(lcSettings).noquote() << "bluetooth:" << line;
    }
    Q_EMIT changed();
    updateDiscovery();
}

QString Bluetooth::searchDisturbsWhat() const
{
    // A device's sound is an object below the device's own.
    QStringList names;
    for (auto it = m_devices.cbegin(); it != m_devices.cend(); ++it) {
        const QString below = it.key() + u'/';
        if (std::any_of(m_transports.cbegin(), m_transports.cend(),
                        [&](const QString &path) { return path.startsWith(below); }))
            names << deviceAt(it.key()).name;
    }
    names.removeAll(QString());
    names.sort(Qt::CaseInsensitive);
    return names.join(u" and "_s);
}

QVariantMap Bluetooth::device(const QString &path) const
{
    if (!m_devices.contains(path))
        return {};
    const Device device = deviceAt(path);
    const QString doing = m_doing.value(path);
    return {{u"path"_s, path},
            {u"name"_s, device.name},
            {u"status"_s, BluetoothLogic::status(device, doing)},
            {u"paired"_s, device.paired},
            {u"connected"_s, device.connected},
            {u"battery"_s, device.battery},
            {u"busy"_s, !doing.isEmpty()}};
}

void Bluetooth::setDoing(const QString &path, const QString &doing)
{
    if (doing.isEmpty())
        m_doing.remove(path);
    else
        m_doing.insert(path, doing);
    update();
}

// On and off ---------------------------------------------------------------------------

void Bluetooth::setPowered(bool powered)
{
    if (!hasAdapter() || powered == this->powered())
        return;
    qCDebug(lcSettings) << "bluetooth: turning" << (powered ? "on" : "off");
    m_unblocking.clear();
    m_unblockWait.stop();
    // Shown at once; what BlueZ says puts it right.
    m_turning = powered;
    // While BlueZ still does the last change, its answer brings this one.
    if (m_turnsLeft > 0)
        update();
    else
        turnAdapters(powered);
}

void Bluetooth::turnAdapters(bool powered)
{
    const QStringList paths = m_adapters.keys();
    for (const QString &path : paths) {
        if (powered && blocked(m_adapters.value(path)))
            m_unblocking.insert(path);
        else if (adapterOn(path) != powered)
            setAdapterPowered(path, powered);
    }
    QString problem;
    if (!m_unblocking.isEmpty()) {
        // rfkill blocks it, and BlueZ cannot turn it on until that is
        // lifted. BlueZ's PropertiesChanged says when it is.
        problem = rfkill::unblock(rfkill::Bluetooth);
        if (problem.isEmpty())
            m_unblockWait.start();
        else
            m_unblocking.clear();
    }
    turned();
    update();
    if (!problem.isEmpty()) {
        qCWarning(lcSettings).noquote() << "bluetooth: rfkill did not unblock it:" << problem;
        Q_EMIT failed({}, u"power"_s, u"Bluetooth is blocked, and Settings could not unblock it."_s);
    }
}

void Bluetooth::powerUnblocked()
{
    const QSet<QString> waiting = m_unblocking;
    for (const QString &path : waiting) {
        if (blocked(m_adapters.value(path)))
            continue;
        m_unblocking.remove(path);
        setAdapterPowered(path, true);
    }
    if (m_unblocking.isEmpty())
        m_unblockWait.stop();
}

void Bluetooth::setAdapterPowered(const QString &path, bool powered)
{
    ++m_turnsLeft;
    const int generation = m_generation;
    call(this, path, propertiesInterface, u"Set"_s,
         {adapterInterface, u"Powered"_s, QVariant::fromValue(QDBusVariant(powered))}, defaultTimeout,
         [this, path, powered, generation](const QDBusMessage &reply) {
             if (generation != m_generation)
                 return;
             --m_turnsLeft;
             // BlueZ answers before it says that the property changed.
             if (!failedReply(reply) && m_adapters.contains(path))
                 m_adapters[path].insert(u"Powered"_s, powered);
             // The switch was moved again meanwhile.
             if (!failedReply(reply) && m_turnsLeft == 0 && m_turning && *m_turning != powered)
                 turnAdapters(*m_turning);
             else
                 turned();
             update();
             if (!failedReply(reply))
                 return;
             qCWarning(lcSettings).noquote() << "bluetooth: BlueZ did not turn" << path << (powered ? "on:" : "off:")
                                             << reply.errorName() << reply.errorMessage();
             Q_EMIT failed({}, u"power"_s, u"Bluetooth did not turn %1. Try again."_s.arg(powered ? u"on"_s : u"off"_s));
         });
}

void Bluetooth::turned()
{
    if (m_turnsLeft == 0 && m_unblocking.isEmpty() && m_turning) {
        m_unblockWait.stop();
        m_turning.reset();
        update();
    }
}

// The search -----------------------------------------------------------------------------

void Bluetooth::setActive(bool active)
{
    if (active == m_active)
        return;
    m_active = active;
    Q_EMIT activeChanged();
    if (!active) {
        m_searchTime.stop();
        cancelPairing();
    }
    updateDiscovery();
}

void Bluetooth::search()
{
    if (!m_active)
        return;
    qCDebug(lcSettings) << "bluetooth: searching for a while";
    m_searchTime.start();
    updateDiscovery();
}

void Bluetooth::updateDiscovery()
{
    // Its answer comes back here.
    if (m_discoveryAsked)
        return;
    // An adapter that went took its search with it.
    if (!m_discoveryOn.isEmpty() && !m_adapters.contains(m_discoveryOn))
        m_discoveryOn.clear();
    const QString used = adapter();
    const bool may = !searchDisturbs() || m_searchTime.isActive();
    // powered() is false from the moment that it is being turned off.
    const bool on = powered() && adapterOn(used);
    const QString wanted = m_active && may && !busy() && on ? used : QString();
    const bool start = m_discoveryOn.isEmpty();
    if (wanted == m_discoveryOn || (start && m_discoveryRetry.isActive())) {
        pairWhenReady();
        return;
    }
    m_discoveryAsked = true;
    const QString path = start ? wanted : m_discoveryOn;
    const int generation = m_generation;
    call(this, path, adapterInterface, start ? u"StartDiscovery"_s : u"StopDiscovery"_s, {}, defaultTimeout,
         [this, path, start, generation](const QDBusMessage &reply) {
             if (generation != m_generation)
                 return;
             m_discoveryAsked = false;
             if (!start) {
                 // It may have stopped by itself, as when the adapter turns off.
                 m_discoveryOn.clear();
             } else if (!failedReply(reply) || reply.errorName() == u"org.bluez.Error.InProgress"_s) {
                 m_discoveryOn = path;
             } else {
                 qCDebug(lcSettings).noquote() << "bluetooth: cannot search yet:" << reply.errorMessage();
                 m_discoveryRetry.start();
             }
             update();
         });
}

// Pairing ----------------------------------------------------------------------------------

void Bluetooth::pair(const QString &path)
{
    if (m_pairing || !m_devices.contains(path) || m_doing.contains(path))
        return;
    m_pairing = Pairing{path, deviceAt(path).name};
    qCDebug(lcSettings).noquote() << "bluetooth: pairing" << path;
    m_agent->setDevice(path);
    bus().registerObject(BluetoothAgent::path, m_agent, QDBusConnection::ExportScriptableSlots);
    const int generation = m_generation;
    call(this, managerPath, agentManagerInterface, u"RegisterAgent"_s,
         {objectPath(BluetoothAgent::path), BluetoothAgent::capability}, defaultTimeout,
         [this, generation](const QDBusMessage &reply) {
             if (generation != m_generation || !m_pairing)
                 return;
             if (m_pairing->cancelled) {
                 endPairing(u"org.bluez.Error.AuthenticationCanceled"_s, {});
             } else if (failedReply(reply) && reply.errorName() != u"org.bluez.Error.AlreadyExists"_s) {
                 endPairing(reply.errorName(), reply.errorMessage());
             } else {
                 m_pairing->ready = true;
                 pairWhenReady();
             }
         });
    // This stops the search.
    setDoing(path, u"Pairing"_s);
}

void Bluetooth::pairWhenReady()
{
    if (!m_pairing || !m_pairing->ready || m_pairing->asked || m_discoveryAsked || !m_discoveryOn.isEmpty())
        return;
    m_pairing->asked = true;
    const int generation = m_generation;
    call(this, m_pairing->path, deviceInterface, u"Pair"_s, {}, pairTimeout,
         [this, generation](const QDBusMessage &reply) {
             if (generation == m_generation && m_pairing)
                 endPairing(failedReply(reply) ? reply.errorName() : QString(), reply.errorMessage());
         });
}

void Bluetooth::cancelPairing()
{
    if (!m_pairing || m_pairing->cancelled)
        return;
    qCDebug(lcSettings) << "bluetooth: pairing cancelled";
    m_pairing->cancelled = true;
    m_agent->refuse();
    endQuestion();
    // Without a Pair to cancel, it ends here or when the agent is registered.
    if (m_pairing->asked)
        call(this, m_pairing->path, deviceInterface, u"CancelPairing"_s, {}, defaultTimeout, [](const QDBusMessage &) {});
    else if (m_pairing->ready)
        endPairing(u"org.bluez.Error.AuthenticationCanceled"_s, {});
}

void Bluetooth::answerCode()
{
    m_agent->answer();
    endQuestion();
}

void Bluetooth::answerPin(const QString &pin)
{
    m_agent->answer(pin);
    endQuestion();
}

QString Bluetooth::pinProblem(const QString &pin, bool number) const
{
    return BluetoothLogic::pinProblem(pin, number);
}

void Bluetooth::endQuestion()
{
    if (std::exchange(m_question, false))
        Q_EMIT questionOver();
}

void Bluetooth::endPairing(const QString &error, const QString &message)
{
    const Pairing pairing = *std::exchange(m_pairing, std::nullopt);
    m_agent->setDevice({});
    endQuestion();
    bus().unregisterObject(BluetoothAgent::path);
    if (m_available)
        call(this, managerPath, agentManagerInterface, u"UnregisterAgent"_s, {objectPath(BluetoothAgent::path)},
             defaultTimeout, [](const QDBusMessage &) {});
    if (!error.isEmpty()) {
        setDoing(pairing.path, {});
        if (pairing.cancelled)
            return;
        qCWarning(lcSettings).noquote() << "bluetooth: BlueZ did not pair" << pairing.path << error << message;
        const QString text = BluetoothLogic::pairFailure(pairing.name, error, message);
        if (!text.isEmpty())
            Q_EMIT failed(pairing.name, u"pair"_s, text);
        return;
    }
    qCDebug(lcSettings).noquote() << "bluetooth: paired" << pairing.path;
    // Trusted: it may connect by itself from now on, as when it turns on.
    call(this, pairing.path, propertiesInterface, u"Set"_s,
         {deviceInterface, u"Trusted"_s, QVariant::fromValue(QDBusVariant(true))}, defaultTimeout,
         [path = pairing.path](const QDBusMessage &reply) {
             if (failedReply(reply))
                 qCWarning(lcSettings).noquote() << "bluetooth: BlueZ does not trust" << path << reply.errorMessage();
         });
    Q_EMIT paired(pairing.name);
    connectTo(pairing.path, true);
}

// Paired devices ------------------------------------------------------------------------------

void Bluetooth::connectDevice(const QString &path)
{
    if (m_devices.contains(path) && !m_doing.contains(path))
        connectTo(path, false);
}

void Bluetooth::connectTo(const QString &path, bool afterPairing, bool again)
{
    const QString name = deviceAt(path).name;
    const int generation = m_generation;
    // The search stops first: BlueZ takes its calls in order.
    setDoing(path, u"Connecting"_s);
    call(this, path, deviceInterface, u"Connect"_s, {}, connectTimeout,
         [this, path, name, afterPairing, again, generation](const QDBusMessage &reply) {
             if (generation != m_generation)
                 return;
             if (!failedReply(reply)) {
                 setDoing(path, {});
                 return;
             }
             const QString error = reply.errorName();
             const QString message = reply.errorMessage();
             qCDebug(lcSettings).noquote() << "bluetooth: BlueZ did not connect" << path << error << message;
             if (afterPairing && !again && BluetoothLogic::linkDropped(message)) {
                 QTimer::singleShot(reconnectDelay, this, [this, path, generation] {
                     if (generation != m_generation)
                         return;
                     // It may have been forgotten, or have connected by itself.
                     if (m_devices.contains(path) && !deviceAt(path).connected)
                         connectTo(path, true, true);
                     else
                         setDoing(path, {});
                 });
                 return;
             }
             setDoing(path, {});
             // A phone, say, is paired for what it will do later; a keyboard
             // may be connecting by itself.
             if (afterPairing
                 && (BluetoothLogic::nothingToConnect(error, message)
                     || BluetoothLogic::alreadyConnecting(error, message)))
                 return;
             const QString text = BluetoothLogic::connectFailure(name, error, message);
             if (!text.isEmpty())
                 Q_EMIT failed(name, u"connect"_s, text);
         });
}

void Bluetooth::disconnectDevice(const QString &path)
{
    if (!m_devices.contains(path) || m_doing.contains(path))
        return;
    const QString name = deviceAt(path).name;
    const int generation = m_generation;
    setDoing(path, u"Disconnecting"_s);
    call(this, path, deviceInterface, u"Disconnect"_s, {}, defaultTimeout,
         [this, path, name, generation](const QDBusMessage &reply) {
             if (generation != m_generation)
                 return;
             setDoing(path, {});
             if (!failedReply(reply) || reply.errorName() == u"org.bluez.Error.NotConnected"_s)
                 return;
             qCWarning(lcSettings).noquote() << "bluetooth: BlueZ did not disconnect" << path << reply.errorMessage();
             Q_EMIT failed(name, u"disconnect"_s, u"“%1” could not be disconnected."_s.arg(name));
         });
}

void Bluetooth::forget(const QString &path)
{
    if (!m_devices.contains(path))
        return;
    const QString name = deviceAt(path).name;
    const int generation = m_generation;
    // The adapter it is paired with: a device's path is below its adapter's.
    call(this, path.section(u'/', 0, -2), adapterInterface, u"RemoveDevice"_s, {objectPath(path)}, defaultTimeout,
         [this, name, generation](const QDBusMessage &reply) {
             if (generation != m_generation || !failedReply(reply)
                 || reply.errorName() == u"org.bluez.Error.DoesNotExist"_s)
                 return;
             qCWarning(lcSettings).noquote() << "bluetooth: BlueZ did not forget a device:" << reply.errorMessage();
             Q_EMIT failed(name, u"forget"_s, u"“%1” could not be forgotten."_s.arg(name));
         });
}
