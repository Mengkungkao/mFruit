#include "i2c.h"
#include "helper.h"

#include <QJsonArray>

using namespace Qt::StringLiterals;

I2c::I2c(Helper *helper, QObject *parent)
    : QObject(parent)
    , m_helper(helper)
{
}

void I2c::setBus(int bus, const QString &wires)
{
    if (bus == m_bus && wires == m_wires)
        return;
    m_bus = bus;
    m_wires = wires;
    Q_EMIT changed();
}

void I2c::scan()
{
    if (m_bus < 0 || m_scanning)
        return;
    m_scanning = true;
    m_helper->tell({{u"do"_s, u"scan"_s}, {u"bus"_s, m_bus}});
    Q_EMIT changed();
}

void I2c::read(int address)
{
    if (m_bus < 0)
        return;
    forgetSensor();
    m_address = address;
    m_helper->tell({{u"do"_s, u"sensor"_s}, {u"bus"_s, m_bus}, {u"address"_s, address}});
    Q_EMIT changed();
}

void I2c::stop()
{
    if (m_address < 0)
        return;
    m_helper->tell({{u"do"_s, u"sensor"_s}});
    m_address = -1;
    forgetSensor();
    Q_EMIT changed();
}

void I2c::pause()
{
    if (m_address < 0)
        return;
    m_helper->tell({{u"do"_s, u"sensor"_s}});
    m_values.clear();
    m_sensorProblem = u"stopped"_s;
    Q_EMIT changed();
}

void I2c::resume()
{
    if (m_scanning) {
        // Its answer will not come.
        m_scanning = false;
        m_scanProblem = u"error"_s;
        Q_EMIT changed();
    }
    if (m_address >= 0 && m_sensorProblem != u"stopped"_s)
        m_helper->tell({{u"do"_s, u"sensor"_s}, {u"bus"_s, m_bus}, {u"address"_s, m_address}});
}

bool I2c::hear(const QJsonObject &event)
{
    const QString what = event.value(u"event").toString();
    if (what == u"found") {
        m_scanning = false;
        m_scanned = true;
        m_scanProblem.clear();
        m_devices.clear();
        for (const QJsonValue &device : event.value(u"devices").toArray()) {
            QStringList sensors;
            for (const QJsonValue &sensor : device[u"sensors"].toArray())
                sensors << sensor.toString();
            const int address = device[u"address"].toInt();
            m_devices.append(QVariantMap{{u"address"_s, address},
                                         {u"name"_s, u"0x%1"_s.arg(address, 2, 16, '0'_L1)},
                                         {u"sensors"_s, sensors.join(u" or "_s)},
                                         {u"used"_s, device[u"used"].toBool()}});
        }
        m_scanFile = event.value(u"file").toString();
        m_scanProgram = event.value(u"program").toString();
    } else if (what == u"scan-failed") {
        m_scanning = false;
        m_scanned = false;
        m_devices.clear();
        m_scanProblem = event.value(u"why").toString();
    } else if (what == u"sensor" || what == u"reading" || what == u"sensor-failed") {
        // Said before it heard that it should read another one, or none.
        if (event.value(u"address").toInt(-1) != m_address || m_sensorProblem == u"stopped"_s)
            return true;
        if (what == u"sensor-failed") {
            m_sensorProblem = event.value(u"why").toString();
            m_values.clear();
        } else {
            m_sensor = event.value(u"sensor").toString();
            m_sensorProblem.clear();
            if (what == u"sensor") {
                m_sensorFile = event.value(u"file").toString();
                m_sensorProgram = event.value(u"program").toString();
            } else {
                m_values = event.value(u"values").toArray().toVariantList();
            }
        }
    } else {
        return false;
    }
    Q_EMIT changed();
    return true;
}

void I2c::forgetSensor()
{
    m_sensor.clear();
    m_values.clear();
    m_sensorProblem.clear();
    m_sensorFile.clear();
    m_sensorProgram.clear();
}
