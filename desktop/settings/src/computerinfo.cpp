#include "computerinfo.h"
#include "computerlogic.h"
#include "logging.h"

#include <QDir>
#include <QFile>

using namespace Qt::StringLiterals;

ComputerInfo::ComputerInfo(QObject *parent)
    : QObject(parent)
{
    setRoot(m_root);
}

void ComputerInfo::setRoot(const QString &root)
{
    m_root = root;
    // The device tree ends its strings with a NUL.
    m_model = QString::fromUtf8(read(u"proc/device-tree/model"_s).replace('\0', "")).trimmed();
    m_memory = ComputerLogic::memoryText(read(u"proc/meminfo"_s));
    m_version = ComputerLogic::versionText(read(u"etc/os-release"_s));
    m_sensor = findSensor();
    qCDebug(lcSettings).noquote() << "computer:" << m_model << m_memory << m_version << "sensor" << m_sensor;
    Q_EMIT changed();
    refresh();
}

QByteArray ComputerInfo::read(const QString &path) const
{
    QFile file(QDir(m_root).filePath(path));
    return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
}

// The thermal zone of the processor, by its type ("cpu-thermal" on a
// Raspberry Pi); the first, when none says so.
QString ComputerInfo::findSensor() const
{
    const QString folder = u"sys/class/thermal"_s;
    const QStringList zones = QDir(QDir(m_root).filePath(folder)).entryList({u"thermal_zone*"_s}, QDir::Dirs);
    for (const QString &zone : zones) {
        if (read(folder + u'/' + zone + u"/type"_s).toLower().startsWith("cpu"))
            return folder + u'/' + zone + u"/temp"_s;
    }
    return zones.isEmpty() ? QString() : folder + u'/' + zones.first() + u"/temp"_s;
}

void ComputerInfo::refresh()
{
    const QString temperature = m_sensor.isEmpty() ? QString() : ComputerLogic::temperatureText(read(m_sensor));
    if (temperature == m_temperature)
        return;
    m_temperature = temperature;
    Q_EMIT temperatureChanged();
}

QString ComputerInfo::throttlingText(int flags)
{
    return ComputerLogic::throttlingText(flags);
}

QString ComputerInfo::throttlingAdvice(int flags)
{
    return ComputerLogic::throttlingAdvice(flags);
}

QString ComputerInfo::nameProblem(const QString &name)
{
    return ComputerLogic::nameProblem(name);
}
