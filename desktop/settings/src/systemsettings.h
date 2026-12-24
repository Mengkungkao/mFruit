// The computer's own settings, which only an administrator may change, from
// mfruitos-system (org.mfruitos.System1 on the system bus): the Wi-Fi
// country here; the computer's name, the time zone and the Raspberry Pi's
// interfaces on later pages. D-Bus starts the service on the first call.
//
//     SystemSettings { id: system }
//     ... system.values.wifiCountry, system.set("wifiCountry", "AU")
//
// A change goes through polkit: an administrator at the screen may; anyone
// else gets failed() with denied true, until the desktop can ask for an
// administrator's password.
#pragma once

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

public:
    explicit SystemSettings(QObject *parent = nullptr);

    bool available() const { return m_available; }
    bool missing() const { return m_missing; }
    QVariantMap values() const { return m_values; }
    QStringList busy() const { return m_busy; }

    // Reads every setting again.
    Q_INVOKABLE void refresh();
    // Changes a setting; values follows when the service says it changed.
    Q_INVOKABLE void set(const QString &name, const QVariant &value);

Q_SIGNALS:
    void availableChanged();
    void valuesChanged();
    void busyChanged();
    // A change was made; restartNeeded when it waits for a restart.
    void done(const QString &name, bool restartNeeded);
    // A change was not made: message says why; denied when polkit said no.
    void failed(const QString &name, const QString &message, bool denied);

private Q_SLOTS:
    void onChanged(const QVariantMap &values);

private:
    void setBusy(const QString &name, bool busy);

    bool m_available = false;
    bool m_missing = false;
    QVariantMap m_values;
    QStringList m_busy;
};
