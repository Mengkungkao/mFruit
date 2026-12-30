#include "drives.h"
#include "logging.h"
#include "storage.h"

#include <QDBusArgument>
#include <QDBusConnection>
#include <QDBusMetaType>
#include <QDBusObjectPath>
#include <QDBusPendingCallWatcher>
#include <QFile>
#include <algorithm>
#include <limits>

using namespace Qt::StringLiterals;

using DiskInterfaces = QMap<QString, QVariantMap>;
using DiskObjects = QMap<QDBusObjectPath, DiskInterfaces>;

namespace {
const QString service = u"org.freedesktop.UDisks2"_s;
const QString managerPath = u"/org/freedesktop/UDisks2"_s;
const QString driveInterface = u"org.freedesktop.UDisks2.Drive"_s;
const QString blockInterface = u"org.freedesktop.UDisks2.Block"_s;
const QString filesystemInterface = u"org.freedesktop.UDisks2.Filesystem"_s;
const QString objectManagerInterface = u"org.freedesktop.DBus.ObjectManager"_s;
const QString propertiesInterface = u"org.freedesktop.DBus.Properties"_s;
// What was not written yet is written first, which a slow drive takes its
// time for; and someone may be typing a password.
constexpr int noLimit = std::numeric_limits<int>::max();

QDBusConnection bus()
{
    return QDBusConnection::systemBus();
}

// The folders a volume is open in: byte strings that end with a NUL.
QStringList mountsOf(const QVariant &value)
{
    QByteArrayList folders;
    if (value.canConvert<QDBusArgument>())
        value.value<QDBusArgument>() >> folders;
    else
        folders = value.value<QByteArrayList>();
    QStringList mounts;
    for (QByteArray &folder : folders) {
        while (folder.endsWith('\0'))
            folder.chop(1);
        mounts.append(QFile::decodeName(folder));
    }
    return mounts;
}

// The system runs from there.
bool isSystems(const QString &mount)
{
    static const QStringList folders{u"/boot"_s, u"/usr"_s, u"/var"_s, u"/home"_s, u"/opt"_s, u"/srv"_s};
    return mount == u"/"_s || std::any_of(folders.cbegin(), folders.cend(), [&](const QString &folder) {
        return mount == folder || mount.startsWith(folder + u'/');
    });
}

QString reason(const QDBusMessage &reply)
{
    const QString name = reply.errorName();
    if (name == u"org.freedesktop.UDisks2.Error.DeviceBusy"_s)
        return u"An app is using it. Close the files and windows that are open on it, and try again."_s;
    if (name.startsWith(u"org.freedesktop.UDisks2.Error.NotAuthorized"_s))
        return u"Only an administrator can eject it."_s;
    return reply.errorMessage();
}
} // namespace

Drives::Drives(QObject *parent)
    : QObject(parent)
{
    qDBusRegisterMetaType<DiskInterfaces>();
    qDBusRegisterMetaType<DiskObjects>();
    qDBusRegisterMetaType<QByteArrayList>();
    // Many things change at once when a drive is plugged in.
    m_soon.setSingleShot(true);
    m_soon.setInterval(100);
    connect(&m_soon, &QTimer::timeout, this, &Drives::read);
}

void Drives::setActive(bool active)
{
    if (active == m_active)
        return;
    m_active = active;
    Q_EMIT activeChanged();
    QDBusConnection system = bus();
    const auto follow = [&](const QString &path, const QString &interface, const QString &signal) {
        if (active)
            system.connect(service, path, interface, signal, this, SLOT(onChanged()));
        else
            system.disconnect(service, path, interface, signal, this, SLOT(onChanged()));
    };
    follow(managerPath, objectManagerInterface, u"InterfacesAdded"_s);
    follow(managerPath, objectManagerInterface, u"InterfacesRemoved"_s);
    follow(QString(), propertiesInterface, u"PropertiesChanged"_s);
    if (active)
        read();
    else
        m_soon.stop();
}

void Drives::onChanged()
{
    if (!m_soon.isActive())
        m_soon.start();
}

void Drives::read()
{
    if (m_reading) {
        m_again = true;
        return;
    }
    m_reading = true;
    auto *watcher = new QDBusPendingCallWatcher(
        bus().asyncCall(QDBusMessage::createMethodCall(service, managerPath, objectManagerInterface,
                                                       u"GetManagedObjects"_s)), this);
    connect(watcher, &QDBusPendingCallWatcher::finished, this, [this, watcher] {
        watcher->deleteLater();
        m_reading = false;
        parse(watcher->reply());
        if (std::exchange(m_again, false))
            read();
    });
}

void Drives::parse(const QDBusMessage &reply)
{
    m_drives.clear();
    DiskObjects objects;
    if (reply.type() == QDBusMessage::ReplyMessage && !reply.arguments().isEmpty())
        reply.arguments().first().value<QDBusArgument>() >> objects;
    else
        qCDebug(lcSettings).noquote() << "drives: not available:" << reply.errorMessage();
    for (auto it = objects.cbegin(); it != objects.cend(); ++it) {
        const auto drive = it->constFind(driveInterface);
        if (drive == it->cend() || drive->value(u"ConnectionBus"_s).toString() != u"usb"_s)
            continue;
        const QString maker = drive->value(u"Vendor"_s).toString().simplified();
        const QString model = drive->value(u"Model"_s).toString().simplified();
        const QString name = (maker + u' ' + model).simplified();
        m_drives.insert(it.key().path(), {name.isEmpty() ? u"USB Drive"_s : name,
                                          drive->value(u"CanPowerOff"_s).toBool(),
                                          drive->value(u"Ejectable"_s).toBool(),
                                          {}});
    }
    QSet<QString> systems;
    QSet<QString> named;
    for (auto it = objects.cbegin(); it != objects.cend(); ++it) {
        const auto block = it->constFind(blockInterface);
        const auto filesystem = it->constFind(filesystemInterface);
        if (block == it->cend() || filesystem == it->cend())
            continue;
        const QString id = block->value(u"Drive"_s).value<QDBusObjectPath>().path();
        const auto drive = m_drives.find(id);
        if (drive == m_drives.end())
            continue;
        const QStringList mounts = mountsOf(filesystem->value(u"MountPoints"_s));
        if (std::any_of(mounts.cbegin(), mounts.cend(), isSystems))
            systems.insert(id);
        if (block->value(u"HintIgnore"_s).toBool())
            continue;
        drive->volumes.append({it.key().path(), mounts, block->value(u"Size"_s).toULongLong()});
        // As the person called it.
        const QString label = block->value(u"IdLabel"_s).toString().trimmed();
        if (!label.isEmpty() && !named.contains(id)) {
            named.insert(id);
            drive->name = label;
        }
    }
    m_drives.removeIf([&](const std::pair<const QString &, Drive &> &drive) {
        return drive.second.volumes.isEmpty() || systems.contains(drive.first);
    });
    qCDebug(lcSettings) << "drives:" << m_drives.size();
    Q_EMIT listChanged();
}

QVariantList Drives::list() const
{
    // One that is being taken out stays until it is.
    QMap<QString, Drive> shown = m_ejecting;
    for (auto it = m_drives.cbegin(); it != m_drives.cend(); ++it)
        shown.insert(it.key(), it.value());
    QVariantList list;
    for (auto it = shown.cbegin(); it != shown.cend(); ++it) {
        StorageLogic::Space open;
        qulonglong size = 0;
        for (const Volume &volume : it->volumes) {
            size += volume.size;
            if (volume.mounts.isEmpty())
                continue;
            const StorageLogic::Space space = StoragePlaces::current().space(volume.mounts.first());
            open.total += space.total;
            open.available += space.available;
        }
        list.append(QVariantMap{
            {u"id"_s, it.key()},
            {u"name"_s, it->name},
            {u"text"_s, open.total == 0 ? StorageLogic::sizeText(size)
                                        : u"%1 of %2 used"_s.arg(StorageLogic::sizeText(open.used()),
                                                                 StorageLogic::sizeText(open.total))},
            {u"ejecting"_s, m_ejecting.contains(it.key())}});
    }
    std::stable_sort(list.begin(), list.end(), [](const QVariant &a, const QVariant &b) {
        return QString::localeAwareCompare(a.toMap().value(u"name"_s).toString(),
                                           b.toMap().value(u"name"_s).toString()) < 0;
    });
    return list;
}

void Drives::eject(const QString &id)
{
    const auto drive = m_drives.constFind(id);
    if (drive == m_drives.cend() || m_ejecting.contains(id))
        return;
    m_ejecting.insert(id, *drive);
    Q_EMIT listChanged();
    closeNext(id);
}

void Drives::closeNext(const QString &id)
{
    QList<Volume> &volumes = m_ejecting[id].volumes;
    const auto open = std::find_if(volumes.begin(), volumes.end(), [](const Volume &v) { return !v.mounts.isEmpty(); });
    if (open == volumes.end()) {
        turnOff(id);
        return;
    }
    // Once for every folder it is open in.
    open->mounts.removeFirst();
    QDBusMessage message = QDBusMessage::createMethodCall(service, open->path, filesystemInterface, u"Unmount"_s);
    message << QVariantMap();
    message.setInteractiveAuthorizationAllowed(true);
    auto *watcher = new QDBusPendingCallWatcher(bus().asyncCall(message, noLimit), this);
    connect(watcher, &QDBusPendingCallWatcher::finished, this, [this, watcher, id] {
        watcher->deleteLater();
        const QDBusMessage reply = watcher->reply();
        // Someone else closed it meanwhile.
        if (reply.type() == QDBusMessage::ReplyMessage
            || reply.errorName() == u"org.freedesktop.UDisks2.Error.NotMounted"_s)
            closeNext(id);
        else if (reply.errorName() == u"org.freedesktop.UDisks2.Error.NotAuthorizedDismissed"_s)
            end(id, QString());
        else
            end(id, reason(reply));
    });
}

void Drives::turnOff(const QString &id)
{
    const Drive drive = m_ejecting.value(id);
    if (!drive.canPowerOff && !drive.canEject) {
        // All of it is closed: it can be unplugged.
        end(id, QString());
        Q_EMIT ejected(drive.name);
        return;
    }
    QDBusMessage message = QDBusMessage::createMethodCall(service, id, driveInterface,
                                                          drive.canPowerOff ? u"PowerOff"_s : u"Eject"_s);
    message << QVariantMap();
    message.setInteractiveAuthorizationAllowed(true);
    auto *watcher = new QDBusPendingCallWatcher(bus().asyncCall(message, noLimit), this);
    connect(watcher, &QDBusPendingCallWatcher::finished, this, [this, watcher, id, name = drive.name] {
        watcher->deleteLater();
        const QDBusMessage reply = watcher->reply();
        // It is closed, which is what counts; some drives cannot be turned
        // off, whatever they say.
        if (reply.type() != QDBusMessage::ReplyMessage)
            qCWarning(lcSettings).noquote() << "drives: not turned off:" << reply.errorMessage();
        end(id, QString());
        Q_EMIT ejected(name);
    });
}

void Drives::end(const QString &id, const QString &problem)
{
    const QString name = m_ejecting.take(id).name;
    if (!problem.isEmpty()) {
        qCWarning(lcSettings).noquote() << "drives: could not eject:" << problem;
        Q_EMIT failed(name, problem);
    }
    Q_EMIT listChanged();
    read();
}
