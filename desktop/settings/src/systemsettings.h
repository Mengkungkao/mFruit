// The computer's own settings, which only an administrator may change, from
// mfruitos-system (org.mfruitos.System1 on the system bus): the Wi-Fi
// country, the time zone and the clock, the Raspberry Pi's interfaces and
// how it starts; what waits for a restart, and restarting; what the firmware
// says about power and heat; and clearing the downloaded packages. D-Bus
// starts the service on the first call.
//
//     SystemSettings { id: system }
//     ... system.values.wifiCountry, system.set("wifiCountry", "AU")
//
// A change goes through polkit: an administrator at the screen may; anyone
// else is asked for an administrator's password by the desktop. A wrong one
// is failed() with denied true; when they put the prompt away, the change is
// no longer busy and nothing else is said.
#pragma once

#include <QDBusError>
#include <QDateTime>
#include <QObject>
#include <QStringList>
#include <QVariantMap>
#include <QtQml/qqmlregistration.h>

class SystemSettings : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    // The service answered (mfruitos-system is installed).
    Q_PROPERTY(bool available READ available NOTIFY availableChanged)
    // There is no such service: mfruitos-system is not installed.
    Q_PROPERTY(bool missing READ missing NOTIFY availableChanged)
    // The settings it could read, by name.
    Q_PROPERTY(QVariantMap values READ values NOTIFY valuesChanged)
    // The settings being changed now.
    Q_PROPERTY(QStringList busy READ busy NOTIFY busyChanged)
    // The settings changed since the computer started that wait for a
    // restart, by name.
    Q_PROPERTY(QStringList restartNeeded READ restartNeeded NOTIFY restartNeededChanged)
    // What the firmware says about power and heat, when it was last asked:
    // the flags of org.mfruitos.System1.Power.GetThrottled; -1 when it cannot
    // be asked, as on a computer that is not a Raspberry Pi.
    Q_PROPERTY(int throttled READ throttled NOTIFY throttledChanged)
    // The name of the person using Settings, as they log in.
    Q_PROPERTY(QString userName READ userName CONSTANT)

public:
    explicit SystemSettings(QObject *parent = nullptr);

    bool available() const { return m_available; }
    bool missing() const { return m_missing; }
    QVariantMap values() const { return m_values; }
    QStringList busy() const { return m_busy; }
    QStringList restartNeeded() const { return m_restartNeeded; }
    int throttled() const { return m_throttled; }
    static QString userName();

    // Reads every setting again.
    Q_INVOKABLE void refresh();
    // Changes a setting; values follows when the service says it changed.
    Q_INVOKABLE void set(const QString &name, const QVariant &value);
    // Sets the clock, when networkTime is off; busy, done and failed call
    // this "time".
    Q_INVOKABLE void setTime(const QDateTime &time);
    // Asks the firmware about power and heat again.
    Q_INVOKABLE void readThrottled();
    // Restarts the computer; busy and failed call this "restart". It stays
    // busy until the session ends.
    Q_INVOKABLE void restart();
    // Deletes the packages apt has downloaded; busy, done and failed call
    // this "packages". It asks for a password, of an administrator too.
    Q_INVOKABLE void clearPackages();

Q_SIGNALS:
    void availableChanged();
    void valuesChanged();
    void busyChanged();
    void restartNeededChanged();
    void throttledChanged();
    // A change was made; restartNeeded when it waits for a restart.
    void done(const QString &name, bool restartNeeded);
    // A change was not made: message says why; denied when polkit said no.
    void failed(const QString &name, const QString &message, bool denied);

private Q_SLOTS:
    void onChanged(const QVariantMap &values);
    void onPropertiesChanged(const QString &interface, const QVariantMap &changed, const QStringList &invalidated);

private:
    void setBusy(const QString &name, bool busy);
    void onRefused(const QString &name, const QDBusError &error);
    void readRestartNeeded();
    void setRestartNeeded(const QStringList &names);

    bool m_available = false;
    bool m_missing = false;
    QVariantMap m_values;
    QStringList m_busy;
    QStringList m_restartNeeded;
    int m_throttled = -1;
    bool m_askingThrottled = false;
};
