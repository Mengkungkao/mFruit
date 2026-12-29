#include "mockbluez.h"

#include <QDBusConnectionInterface>
#include <QDBusMetaType>
#include <QDBusObjectPath>
#include <QDBusPendingCallWatcher>
#include <QDBusVariant>

using namespace Qt::StringLiterals;

using BluezObjects = QMap<QDBusObjectPath, BluezInterfaces>;

namespace {
const QString service = u"org.bluez"_s;
const QString adapterInterface = u"org.bluez.Adapter1"_s;
const QString deviceInterface = u"org.bluez.Device1"_s;
const QString batteryInterface = u"org.bluez.Battery1"_s;
const QString transportInterface = u"org.bluez.MediaTransport1"_s;
const QString agentInterface = u"org.bluez.Agent1"_s;
const QString managerInterface = u"org.freedesktop.DBus.ObjectManager"_s;
const QString propertiesInterface = u"org.freedesktop.DBus.Properties"_s;
constexpr uint passkey = 4242;

QVariant objectPath(const QString &path)
{
    return QVariant::fromValue(QDBusObjectPath(path));
}

QVariantMap battery(int percentage)
{
    return {{u"Percentage"_s, QVariant::fromValue(uchar(percentage))}};
}

// A device's sound is an object of its own, below the device's.
QString transportPath(const QString &device)
{
    return device + u"/sep1/fd0"_s;
}

QVariantMap transport(const QString &device)
{
    return {{u"Device"_s, objectPath(device)}, {u"State"_s, u"idle"_s}};
}
} // namespace

MockBluez::MockBluez(const QDBusConnection &bus, QObject *parent)
    : QDBusVirtualObject(parent)
    , m_bus(bus)
{
    qDBusRegisterMetaType<BluezInterfaces>();
    qDBusRegisterMetaType<BluezObjects>();
}

QString MockBluez::introspect(const QString &) const
{
    return {};
}

bool MockBluez::start()
{
    return m_bus.registerVirtualObject(u"/"_s, this, QDBusConnection::SubPath) && m_bus.registerService(service);
}

void MockBluez::stop()
{
    m_bus.unregisterService(service);
    m_bus.unregisterObject(u"/"_s, QDBusConnection::UnregisterTree);
    m_agentPath.clear();
    m_agentService.clear();
    m_pairing.clear();
}

void MockBluez::reset()
{
    m_adapters.clear();
    m_devices.clear();
    m_batteries.clear();
    m_sounds.clear();
    m_failures.clear();
    m_calls.clear();
    m_kind = u"works"_s;
    m_answer.clear();
    m_agentPath.clear();
    m_agentService.clear();
    m_pairing.clear();
    m_held.clear();
    m_heldCalls.clear();
}

QString MockBluez::addAdapter(const QString &name, bool powered)
{
    const QString path = u"/org/bluez/"_s + name;
    m_adapters[path] = {{u"Alias"_s, u"mfruit"_s},
                        {u"Powered"_s, powered},
                        {u"PowerState"_s, powered ? u"on"_s : u"off"_s},
                        {u"Discovering"_s, false}};
    interfacesAdded(path, {{adapterInterface, m_adapters.value(path)}});
    return path;
}

void MockBluez::setAdapter(const QString &path, const QString &property, const QVariant &value)
{
    m_adapters[path][property] = value;
    propertiesChanged(path, adapterInterface, {{property, value}});
}

QVariant MockBluez::adapterProperty(const QString &path, const QString &property) const
{
    return m_adapters.value(path).value(property);
}

QString MockBluez::addDevice(const QString &adapter, const QString &name, const QVariantMap &more)
{
    const QString address = QString::asprintf("AA:BB:CC:00:00:%02X", m_next++);
    const QString path = adapter + u"/dev_"_s + QString(address).replace(u':', u'_');
    QVariantMap props{{u"Address"_s, address},
                      {u"Alias"_s, name.isEmpty() ? QString(address).replace(u':', u'-') : name},
                      {u"Paired"_s, false},
                      {u"Connected"_s, false},
                      {u"Trusted"_s, false},
                      {u"Blocked"_s, false},
                      {u"Adapter"_s, objectPath(adapter)}};
    if (!name.isEmpty())
        props.insert(u"Name"_s, name);
    props.insert(more);
    m_devices[path] = props;
    interfacesAdded(path, {{deviceInterface, props}});
    return path;
}

void MockBluez::removeDevice(const QString &path)
{
    m_devices.remove(path);
    m_batteries.remove(path);
    interfacesRemoved(path, {deviceInterface, batteryInterface});
}

void MockBluez::setDevice(const QString &path, const QString &property, const QVariant &value)
{
    m_devices[path][property] = value;
    propertiesChanged(path, deviceInterface, {{property, value}});
}

QVariant MockBluez::deviceProperty(const QString &path, const QString &property) const
{
    return m_devices.value(path).value(property);
}

bool MockBluez::hasDevice(const QString &path) const
{
    return m_devices.contains(path);
}

void MockBluez::setBattery(const QString &path, int percentage)
{
    const bool had = m_batteries.contains(path);
    if (percentage < 0) {
        m_batteries.remove(path);
        interfacesRemoved(path, {batteryInterface});
        return;
    }
    m_batteries[path] = percentage;
    if (had)
        propertiesChanged(path, batteryInterface, battery(percentage));
    else
        interfacesAdded(path, {{batteryInterface, battery(percentage)}});
}

void MockBluez::setSound(const QString &path, bool on)
{
    m_sounds.removeAll(path);
    if (on) {
        m_sounds << path;
        interfacesAdded(transportPath(path), {{transportInterface, transport(path)}});
    } else {
        interfacesRemoved(transportPath(path), {transportInterface});
    }
}

void MockBluez::fail(const QString &method, const QString &error, const QString &message)
{
    if (error.isEmpty())
        m_failures.remove(method);
    else
        m_failures[method] = {error, message};
}

void MockBluez::release()
{
    m_held.clear();
    const QList<QDBusMessage> held = std::exchange(m_heldCalls, {});
    for (const QDBusMessage &message : held)
        act(message);
}

// Signals ----------------------------------------------------------------------

void MockBluez::propertiesChanged(const QString &path, const QString &interface, const QVariantMap &changed)
{
    QDBusMessage signal = QDBusMessage::createSignal(path, propertiesInterface, u"PropertiesChanged"_s);
    signal << interface << changed << QStringList();
    m_bus.send(signal);
}

void MockBluez::interfacesAdded(const QString &path, const BluezInterfaces &interfaces)
{
    QDBusMessage signal = QDBusMessage::createSignal(u"/"_s, managerInterface, u"InterfacesAdded"_s);
    signal << objectPath(path) << QVariant::fromValue(interfaces);
    m_bus.send(signal);
}

void MockBluez::interfacesRemoved(const QString &path, const QStringList &interfaces)
{
    QDBusMessage signal = QDBusMessage::createSignal(u"/"_s, managerInterface, u"InterfacesRemoved"_s);
    signal << objectPath(path) << interfaces;
    m_bus.send(signal);
}

// Calls -----------------------------------------------------------------------------

bool MockBluez::handleMessage(const QDBusMessage &message, const QDBusConnection &)
{
    const QString path = message.path();
    if (message.interface() == managerInterface && message.member() == u"GetManagedObjects"_s) {
        BluezObjects objects;
        for (auto it = m_adapters.cbegin(); it != m_adapters.cend(); ++it)
            objects[QDBusObjectPath(it.key())][adapterInterface] = it.value();
        for (auto it = m_devices.cbegin(); it != m_devices.cend(); ++it)
            objects[QDBusObjectPath(it.key())][deviceInterface] = it.value();
        for (auto it = m_batteries.cbegin(); it != m_batteries.cend(); ++it)
            objects[QDBusObjectPath(it.key())][batteryInterface] = battery(it.value());
        for (const QString &device : std::as_const(m_sounds))
            objects[QDBusObjectPath(transportPath(device))][transportInterface] = transport(device);
        m_bus.send(message.createReply(QVariant::fromValue(objects)));
        return true;
    }
    if (path != u"/org/bluez"_s && !m_adapters.contains(path) && !m_devices.contains(path)) {
        m_bus.send(message.createErrorReply(u"org.freedesktop.DBus.Error.UnknownObject"_s, u"No such object"_s));
        return true;
    }
    QStringList call{message.member()};
    if (message.member() == u"Set"_s)
        call = {u"Set"_s, message.arguments().value(1).toString(),
                message.arguments().value(2).value<QDBusVariant>().variant().toString()};
    else if (message.member() == u"RemoveDevice"_s)
        call << message.arguments().constFirst().value<QDBusObjectPath>().path();
    m_calls << call.join(u' ') + u' ' + path;
    if (message.member() == m_held) {
        m_heldCalls << message;
        return true;
    }
    act(message);
    return true;
}

void MockBluez::act(const QDBusMessage &message)
{
    const QString path = message.path();
    const QString method = message.member();
    if (m_failures.contains(method)) {
        m_bus.send(message.createErrorReply(m_failures[method].first, m_failures[method].second));
        return;
    }
    const auto error = [&](const QString &name, const QString &text) {
        m_bus.send(message.createErrorReply(u"org.bluez.Error."_s + name, text));
    };
    if (method == u"RegisterAgent"_s) {
        m_agentService = message.service();
        m_agentPath = message.arguments().constFirst().value<QDBusObjectPath>().path();
    } else if (method == u"UnregisterAgent"_s) {
        m_agentPath.clear();
    } else if (method == u"Set"_s) {
        const QString property = message.arguments().value(1).toString();
        const QVariant value = message.arguments().value(2).value<QDBusVariant>().variant();
        if (property == u"Powered"_s) {
            if (m_adapters[path].value(u"PowerState"_s).toString() == u"off-blocked"_s) {
                error(u"Blocked"_s, u"Blocked through rfkill"_s);
                return;
            }
            m_bus.send(message.createReply());
            setAdapter(path, property, value);
            setAdapter(path, u"PowerState"_s, value.toBool() ? u"on"_s : u"off"_s);
            return;
        }
        m_bus.send(message.createReply());
        setDevice(path, property, value);
        return;
    } else if (method == u"StartDiscovery"_s || method == u"StopDiscovery"_s) {
        const bool on = method == u"StartDiscovery"_s;
        if (!m_adapters[path].value(u"Powered"_s).toBool()) {
            error(u"NotReady"_s, u"Resource Not Ready"_s);
            return;
        }
        if (m_adapters[path].value(u"Discovering"_s).toBool() == on) {
            error(on ? u"InProgress"_s : u"Failed"_s, on ? u"Operation already in progress"_s : u"No discovery started"_s);
            return;
        }
        m_bus.send(message.createReply());
        setAdapter(path, u"Discovering"_s, on);
        return;
    } else if (method == u"RemoveDevice"_s) {
        m_bus.send(message.createReply());
        removeDevice(message.arguments().constFirst().value<QDBusObjectPath>().path());
        return;
    } else if (method == u"Pair"_s) {
        pair(message);
        return;
    } else if (method == u"CancelPairing"_s) {
        m_bus.send(message.createReply());
        failPairing(u"org.bluez.Error.AuthenticationCanceled"_s, u"Authentication Canceled"_s);
        return;
    } else if (method == u"Connect"_s || method == u"Disconnect"_s) {
        const bool on = method == u"Connect"_s;
        if (on && m_devices[path].value(u"Connected"_s).toBool()) {
            error(u"AlreadyConnected"_s, u"Already Connected"_s);
            return;
        }
        // As BlueZ does it: the property first, then the reply.
        setDevice(path, u"Connected"_s, on);
    }
    m_bus.send(message.createReply());
}

// Pairing ----------------------------------------------------------------------------

void MockBluez::pair(const QDBusMessage &message)
{
    if (m_devices[message.path()].value(u"Paired"_s).toBool()) {
        m_bus.send(message.createErrorReply(u"org.bluez.Error.AlreadyExists"_s, u"Already Exists"_s));
        return;
    }
    m_pair = message;
    m_pairing = message.path();
    const QVariant device = objectPath(m_pairing);
    if (m_kind == u"works"_s)
        finishPairing();
    else if (m_kind == u"authorize"_s)
        callAgent(u"RequestAuthorization"_s, {device}, true);
    else if (m_kind == u"type"_s)
        callAgent(u"DisplayPasskey"_s, {device, passkey, QVariant::fromValue(ushort(0))}, false);
    else if (m_kind == u"type-pin"_s)
        callAgent(u"DisplayPinCode"_s, {device, u"9876"_s}, false);
    else if (m_kind == u"compare"_s)
        callAgent(u"RequestConfirmation"_s, {device, passkey}, true);
    else if (m_kind == u"pin"_s)
        callAgent(u"RequestPinCode"_s, {device}, true);
    else if (m_kind == u"number"_s)
        callAgent(u"RequestPasskey"_s, {device}, true);
}

void MockBluez::callAgent(const QString &method, const QVariantList &arguments, bool finishes)
{
    m_answer.clear();
    QDBusMessage call = QDBusMessage::createMethodCall(m_agentService, m_agentPath, agentInterface, method);
    call.setArguments(arguments);
    auto *watcher = new QDBusPendingCallWatcher(m_bus.asyncCall(call), this);
    connect(watcher, &QDBusPendingCallWatcher::finished, this, [this, watcher, finishes] {
        watcher->deleteLater();
        const QDBusMessage reply = watcher->reply();
        const bool ok = reply.type() == QDBusMessage::ReplyMessage;
        m_answer = !ok ? reply.errorName() : reply.arguments().isEmpty() ? u"yes"_s
                                                                         : reply.arguments().constFirst().toString();
        if (!finishes)
            return;
        if (ok)
            finishPairing();
        else
            failPairing(u"org.bluez.Error.AuthenticationRejected"_s, u"Authentication Rejected"_s);
    });
}

void MockBluez::ask(const QString &method, const QVariantList &arguments)
{
    callAgent(method, arguments, false);
}

void MockBluez::typed(int keys)
{
    callAgent(u"DisplayPasskey"_s, {objectPath(m_pairing), passkey, QVariant::fromValue(ushort(keys))}, false);
}

void MockBluez::cancelQuestion()
{
    callAgent(u"Cancel"_s, {}, false);
}

void MockBluez::finishPairing()
{
    if (m_pairing.isEmpty())
        return;
    const QString path = std::exchange(m_pairing, {});
    setDevice(path, u"Paired"_s, true);
    m_bus.send(m_pair.createReply());
}

void MockBluez::failPairing(const QString &error, const QString &message)
{
    if (m_pairing.isEmpty())
        return;
    m_pairing.clear();
    m_bus.send(m_pair.createErrorReply(error, message));
}
