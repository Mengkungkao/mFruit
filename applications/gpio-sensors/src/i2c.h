// The I2C bus on the header, through the helper: what is on it, and the
// sensor that is being read.
#pragma once

#include <QJsonObject>
#include <QObject>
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
    // ("0x76"), sensors ("BME280 or BMP280", or ""), used (by a driver)}.
    Q_PROPERTY(bool scanned READ scanned NOTIFY changed)
    Q_PROPERTY(QVariantList devices READ devices NOTIFY changed)
    // Why it did not: denied, no-bus, stuck, error; or "".
    Q_PROPERTY(QString scanProblem READ scanProblem NOTIFY changed)

    // The sensor that is being read; -1 for none.
    Q_PROPERTY(int address READ address NOTIFY changed)
    // Its name, once that is known.
    Q_PROPERTY(QString sensor READ sensor NOTIFY changed)
    // {name, value, unit}, as text.
    Q_PROPERTY(QVariantList values READ values NOTIFY changed)
    // gone (it does not answer), unknown (it is none), stopped (its program
    // was opened in Thonny); or "".
    Q_PROPERTY(QString sensorProblem READ sensorProblem NOTIFY changed)

    // What to do the same with: that of the sensor, or that of the scan.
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
    QString file() const { return m_address >= 0 ? m_sensorFile : m_scanFile; }
    QString program() const { return m_address >= 0 ? m_sensorProgram : m_scanProgram; }

    void setBus(int bus, const QString &wires);
    // What the helper says; false when it is about something else.
    bool hear(const QJsonObject &event);
    // The helper was started again: it goes on.
    void resume();
    // Stops reading, and keeps what is shown.
    void pause();

    Q_INVOKABLE void scan();
    Q_INVOKABLE void read(int address);
    Q_INVOKABLE void stop();

Q_SIGNALS:
    void changed();

private:
    void forgetSensor();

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
};
