#include "power.h"
#include "dbusutil.h"
#include "logging.h"

#include <QDBusServiceWatcher>
#include <QDir>
#include <QFile>
#include <QFileSystemWatcher>
#include <QSocketNotifier>

#include <fcntl.h>
#include <unistd.h>

using namespace Qt::StringLiterals;

namespace {
const QString service = u"org.freedesktop.UPower"_s;
const QString displayDevice = u"/org/freedesktop/UPower/devices/DisplayDevice"_s;
const QString deviceInterface = u"org.freedesktop.UPower.Device"_s;
// UPower's device types and states.
constexpr uint typeBattery = 2;
constexpr uint stateCharging = 1;
constexpr uint stateFullyCharged = 4;
constexpr uint statePendingCharge = 5;

QString hwmonRoot()
{
    // The tests point this at made-up alarm files.
    const QString root = qEnvironmentVariable("MFRUIT_SHELL_HWMON");
    return root.isEmpty() ? u"/sys/class/hwmon"_s : root;
}

bool readAlarm(int fd)
{
    char value = '0';
    if (::lseek(fd, 0, SEEK_SET) < 0 || ::read(fd, &value, 1) != 1)
        return false;
    return value == '1';
}
} // namespace

Power::Power(QObject *parent)
    : QObject(parent)
    , m_watcher(new QDBusServiceWatcher(service, QDBusConnection::systemBus(),
                                        QDBusServiceWatcher::WatchForOwnerChange, this))
    , m_files(new QFileSystemWatcher(this))
{
    QDBusConnection::systemBus().connect(service, displayDevice, dbus::propertiesInterface, u"PropertiesChanged"_s,
                                         this, SLOT(onPropertiesChanged(QString, QVariantMap, QStringList)));
    connect(m_watcher, &QDBusServiceWatcher::serviceOwnerChanged, this, &Power::readBattery);
    // sysfs tells of a change by waking poll() on the file; a plain file, as
    // in the tests, through inotify.
    connect(m_files, &QFileSystemWatcher::fileChanged, this, &Power::readAlarms);
    readBattery();
    watchAlarms();
}

Power::~Power()
{
    for (const Alarm &alarm : std::as_const(m_alarms))
        if (alarm.fd >= 0)
            ::close(alarm.fd);
}

void Power::readBattery()
{
    dbus::getAll(this, service, displayDevice, deviceInterface, [this](const QVariantMap &props, bool) {
        m_battery = props;
        applyBattery(props);
    });
}

void Power::onPropertiesChanged(const QString &interface, const QVariantMap &changed, const QStringList &)
{
    if (interface != deviceInterface)
        return;
    for (auto it = changed.cbegin(); it != changed.cend(); ++it)
        m_battery.insert(it.key(), it.value());
    applyBattery(m_battery);
}

void Power::applyBattery(const QVariantMap &props)
{
    const bool hasBattery = props.value(u"IsPresent"_s).toBool() && props.value(u"Type"_s).toUInt() == typeBattery;
    const int percentage = qRound(props.value(u"Percentage"_s).toDouble());
    const uint state = props.value(u"State"_s).toUInt();
    const bool charging = state == stateCharging || state == stateFullyCharged || state == statePendingCharge;
    // 1 none, 2 discharging (UPS), 3 low, 4 critical, 5 action.
    const uint warningLevel = hasBattery ? props.value(u"WarningLevel"_s).toUInt() : 0;
    if (hasBattery == m_hasBattery && percentage == m_percentage && charging == m_charging
        && warningLevel == m_warningLevel)
        return;
    m_hasBattery = hasBattery;
    m_percentage = percentage;
    m_charging = charging;
    m_warningLevel = warningLevel;
    log();
    Q_EMIT changed();
}

void Power::watchAlarms()
{
    // Every low-voltage alarm the kernel has, on any hardware monitor: on a
    // Raspberry Pi, the firmware's under-voltage flag.
    const QDir root(hwmonRoot());
    const QStringList monitors = root.entryList(QDir::Dirs | QDir::NoDotAndDotDot);
    for (const QString &monitor : monitors) {
        const QDir dir(root.filePath(monitor));
        const QStringList alarms = dir.entryList({u"in*_lcrit_alarm"_s}, QDir::Files);
        for (const QString &name : alarms) {
            Alarm alarm;
            alarm.path = dir.filePath(name);
            alarm.fd = ::open(QFile::encodeName(alarm.path).constData(), O_RDONLY | O_CLOEXEC);
            if (alarm.fd < 0)
                continue;
            readAlarm(alarm.fd); // poll() wakes for changes after a read
            alarm.notifier = new QSocketNotifier(alarm.fd, QSocketNotifier::Exception, this);
            connect(alarm.notifier, &QSocketNotifier::activated, this, &Power::readAlarms);
            m_files->addPath(alarm.path);
            m_alarms.append(alarm);
            qCDebug(lcStatus).noquote() << "power: watching" << alarm.path;
        }
    }
    readAlarms();
}

void Power::readAlarms()
{
    bool underVoltage = false;
    for (const Alarm &alarm : std::as_const(m_alarms))
        underVoltage = readAlarm(alarm.fd) || underVoltage;
    if (underVoltage == m_underVoltage)
        return;
    m_underVoltage = underVoltage;
    log();
    Q_EMIT changed();
}

void Power::log() const
{
    qCDebug(lcStatus).noquote() << "power:" << (m_hasBattery ? u"battery"_s : u"no battery"_s) << m_percentage
                                << (m_charging ? u"charging"_s : u"not charging"_s) << "warning level"
                                << m_warningLevel << (m_underVoltage ? u"under-voltage"_s : u"voltage ok"_s);
}
