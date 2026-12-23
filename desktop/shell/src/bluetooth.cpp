#include "bluetooth.h"
#include "dbusutil.h"
#include "logging.h"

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
} // namespace

Q_DECLARE_METATYPE(InterfaceMap)
Q_DECLARE_METATYPE(ObjectMap)

Bluetooth::Bluetooth(QObject *parent)
    : QObject(parent)
    , m_watcher(new QDBusServiceWatcher(service, QDBusConnection::systemBus(),
                                        QDBusServiceWatcher::WatchForOwnerChange, this))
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
        if (reply.isValid()) {
            const ObjectMap objects = reply.value();
            for (auto it = objects.cbegin(); it != objects.cend(); ++it) {
                if (it->contains(adapterInterface))
                    m_adapters.insert(it.key().path(), it->value(adapterInterface));
                if (it->contains(deviceInterface))
                    m_devices.insert(it.key().path(), it->value(deviceInterface));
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
}

void Bluetooth::update()
{
    bool powered = false;
    for (const QVariantMap &adapter : std::as_const(m_adapters))
        powered = powered || adapter.value(u"Powered"_s).toBool();
    int connected = 0;
    for (const QVariantMap &device : std::as_const(m_devices))
        connected += device.value(u"Connected"_s).toBool() ? 1 : 0;
    const bool available = !m_adapters.isEmpty();
    if (available == m_available && powered == m_powered && connected == m_connected)
        return;
    m_available = available;
    m_powered = powered;
    m_connected = connected;
    qCDebug(lcStatus).noquote() << "bluetooth:" << (available ? (powered ? u"on"_s : u"off"_s) : u"unavailable"_s)
                                << "connected" << connected;
    Q_EMIT changed();
}

void Bluetooth::setPowered(bool powered)
{
    qCDebug(lcControl) << "control centre: bluetooth" << (powered ? "on" : "off");
    for (auto it = m_adapters.cbegin(); it != m_adapters.cend(); ++it) {
        QDBusMessage message = QDBusMessage::createMethodCall(service, it.key(), dbus::propertiesInterface, u"Set"_s);
        message << adapterInterface << u"Powered"_s << QVariant::fromValue(QDBusVariant(powered));
        auto *watcher = new QDBusPendingCallWatcher(QDBusConnection::systemBus().asyncCall(message), this);
        connect(watcher, &QDBusPendingCallWatcher::finished, this, [watcher, powered, path = it.key()] {
            watcher->deleteLater();
            const QDBusPendingReply<> reply = *watcher;
            if (reply.isError())
                qCWarning(lcControl).noquote() << "BlueZ did not turn" << path << (powered ? "on:" : "off:")
                                               << reply.error().message();
        });
    }
}
