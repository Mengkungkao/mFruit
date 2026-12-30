#include "i2c.h"
#include "helper.h"

#include <QJsonArray>
#include <QRegularExpression>

#include <cmath>

using namespace Qt::StringLiterals;

namespace {

// Which values go in a graph together: "Accel X", "Accel Y" and "Accel Z" do.
QVariantList graphsOf(const QVariantList &values)
{
    static const QRegularExpression axis(u"^(.+) [XYZ]$"_s);
    QVariantList graphs;
    for (int i = 0; i < values.size(); ++i) {
        const QVariantMap value = values.at(i).toMap();
        const QRegularExpressionMatch match = axis.match(value.value(u"name"_s).toString());
        const QString name = match.hasMatch() ? match.captured(1) : value.value(u"name"_s).toString();
        if (match.hasMatch() && !graphs.isEmpty() && graphs.last().toMap().value(u"name"_s) == name) {
            QVariantMap graph = graphs.last().toMap();
            graph[u"values"_s] = graph.value(u"values"_s).toList() << i;
            graphs.last() = graph;
            continue;
        }
        // Twenty steps of the last digit.
        const QString text = value.value(u"value"_s).toString();
        const qsizetype point = text.indexOf(u'.');
        const int decimals = point < 0 ? 0 : int(text.size() - point - 1);
        graphs.append(QVariantMap{{u"name"_s, name},
                                  {u"unit"_s, value.value(u"unit"_s)},
                                  {u"values"_s, QVariantList{i}},
                                  {u"least"_s, 20 / std::pow(10.0, decimals)}});
    }
    return graphs;
}

} // namespace

I2c::I2c(Helper *helper, QObject *parent)
    : QObject(parent)
    , m_helper(helper)
{
    m_clock.start();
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
    ask();
    Q_EMIT changed();
}

void I2c::ask()
{
    m_helper->tell({{u"do"_s, u"sensor"_s}, {u"bus"_s, m_bus}, {u"address"_s, m_address}});
}

void I2c::stop()
{
    if (m_address < 0)
        return;
    endControl();
    m_helper->tell({{u"do"_s, u"sensor"_s}});
    m_address = -1;
    forgetSensor();
    Q_EMIT changed();
}

bool I2c::paused() const
{
    return m_sensorProblem == u"stopped" || m_sensorProblem == u"thonny";
}

void I2c::pause()
{
    pauseFor(u"stopped"_s);
}

void I2c::lend()
{
    // Its program needs the pin as well.
    endControl();
    pauseFor(u"thonny"_s);
}

void I2c::pauseFor(const QString &why)
{
    if (m_address < 0)
        return;
    if (!paused())
        m_helper->tell({{u"do"_s, u"sensor"_s}});
    m_calibrating = false;
    m_calibration.clear();
    m_sensorProblem = why;
    Q_EMIT changed();
}

void I2c::goOn()
{
    if (m_address < 0 || m_bus < 0 || !paused())
        return;
    m_sensorProblem.clear();
    ask();
    Q_EMIT changed();
}

void I2c::restart()
{
    if (m_address < 0 || m_bus < 0)
        return;
    m_sensorProblem.clear();
    m_calibrating = false;
    m_calibration.clear();
    m_history.clear();
    ask();
    Q_EMIT changed();
}

void I2c::calibrate()
{
    if (!reading() || !m_calibrates || m_calibrating)
        return;
    m_calibrating = true;
    m_calibration.clear();
    m_helper->tell({{u"do"_s, u"calibrate"_s}});
    Q_EMIT changed();
}

void I2c::control(int value, bool above, double limit, int gpio)
{
    if (!reading() || m_sensor.isEmpty())
        return;
    setRule({});
    m_helper->tell({{u"do"_s, u"rule"_s}, {u"value"_s, value}, {u"above"_s, above}, {u"limit"_s, limit},
                    {u"gpio"_s, gpio}});
}

void I2c::endControl()
{
    if (!m_rule.isEmpty())
        m_helper->tell({{u"do"_s, u"rule"_s}});
}

void I2c::setRule(const QVariantMap &rule, const QString &problem)
{
    if (rule == m_rule && problem == m_ruleProblem)
        return;
    m_rule = rule;
    m_ruleProblem = problem;
    Q_EMIT ruleChanged();
    // The program is the rule's, or no longer.
    Q_EMIT changed();
}

QString I2c::file() const
{
    return !m_rule.isEmpty() ? m_rule.value(u"file"_s).toString() : m_address >= 0 ? m_sensorFile : m_scanFile;
}

QString I2c::program() const
{
    return !m_rule.isEmpty() ? m_rule.value(u"program"_s).toString()
                             : m_address >= 0 ? m_sensorProgram : m_scanProgram;
}

void I2c::resume()
{
    if (!m_rule.isEmpty())
        setRule({}, u"error"_s);
    if (m_scanning) {
        // Its answer will not come.
        m_scanning = false;
        m_scanProblem = u"error"_s;
    }
    m_calibrating = false;
    if (m_address >= 0 && !paused())
        ask();
    Q_EMIT changed();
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
                                         {u"used"_s, device[u"used"].toBool()},
                                         {u"values"_s, device[u"values"].toInt()},
                                         {u"turns"_s, device[u"turns"].toBool()}});
        }
        m_scanFile = event.value(u"file").toString();
        m_scanProgram = event.value(u"program").toString();
        Q_EMIT devicesChanged();
    } else if (what == u"scan-failed") {
        m_scanning = false;
        m_scanned = false;
        m_devices.clear();
        m_scanProblem = event.value(u"why").toString();
        Q_EMIT devicesChanged();
    } else if (what == u"sensor" || what == u"reading" || what == u"sensor-failed" || what == u"motion"
               || what == u"calibrated" || what == u"calibration-failed") {
        // Said before it heard that it should read another one, or none.
        if (event.value(u"address").toInt(-1) != m_address || paused())
            return true;
        if (what == u"motion") {
            const QJsonArray q = event.value(u"q").toArray();
            m_attitude = QQuaternion(q.at(0).toDouble(), q.at(1).toDouble(), q.at(2).toDouble(), q.at(3).toDouble());
            Q_EMIT attitudeChanged();
            if (!m_turns) {
                m_turns = true;
                Q_EMIT turnsChanged();
            }
            return true;
        }
        if (what == u"reading") {
            const QVariantList values = event.value(u"values").toArray().toVariantList();
            QList<double> numbers;
            for (const QVariant &value : values)
                numbers << value.toMap().value(u"value"_s).toString().toDouble();
            // Before the graphs, which show it.
            m_history.add(m_clock.elapsed(), numbers);
            setValues(values);
            setGraphs(graphsOf(values));
            // Several times a second: only what is new is told.
            if (m_sensorProblem.isEmpty() && m_sensor == event.value(u"sensor").toString())
                return true;
            m_sensor = event.value(u"sensor").toString();
            m_sensorProblem.clear();
        } else if (what == u"sensor") {
            m_sensor = event.value(u"sensor").toString();
            m_sensorProblem.clear();
            m_calibrates = event.value(u"calibrates").toBool();
            m_sensorFile = event.value(u"file").toString();
            m_sensorProgram = event.value(u"program").toString();
        } else if (what == u"sensor-failed") {
            m_sensorProblem = event.value(u"why").toString();
            setValues({});
        } else {
            m_calibrating = false;
            m_calibration = what == u"calibrated" ? u"done"_s : event.value(u"why").toString();
        }
    } else if (what == u"rule") {
        QVariantMap rule = event.toVariantMap();
        rule.remove(u"event"_s);
        setRule(rule);
        return true;
    } else if (what == u"rule-ended") {
        const QString why = event.value(u"why").toString();
        setRule({}, why == u"asked" ? QString() : why);
        return true;
    } else {
        return false;
    }
    Q_EMIT changed();
    return true;
}

void I2c::setValues(const QVariantList &values)
{
    if (values == m_values)
        return;
    m_values = values;
    Q_EMIT valuesChanged();
}

void I2c::setGraphs(const QVariantList &graphs)
{
    if (graphs == m_graphs)
        return;
    m_graphs = graphs;
    Q_EMIT graphsChanged();
}

void I2c::forgetSensor()
{
    m_sensor.clear();
    m_sensorProblem.clear();
    m_sensorFile.clear();
    m_sensorProgram.clear();
    m_calibrates = false;
    m_calibrating = false;
    m_calibration.clear();
    m_history.clear();
    setRule({});
    setValues({});
    setGraphs({});
    if (m_turns) {
        m_turns = false;
        Q_EMIT turnsChanged();
    }
}
