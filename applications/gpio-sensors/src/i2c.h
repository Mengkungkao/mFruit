// The I2C bus on the header, through the helper: what is on it, and the
// sensor that is being read.
#pragma once

#include "history.h"

#include <QElapsedTimer>
#include <QJsonObject>
#include <QObject>
#include <QQuaternion>
#include <QString>
#include <QVariantList>
#include <QtQmlIntegration>

class Helper;

class I2c : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("Bench has it")

    // Its number; -1 while I2C is off.
    Q_PROPERTY(int bus READ bus NOTIFY changed)
    // Where its wires go: "SDA to pin 3, SCL to pin 5".
    Q_PROPERTY(QString wires READ wires NOTIFY changed)
    Q_PROPERTY(bool scanning READ scanning NOTIFY changed)
    // There was a scan, and devices is what it found: {address, name
    // ("0x76"), sensors ("BME280 or BMP280", or ""), used (by a driver), values
    // (how many it has, at most), turns (it can say how it is held)}.
    Q_PROPERTY(bool scanned READ scanned NOTIFY changed)
    Q_PROPERTY(QVariantList devices READ devices NOTIFY devicesChanged)
    // Why it did not: denied, no-bus, stuck, error; or "".
    Q_PROPERTY(QString scanProblem READ scanProblem NOTIFY changed)

    // The sensor that was chosen; -1 for none.
    Q_PROPERTY(int address READ address NOTIFY changed)
    // It is read, and not stopped.
    Q_PROPERTY(bool reading READ reading NOTIFY changed)
    // Its name, once that is known.
    Q_PROPERTY(QString sensor READ sensor NOTIFY changed)
    // {name, value, unit}, as text; what it said last.
    Q_PROPERTY(QVariantList values READ values NOTIFY valuesChanged)
    // gone (it does not answer), unknown (it is none), stopped, thonny (stopped,
    // as its program was opened there); or "".
    Q_PROPERTY(QString sensorProblem READ sensorProblem NOTIFY changed)
    // What it said before, and the graphs of that: {name, unit, values (their
    // places in values: X, Y and Z share one), least (what a graph shows at
    // least from bottom to top)}.
    Q_PROPERTY(History *history READ history CONSTANT)
    Q_PROPERTY(QVariantList graphs READ graphs NOTIFY graphsChanged)

    // It says how it is held: the turn from the sensor to the room.
    Q_PROPERTY(bool turns READ turns NOTIFY turnsChanged)
    Q_PROPERTY(QQuaternion attitude READ attitude NOTIFY attitudeChanged)

    // It can be calibrated, and that is going on.
    Q_PROPERTY(bool calibrates READ calibrates NOTIFY changed)
    Q_PROPERTY(bool calibrating READ calibrating NOTIFY changed)
    // How that ended: done, moved, tilted, gone; or "".
    Q_PROPERTY(QString calibration READ calibration NOTIFY changed)

    // The pin that goes with a value: {value (its place), above, limit, back
    // (where it goes off again), gpio, on}; empty without one.
    Q_PROPERTY(QVariantMap rule READ rule NOTIFY ruleChanged)
    // Why it ended, or could not begin: busy, pin (it was used on the page of
    // the pins), error; or "".
    Q_PROPERTY(QString ruleProblem READ ruleProblem NOTIFY ruleChanged)

    // What to do the same with: that of the rule, the sensor, or the scan.
    Q_PROPERTY(QString file READ file NOTIFY changed)
    Q_PROPERTY(QString program READ program NOTIFY changed)

public:
    explicit I2c(Helper *helper, QObject *parent = nullptr);

    int bus() const { return m_bus; }
    QString wires() const { return m_wires; }
    bool scanning() const { return m_scanning; }
    bool scanned() const { return m_scanned; }
    QVariantList devices() const { return m_devices; }
    QString scanProblem() const { return m_scanProblem; }
    int address() const { return m_address; }
    QString sensor() const { return m_sensor; }
    QVariantList values() const { return m_values; }
    QString sensorProblem() const { return m_sensorProblem; }
    bool reading() const { return m_address >= 0 && !paused() && m_sensorProblem != QLatin1StringView("unknown"); }
    History *history() { return &m_history; }
    QVariantList graphs() const { return m_graphs; }
    bool turns() const { return m_turns; }
    QQuaternion attitude() const { return m_attitude; }
    bool calibrates() const { return m_calibrates; }
    bool calibrating() const { return m_calibrating; }
    QString calibration() const { return m_calibration; }
    QVariantMap rule() const { return m_rule; }
    QString ruleProblem() const { return m_ruleProblem; }
    QString file() const;
    QString program() const;

    void setBus(int bus, const QString &wires);
    // What the helper says; false when it is about something else.
    bool hear(const QJsonObject &event);
    // The helper was started again: it goes on.
    void resume();
    // Stops reading for its program in Thonny, and keeps what is shown.
    void lend();

    Q_INVOKABLE void scan();
    Q_INVOKABLE void read(int address);
    // Reads none, and forgets the one there was.
    Q_INVOKABLE void stop();
    // Stops reading, and keeps what is shown.
    Q_INVOKABLE void pause();
    Q_INVOKABLE void goOn();
    // Sets the sensor up again, with empty graphs. What was calibrated stays.
    Q_INVOKABLE void restart();
    // It lies still and flat.
    Q_INVOKABLE void calibrate();
    // Turns a pin on while a value is above, or below, a number.
    Q_INVOKABLE void control(int value, bool above, double limit, int gpio);
    Q_INVOKABLE void endControl();

Q_SIGNALS:
    void changed();
    void devicesChanged();
    void valuesChanged();
    void graphsChanged();
    void turnsChanged();
    void attitudeChanged();
    void ruleChanged();

private:
    void forgetSensor();
    void ask();
    void pauseFor(const QString &why);
    bool paused() const;
    void setValues(const QVariantList &values);
    void setGraphs(const QVariantList &graphs);
    void setRule(const QVariantMap &rule, const QString &problem = {});

    Helper *m_helper;
    int m_bus = -1;
    QString m_wires;
    bool m_scanning = false;
    bool m_scanned = false;
    QVariantList m_devices;
    QString m_scanProblem;
    QString m_scanFile;
    QString m_scanProgram;
    int m_address = -1;
    QString m_sensor;
    QVariantList m_values;
    QString m_sensorProblem;
    QString m_sensorFile;
    QString m_sensorProgram;
    QElapsedTimer m_clock;
    History m_history;
    QVariantList m_graphs;
    bool m_turns = false;
    QQuaternion m_attitude;
    bool m_calibrates = false;
    bool m_calibrating = false;
    QString m_calibration;
    QVariantMap m_rule;
    QString m_ruleProblem;
};
