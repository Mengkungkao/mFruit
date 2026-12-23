// The network connection for the status bar, from NetworkManager on the
// system bus. It reads the primary connection and, for Wi-Fi, the access
// point's signal strength, and follows them through NetworkManager's
// PropertiesChanged signals: nothing is polled. Control Centre turns Wi-Fi
// on and off through NetworkManager, which asks polkit: the active local
// session may.
#pragma once

#include <QDBusObjectPath>
#include <QObject>
#include <QVariantMap>
#include <QtQml/qqmlregistration.h>

class QDBusServiceWatcher;

class Network : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON
    // NetworkManager runs.
    Q_PROPERTY(bool available READ available NOTIFY changed)
    // "wifi", "ethernet", "other" or "none".
    Q_PROPERTY(QString kind READ kind NOTIFY changed)
    // 0 to 100, for Wi-Fi.
    Q_PROPERTY(int strength READ strength NOTIFY changed)
    // The Wi-Fi network's name, or the connection's.
    Q_PROPERTY(QString name READ name NOTIFY changed)
    // Wi-Fi is on (NetworkManager's WirelessEnabled).
    Q_PROPERTY(bool wifiEnabled READ wifiEnabled NOTIFY changed)

public:
    explicit Network(QObject *parent = nullptr);

    bool available() const { return m_available; }
    QString kind() const { return m_kind; }
    int strength() const { return m_strength; }
    QString name() const { return m_name; }
    bool wifiEnabled() const { return m_wifiEnabled; }

    // Turns Wi-Fi on or off; wifiEnabled follows when NetworkManager says so.
    Q_INVOKABLE void setWifiEnabled(bool enabled);

Q_SIGNALS:
    void changed();

private Q_SLOTS:
    void onPropertiesChanged(const QString &interface, const QVariantMap &changed, const QStringList &invalidated);

private:
    void refresh();
    void readConnection(const QString &path);
    void readDevice(const QString &path);
    void readAccessPoint(const QString &path);
    void follow(QString &current, const QString &path);
    void set(bool available, const QString &kind, int strength, const QString &name);
    void setWifi(bool enabled);

    QDBusServiceWatcher *m_watcher;
    // The objects whose PropertiesChanged signals are followed.
    QString m_connectionPath;
    QString m_devicePath;
    QString m_accessPointPath;
    // Bumped on every refresh, so late replies to an old one are dropped.
    int m_generation = 0;
    QString m_connectionName;

    bool m_available = false;
    QString m_kind = QStringLiteral("none");
    int m_strength = 0;
    QString m_name;
    bool m_wifiEnabled = false;
};
