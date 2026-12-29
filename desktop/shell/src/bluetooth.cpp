#include "bluetooth.h"
#include "dbusutil.h"
#include "logging.h"
#include "rfkill.h"

#include <QDBusMetaType>
#include <QDBusServiceWatcher>
#include <QDBusVariant>
#include <QMap>

using namespace Qt::StringLiterals;

namespace {
using InterfaceMap = QMap<QString, QVariantMap>;
using ObjectMap = QMap<QDBusObjectPath, InterfaceMap>;

const QString service = u"org.bluez"_s;
const QString objectManager = u"org.freedesktop.DBus.ObjectManager"_s;
const QString adapterInterface = u"org.bluez.Adapter1"_s;
const QString deviceInterface = u"org.bluez.Device1"_s;
const QString transportInterface = u"org.bluez.MediaTransport1"_s;
// A2DP's end that takes sound: the speaker's.
const QString speakerProfile = u"0000110b-0000-1000-8000-00805f9b34fb"_s;
// Reaching for a speaker that is out of reach takes BlueZ a while.
constexpr int connectMs = 40000;

// BlueZ's PowerState for an adapter that rfkill blocks.
bool blocked(const QVariantMap &adapter)
{
    return adapter.value(u"PowerState"_s).toString() == u"off-blocked"_s;
}
} // namespace

Q_DECLARE_METATYPE(InterfaceMap)
Q_DECLARE_METATYPE(ObjectMap)

Bluetooth::Bluetooth(QObject *parent)
    : QObject(parent)
    , m_watcher(new QDBusServiceWatcher(service, QDBusConnection::systemBus(),
                                        QDBusServiceWatcher::WatchForOwnerChange, this))
    , m_speakerSound([this](const QString &path, const SpeakerSound::Done &done) { connectSound(path, done); })
{
    qDBusRegisterMetaType<InterfaceMap>();
    qDBusRegisterMetaType<ObjectMap>();
    QDBusConnection bus = QDBusConnection::systemBus();
    bus.connect(service, u"/"_s, objectManager, u"InterfacesAdded"_s, this, SLOT(onInterfacesAdded(QDBusMessage)));
    bus.connect(service, u"/"_s, objectManager, u"InterfacesRemoved"_s, this, SLOT(onInterfacesRemoved(QDBusMessage)));
    // Every object of BlueZ's: no path.
    bus.connect(service, QString(), dbus::propertiesInterface, u"PropertiesChanged"_s, this,
                SLOT(onPropertiesChanged(QDBusMessage)));
    connect(m_watcher, &QDBusServiceWatcher::serviceOwnerChanged, this, &Bluetooth::readAll);
    readAll();
}

void Bluetooth::readAll()
{
    const int generation = ++m_generation;
    const QDBusMessage message = QDBusMessage::createMethodCall(service, u"/"_s, objectManager, u"GetManagedObjects"_s);
    auto *watcher = new QDBusPendingCallWatcher(QDBusConnection::systemBus().asyncCall(message), this);
    connect(watcher, &QDBusPendingCallWatcher::finished, this, [this, watcher, generation] {
        watcher->deleteLater();
        if (generation != m_generation)
            return;
        const QDBusPendingReply<ObjectMap> reply = *watcher;
        m_adapters.clear();
        m_devices.clear();
        m_transports.clear();
        if (reply.isValid()) {
            const ObjectMap objects = reply.value();
            for (auto it = objects.cbegin(); it != objects.cend(); ++it) {
                if (it->contains(adapterInterface))
                    m_adapters.insert(it.key().path(), it->value(adapterInterface));
                if (it->contains(deviceInterface))
                    m_devices.insert(it.key().path(), it->value(deviceInterface));
                if (it->contains(transportInterface))
                    m_transports.insert(it.key().path());
            }
        }
        update();
    });
}

void Bluetooth::onInterfacesAdded(const QDBusMessage &message)
{
    const QList<QVariant> args = message.arguments();
    if (args.size() < 2)
        return;
    const QString path = args.at(0).value<QDBusObjectPath>().path();
    InterfaceMap interfaces;
    args.at(1).value<QDBusArgument>() >> interfaces;
    if (interfaces.contains(adapterInterface))
        m_adapters.insert(path, interfaces.value(adapterInterface));
    if (interfaces.contains(deviceInterface))
        m_devices.insert(path, interfaces.value(deviceInterface));
    if (interfaces.contains(transportInterface))
        m_transports.insert(path);
    update();
}

void Bluetooth::onInterfacesRemoved(const QDBusMessage &message)
{
    const QList<QVariant> args = message.arguments();
    if (args.size() < 2)
        return;
    const QString path = args.at(0).value<QDBusObjectPath>().path();
    const QStringList interfaces = args.at(1).toStringList();
    if (interfaces.contains(adapterInterface))
        m_adapters.remove(path);
    if (interfaces.contains(deviceInterface))
        m_devices.remove(path);
    if (interfaces.contains(transportInterface))
        m_transports.remove(path);
    update();
}

void Bluetooth::onPropertiesChanged(const QDBusMessage &message)
{
    const QList<QVariant> args = message.arguments();
    if (args.size() < 2)
        return;
    const QString interface = args.at(0).toString();
    QHash<QString, QVariantMap> *objects = interface == adapterInterface ? &m_adapters
                                           : interface == deviceInterface ? &m_devices
                                                                          : nullptr;
    if (!objects)
        return;
    const QVariantMap changed = dbus::map(args.at(1));
    QVariantMap &props = (*objects)[message.path()];
    for (auto it = changed.cbegin(); it != changed.cend(); ++it)
        props.insert(it.key(), it.value());
    update();
    if (objects == &m_adapters)
        powerUnblocked();
}

void Bluetooth::powerUnblocked()
{
    for (auto it = m_waitingForUnblock.begin(); it != m_waitingForUnblock.end();) {
        const auto adapter = m_adapters.constFind(*it);
        if (adapter == m_adapters.cend()) {
            it = m_waitingForUnblock.erase(it);
        } else if (!blocked(*adapter)) {
            qCDebug(lcControl).noquote() << "control centre: bluetooth" << *it << "unblocked";
            setAdapterPowered(*it, true);
            it = m_waitingForUnblock.erase(it);
        } else {
            ++it;
        }
    }
}

void Bluetooth::connectSound(const QString &path, const SpeakerSound::Done &done)
{
    QDBusMessage message = QDBusMessage::createMethodCall(service, path, deviceInterface, u"ConnectProfile"_s);
    message << speakerProfile;
    auto *watcher = new QDBusPendingCallWatcher(QDBusConnection::systemBus().asyncCall(message, connectMs), this);
    connect(watcher, &QDBusPendingCallWatcher::finished, this, [watcher, done] {
        watcher->deleteLater();
        const QDBusPendingReply<> reply = *watcher;
        done(reply.isError() ? reply.error().message() : QString());
    });
}

void Bluetooth::update()
{
    m_speakerSound.update(SpeakerSound::speakers(m_devices, m_transports));
    bool powered = false;
    for (const QVariantMap &adapter : std::as_const(m_adapters))
        powered = powered || adapter.value(u"Powered"_s).toBool();
    int connected = 0;
    for (const QVariantMap &device : std::as_const(m_devices))
        connected += device.value(u"Connected"_s).toBool() ? 1 : 0;
    const QStringList names = deviceNames(m_devices);
    const bool available = !m_adapters.isEmpty();
    if (available == m_available && powered == m_powered && connected == m_connected && names == m_connectedNames)
        return;
    m_available = available;
    m_powered = powered;
    m_connected = connected;
    m_connectedNames = names;
    qCDebug(lcStatus).noquote() << "bluetooth:" << (available ? (powered ? u"on"_s : u"off"_s) : u"unavailable"_s)
                                << "connected" << connected
                                << (names.isEmpty() ? QString() : u'(' + names.join(u", "_s) + u')');
    Q_EMIT changed();
}

QStringList Bluetooth::deviceNames(const QHash<QString, QVariantMap> &devices)
{
    QStringList names;
    for (auto it = devices.cbegin(); it != devices.cend(); ++it) {
        if (!it->value(u"Connected"_s).toBool())
            continue;
        QString name = it->value(u"Alias"_s).toString();
        if (name.isEmpty())
            name = it->value(u"Name"_s).toString();
        if (name.isEmpty())
            name = it.key().section(u'/', -1);
        names << name;
    }
    names.sort(Qt::CaseInsensitive);
    return names;
}

void Bluetooth::setPowered(bool powered)
{
    qCDebug(lcControl) << "control centre: bluetooth" << (powered ? "on" : "off");
    m_waitingForUnblock.clear();
    for (auto it = m_adapters.cbegin(); it != m_adapters.cend(); ++it) {
        if (powered && blocked(*it))
            m_waitingForUnblock.insert(it.key());
        else
            setAdapterPowered(it.key(), powered);
    }
    if (m_waitingForUnblock.isEmpty())
        return;
    // rfkill blocks it, and BlueZ cannot turn it on until that is lifted.
    const QString error = rfkill::unblock(rfkill::Bluetooth);
    if (!error.isEmpty()) {
        qCWarning(lcControl).noquote() << "control centre: cannot unblock Bluetooth with rfkill:" << error;
        m_waitingForUnblock.clear();
        return;
    }
    // BlueZ's PropertiesChanged says when the block has gone. Nothing waits
    // for it: a hardware switch may keep it, and turning Bluetooth off, or
    // the adapter going, ends the wait.
    qCDebug(lcControl).noquote() << "control centre: unblocked Bluetooth with rfkill";
}

void Bluetooth::setAdapterPowered(const QString &path, bool powered)
{
    QDBusMessage message = QDBusMessage::createMethodCall(service, path, dbus::propertiesInterface, u"Set"_s);
    message << adapterInterface << u"Powered"_s << QVariant::fromValue(QDBusVariant(powered));
    auto *watcher = new QDBusPendingCallWatcher(QDBusConnection::systemBus().asyncCall(message), this);
    connect(watcher, &QDBusPendingCallWatcher::finished, this, [watcher, powered, path] {
        watcher->deleteLater();
        const QDBusPendingReply<> reply = *watcher;
        if (reply.isError())
            qCWarning(lcControl).noquote() << "BlueZ did not turn" << path << (powered ? "on:" : "off:")
                                           << reply.error().message();
    });
}
