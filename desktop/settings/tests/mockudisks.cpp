#include "mockudisks.h"

#include <QDBusConnectionInterface>
#include <QDBusMetaType>
#include <QDBusObjectPath>

using namespace Qt::StringLiterals;

using DiskObjectMap = QMap<QDBusObjectPath, DiskInterfaceMap>;

namespace {
const QString service = u"org.freedesktop.UDisks2"_s;
const QString core = u"org.mfruitos.Core1"_s;
const QString manager = u"/org/freedesktop/UDisks2"_s;
const QString driveInterface = u"org.freedesktop.UDisks2.Drive"_s;
const QString blockInterface = u"org.freedesktop.UDisks2.Block"_s;
const QString filesystemInterface = u"org.freedesktop.UDisks2.Filesystem"_s;
const QString managerInterface = u"org.freedesktop.DBus.ObjectManager"_s;
} // namespace

MockUDisks::MockUDisks(QObject *parent)
    : QDBusVirtualObject(parent)
    , m_bus(QDBusConnection::connectToBus(qEnvironmentVariable("DBUS_SYSTEM_BUS_ADDRESS"), u"mockudisks"_s))
{
    qDBusRegisterMetaType<DiskInterfaceMap>();
    qDBusRegisterMetaType<DiskObjectMap>();
    qDBusRegisterMetaType<QByteArrayList>();
}

QString MockUDisks::introspect(const QString &) const
{
    return {};
}

bool MockUDisks::start()
{
    reset();
    return m_bus.registerVirtualObject(manager, this, QDBusConnection::SubPath)
           && m_bus.registerVirtualObject(u"/org/mfruitos/Core1"_s, this, QDBusConnection::SubPath)
           && m_bus.registerService(service) && m_bus.registerService(core);
}

void MockUDisks::reset()
{
    m_failures.clear();
    m_holds.clear();
    letGo();
    m_calls.clear();
    for (const QString &path : m_objects.keys()) {
        if (path.contains(u"/drives/"_s))
            removeDrive(path);
    }
    const QString card = addDrive(u"SD16G"_s, {{u"ConnectionBus"_s, u"sdio"_s}});
    addVolume(card, u"rootfs"_s, 31e9, u"/"_s);
}

QString MockUDisks::addDrive(const QString &model, const QVariantMap &more)
{
    const QString path = manager + u"/drives/d%1"_s.arg(++m_next);
    QVariantMap properties{{u"Vendor"_s, u""_s},       {u"Model"_s, model},     {u"ConnectionBus"_s, u"usb"_s},
                           {u"CanPowerOff"_s, true}, {u"Ejectable"_s, true}, {u"Removable"_s, true}};
    properties.insert(more);
    m_objects[path] = {{driveInterface, properties}};
    send(manager, managerInterface, u"InterfacesAdded"_s,
         {QVariant::fromValue(QDBusObjectPath(path)), QVariant::fromValue(m_objects.value(path))});
    return path;
}

QString MockUDisks::addVolume(const QString &drive, const QString &label, double size, const QString &mount)
{
    const QString path = manager + u"/block_devices/v%1"_s.arg(++m_next);
    QByteArrayList mounts;
    if (!mount.isEmpty())
        mounts.append(mount.toUtf8() + '\0');
    m_objects[path] = {{blockInterface,
                        {{u"Drive"_s, QVariant::fromValue(QDBusObjectPath(drive))},
                         {u"IdLabel"_s, label},
                         {u"Size"_s, QVariant::fromValue(qulonglong(size))},
                         {u"HintIgnore"_s, false}}},
                       {filesystemInterface, {{u"MountPoints"_s, QVariant::fromValue(mounts)}}}};
    send(manager, managerInterface, u"InterfacesAdded"_s,
         {QVariant::fromValue(QDBusObjectPath(path)), QVariant::fromValue(m_objects.value(path))});
    return path;
}

void MockUDisks::removeDrive(const QString &path)
{
    for (const QString &object : m_objects.keys()) {
        const DiskInterfaceMap interfaces = m_objects.value(object);
        if (object != path
            && interfaces.value(blockInterface).value(u"Drive"_s).value<QDBusObjectPath>().path() != path)
            continue;
        m_objects.remove(object);
        send(manager, managerInterface, u"InterfacesRemoved"_s,
             {QVariant::fromValue(QDBusObjectPath(object)), QStringList(interfaces.keys())});
    }
}

void MockUDisks::letGo()
{
    m_holds.clear();
    const QList<QDBusMessage> held = std::exchange(m_held, {});
    for (const QDBusMessage &message : held)
        answer(message);
}

bool MockUDisks::handleMessage(const QDBusMessage &message, const QDBusConnection &)
{
    const QString method = message.member();
    if (message.path() == manager && method == u"GetManagedObjects"_s) {
        DiskObjectMap objects;
        for (auto it = m_objects.cbegin(); it != m_objects.cend(); ++it)
            objects.insert(QDBusObjectPath(it.key()), it.value());
        return m_bus.send(message.createReply(QVariant::fromValue(objects)));
    }
    if (method == u"LaunchUris"_s) {
        m_calls.append(u"Launch "_s + message.arguments().at(0).toString() + u' '
                       + message.arguments().at(1).toStringList().join(u' '));
    } else if (m_objects.contains(message.path())) {
        const DiskInterfaceMap interfaces = m_objects.value(message.path());
        const QString name = interfaces.contains(driveInterface)
                                 ? interfaces.value(driveInterface).value(u"Model"_s).toString()
                                 : interfaces.value(blockInterface).value(u"IdLabel"_s).toString();
        m_calls.append(method + u' ' + name);
    } else {
        return false;
    }
    if (m_holds.contains(method)) {
        m_held.append(message);
        return true;
    }
    return answer(message);
}

bool MockUDisks::answer(const QDBusMessage &message)
{
    const QString method = message.member();
    const QString path = message.path();
    if (m_failures.contains(method)) {
        const QString error = m_failures.value(method);
        return m_bus.send(message.createErrorReply(
            error.contains(u'.') ? error : u"org.freedesktop.UDisks2.Error."_s + error, u"it says "_s + error));
    }
    if (method == u"LaunchUris"_s)
        return m_bus.send(message.createReply(QVariant::fromValue(uint(42))));
    const bool sent = m_bus.send(message.createReply());
    if (method == u"Unmount"_s) {
        QVariantMap &filesystem = m_objects[path][filesystemInterface];
        filesystem[u"MountPoints"_s] = QVariant::fromValue(QByteArrayList());
        send(path, u"org.freedesktop.DBus.Properties"_s, u"PropertiesChanged"_s,
             {filesystemInterface, filesystem, QStringList()});
    } else if (method == u"PowerOff"_s) {
        removeDrive(path);
    }
    return sent;
}

void MockUDisks::send(const QString &path, const QString &interface, const QString &name,
                      const QVariantList &arguments)
{
    QDBusMessage signal = QDBusMessage::createSignal(path, interface, name);
    signal.setArguments(arguments);
    m_bus.send(signal);
}
