// Power for the status bar: the battery, from UPower's display device on the
// system bus, and the kernel's low-voltage alarms (a Raspberry Pi's
// under-voltage warning is one). UPower's PropertiesChanged signals and the
// kernel's notifications on the alarm files say when something changes:
// nothing is polled.
#pragma once

#include <QList>
#include <QObject>
#include <QVariantMap>
#include <QtQml/qqmlregistration.h>

class QDBusServiceWatcher;
class QFileSystemWatcher;
class QSocketNotifier;

class Power : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON
    // A battery is present.
    Q_PROPERTY(bool hasBattery READ hasBattery NOTIFY changed)
    Q_PROPERTY(int percentage READ percentage NOTIFY changed)
    Q_PROPERTY(bool charging READ charging NOTIFY changed)
    // UPower's warning: the battery is low, or critically low.
    Q_PROPERTY(bool batteryLow READ batteryLow NOTIFY changed)
    Q_PROPERTY(bool batteryCritical READ batteryCritical NOTIFY changed)
    // The supply voltage is too low (on a Raspberry Pi: the power supply
    // cannot give enough current).
    Q_PROPERTY(bool underVoltage READ underVoltage NOTIFY changed)
    // Something the person should see: under-voltage or a low battery.
    Q_PROPERTY(bool warning READ warning NOTIFY changed)

public:
    explicit Power(QObject *parent = nullptr);
    ~Power() override;

    bool hasBattery() const { return m_hasBattery; }
    int percentage() const { return m_percentage; }
    bool charging() const { return m_charging; }
    bool batteryLow() const { return m_warningLevel >= 3; }
    bool batteryCritical() const { return m_warningLevel >= 4; }
    bool underVoltage() const { return m_underVoltage; }
    bool warning() const { return m_underVoltage || batteryLow(); }

Q_SIGNALS:
    void changed();

private Q_SLOTS:
    void onPropertiesChanged(const QString &interface, const QVariantMap &changed, const QStringList &invalidated);

private:
    void readBattery();
    void applyBattery(const QVariantMap &props);
    void watchAlarms();
    void readAlarms();
    void log() const;

    QDBusServiceWatcher *m_watcher;
    QString m_displayDevice;
    QVariantMap m_battery;

    struct Alarm
    {
        QString path;
        int fd = -1;
        QSocketNotifier *notifier = nullptr;
    };
    QList<Alarm> m_alarms;
    QFileSystemWatcher *m_files;

    bool m_hasBattery = false;
    int m_percentage = 0;
    bool m_charging = false;
    uint m_warningLevel = 0;
    bool m_underVoltage = false;
};
