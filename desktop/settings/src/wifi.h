// Wi-Fi, from NetworkManager on the system bus: whether it is on, the
// network joined, the networks in range and the ones joined before (saved
// as NetworkManager connections). It follows NetworkManager's signals; the
// only thing it repeats is a scan, every 10 seconds while the page shows
// (active), as a phone does.
//
// Joining a network NetworkManager does not know adds a connection for it
// with the password, for everyone on the computer, as Raspberry Pi OS's own
// network menu does; if joining fails the connection is taken away again.
// That, and forgetting a network, is up to polkit: on Raspberry Pi OS an
// administrator at the screen may; anyone else is asked for an
// administrator's password by the desktop. This asks polkit first (see
// polkitask.h): a prompt put away changes nothing and says nothing.
#pragma once

#include "wifilogic.h"

#include <QAbstractListModel>
#include <QDBusMessage>
#include <QHash>
#include <QObject>
#include <QStringList>
#include <QTimer>
#include <QtQml/qqmlregistration.h>
#include <optional>

class QDBusServiceWatcher;

// The networks in range, but for the one joined: one row a name, in the
// order of their names.
class WifiNetworks : public QAbstractListModel
{
    Q_OBJECT
    QML_ANONYMOUS
    Q_PROPERTY(int count READ rowCount NOTIFY countChanged)

public:
    enum Role { SsidRole = Qt::UserRole + 1, StrengthRole, BarsRole, SecurityRole, SecuredRole, SupportedRole,
                KnownRole, JoiningRole };

    struct Row {
        WifiLogic::Network network;
        bool known = false;
        bool joining = false;

        bool operator==(const Row &other) const = default;
    };

    using QAbstractListModel::QAbstractListModel;

    int rowCount(const QModelIndex &parent = {}) const override;
    QVariant data(const QModelIndex &index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;

    // Changes the rows to these, row by row, so the list keeps what has not
    // changed (and the keyboard focus on it).
    void update(const QList<Row> &rows);
    const QList<Row> &rows() const { return m_rows; }

Q_SIGNALS:
    void countChanged();

private:
    QList<Row> m_rows;
};

class Wifi : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    // NetworkManager runs.
    Q_PROPERTY(bool available READ available NOTIFY changed)
    // The computer has a Wi-Fi device NetworkManager looks after.
    Q_PROPERTY(bool hasDevice READ hasDevice NOTIFY changed)
    // Wi-Fi is on (NetworkManager's WirelessEnabled); turning it off or on
    // shows at once, and goes back if NetworkManager says no.
    Q_PROPERTY(bool enabled READ enabled NOTIFY changed)
    // No switch or rfkill block keeps the radio off.
    Q_PROPERTY(bool hardwareEnabled READ hardwareEnabled NOTIFY changed)
    // The network joined, its signal (0 to 100) and its security; "" when none.
    Q_PROPERTY(QString current READ current NOTIFY changed)
    Q_PROPERTY(int currentStrength READ currentStrength NOTIFY changed)
    Q_PROPERTY(QString currentSecurity READ currentSecurity NOTIFY changed)
    // The network joined, once more: whether it is joined by itself when in
    // range, its band ("5 GHz"), and the computer's address on it, its
    // router and its name servers (IPv4), and the Wi-Fi device's own
    // address. Each is "" while it is not known.
    Q_PROPERTY(bool autoJoin READ autoJoin NOTIFY changed)
    Q_PROPERTY(QString band READ band NOTIFY changed)
    Q_PROPERTY(QString address READ address NOTIFY changed)
    Q_PROPERTY(QString router READ router NOTIFY changed)
    Q_PROPERTY(QString dns READ dns NOTIFY changed)
    Q_PROPERTY(QString hardwareAddress READ hardwareAddress NOTIFY changed)
    // The network being joined, or "".
    Q_PROPERTY(QString joining READ joining NOTIFY changed)
    // What the list of pages shows for Wi-Fi: "Off", "Not Connected" or the
    // network's name.
    Q_PROPERTY(QString summary READ summary NOTIFY changed)
    Q_PROPERTY(WifiNetworks *networks READ networks CONSTANT)
    // The networks joined before, by name, sorted.
    Q_PROPERTY(QStringList known READ known NOTIFY changed)
    // A scan was asked for and its results have not come yet.
    Q_PROPERTY(bool scanning READ scanning NOTIFY changed)
    // The page shows: scan now and every 10 seconds.
    Q_PROPERTY(bool active READ active WRITE setActive NOTIFY activeChanged)

public:
    explicit Wifi(QObject *parent = nullptr);

    bool available() const { return m_available; }
    bool hasDevice() const { return !m_device.isEmpty(); }
    bool enabled() const { return m_enabled; }
    bool hardwareEnabled() const { return m_hardwareEnabled; }
    QString current() const { return m_current; }
    int currentStrength() const;
    QString currentSecurity() const;
    bool autoJoin() const { return m_saved.value(m_currentConnection).autoJoin; }
    QString band() const;
    QString address() const { return m_address; }
    QString router() const { return m_router; }
    QString dns() const { return m_dns; }
    QString hardwareAddress() const { return m_hardwareAddress; }
    QString joining() const;
    QString summary() const;
    WifiNetworks *networks() const { return m_networks; }
    QStringList known() const;
    bool scanning() const { return m_scanning; }
    bool active() const { return m_active; }
    void setActive(bool active);

    Q_INVOKABLE void setEnabled(bool enabled);
    Q_INVOKABLE void scan();
    // Joins a network in range: one joined before at once; an open one at
    // once; otherwise with the password, or asks for it (passwordNeeded).
    // A password given for a network joined before replaces the old one.
    Q_INVOKABLE void join(const QString &ssid, const QString &password = QString());
    // Joins a network that does not say its name; security is "open",
    // "psk" or "sae".
    Q_INVOKABLE void joinHidden(const QString &ssid, const QString &security, const QString &password);
    // Forgets a network joined before: NetworkManager's connections for it
    // go, and it is left if joined.
    Q_INVOKABLE void forget(const QString &ssid);
    // Whether the network joined is joined by itself from now on. It stays
    // joined. Shows at once, and goes back if it could not be changed.
    Q_INVOKABLE void setAutoJoin(bool on);
    // What is wrong with a password for a network secured so, or "".
    Q_INVOKABLE QString passwordProblem(const QString &security, const QString &password) const;
    // The security of a network in range ("" when it is not).
    Q_INVOKABLE QString securityOf(const QString &ssid) const;
    // A signal of strength 0 to 100 in bars, 1 to 3.
    Q_INVOKABLE int barsFor(int strength) const { return WifiLogic::bars(strength); }

Q_SIGNALS:
    void changed();
    void activeChanged();
    // Joining a network needs its password: ask for it, and join again
    // with it. wrong when the one given did not work.
    void passwordNeeded(const QString &ssid, const QString &security, bool wrong);
    void joined(const QString &ssid);
    // Something asked for did not happen: message says why.
    void failed(const QString &ssid, const QString &message);

private Q_SLOTS:
    void onPropertiesChanged(const QString &interface, const QVariantMap &changed, const QStringList &invalidated,
                             const QDBusMessage &message);
    void onDeviceAdded(const QDBusMessage &message);
    void onAccessPointAdded(const QDBusMessage &message);
    void onAccessPointRemoved(const QDBusMessage &message);
    void onStateChanged(uint state, uint old, uint reason);
    void onConnectionsChanged();
    void onConnectionUpdated(const QDBusMessage &message);

private:
    struct Saved {
        QByteArray ssid;
        QString id;
        // NetworkManager joins it by itself.
        bool autoJoin = false;
    };
    // A join this page started, followed until it works or fails.
    struct Attempt {
        QString ssid;
        QString security;
        QString connection; // the saved connection activated
        QString active;     // the active connection
        bool created = false;
    };

    void refresh();
    void readManager();
    void pickDevice(const QStringList &devices);
    void readDevice();
    void readAccessPoints(const QStringList &paths);
    void readAccessPoint(const QString &path);
    void readConnections();
    void readConnection(const QString &path, int generation);
    void setDevice(const QString &path);
    QString currentAccessPoint() const;
    void readActive(const QString &active);
    void readAddresses(const QString &config);
    void setAddresses(const QVariantMap &config);
    void writeAutoJoin(const QString &connection, bool on);
    void updateCurrent();
    void updateNetworks();
    void startAttempt(const Attempt &attempt);
    void endAttempt(bool ok, uint reason);
    void joinNew(const QString &ssid, const QString &security, const QString &password, bool hidden);
    void addAndActivate(const QString &ssid, const NMSettings &settings, const QString &security,
                        const QString &accessPoint);
    QStringList savedPaths(const QString &ssid) const;
    QString accessPointFor(const QString &ssid) const;
    void deleteConnection(const QString &path);
    void callFailed(const QString &ssid, const QString &what, const QDBusMessage &reply);
    void emitChanged();

    QDBusServiceWatcher *m_watcher;
    QTimer m_scanTimer;
    QTimer m_scanDone;
    int m_generation = 0;

    bool m_available = false;
    bool m_enabled = false;
    bool m_hardwareEnabled = true;
    bool m_scanning = false;
    bool m_active = false;
    QString m_device;
    uint m_deviceState = 0;
    QString m_activeConnection;
    QString m_activeAccessPoint;
    // The active connection's access point, for when the device does not
    // say which it uses.
    QString m_activeSpecific;
    // The saved connection the device uses.
    QString m_currentConnection;
    // NetworkManager's IPv4 configuration of the device, and what it says.
    QString m_addresses;
    QString m_address;
    QString m_router;
    QString m_dns;
    QString m_hardwareAddress;
    QString m_current;
    QString m_activating; // the name of the connection being activated, by anyone
    QHash<QString, WifiLogic::AccessPoint> m_accessPoints;
    QHash<QString, Saved> m_saved;
    std::optional<Attempt> m_attempt;
    // The new network waiting for polkit's answer, or "".
    QString m_asking;
    // A new connection whose join failed before NetworkManager said what
    // it was: it goes once it says.
    QString m_failedNew;
    WifiNetworks *m_networks;
};
