// Bluetooth, from BlueZ on the system bus: whether it is on, the devices
// paired with this computer and the ones nearby. It reads BlueZ's objects
// once and follows its signals: nothing is polled. BlueZ looks for devices
// while the page shows (active), and not while one is being paired or
// connected, which the search can disturb. It also breaks up the sound of a
// Bluetooth speaker, as the radio is busy elsewhere: while a device's sound
// goes over Bluetooth it searches only when asked to, once.
//
// Pairing a device also trusts it, so it may connect by itself from then on,
// and connects it. While it pairs, BluetoothAgent answers BlueZ's questions;
// the ones for the person come out as signals.
//
// With several adapters it uses the first that is on; the switch turns them
// all on or off, as Control Centre's does.
#pragma once

#include "bluetoothlogic.h"

#include <QAbstractListModel>
#include <QDBusMessage>
#include <QHash>
#include <QObject>
#include <QSet>
#include <QTimer>
#include <QVariantMap>
#include <QtQml/qqmlregistration.h>
#include <optional>

class BluetoothAgent;
class QDBusServiceWatcher;

// Devices, in the order of their names.
class BluetoothDevices : public QAbstractListModel
{
    Q_OBJECT
    QML_ANONYMOUS
    Q_PROPERTY(int count READ rowCount NOTIFY countChanged)

public:
    enum Role { PathRole = Qt::UserRole + 1, NameRole, StatusRole, ConnectedRole, BatteryRole, BusyRole };

    struct Row {
        BluetoothLogic::Device device;
        // What is being done with it: "Pairing", "Connecting"; or "".
        QString doing;

        bool operator==(const Row &other) const = default;
    };

    using QAbstractListModel::QAbstractListModel;

    int rowCount(const QModelIndex &parent = {}) const override;
    QVariant data(const QModelIndex &index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;

    // Changes the rows to these (sorted here), row by row, so the list keeps
    // what has not changed and the keyboard focus on it.
    void update(QList<Row> rows);

Q_SIGNALS:
    void countChanged();

private:
    QList<Row> m_rows;
};

class Bluetooth : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    // BlueZ runs.
    Q_PROPERTY(bool available READ available NOTIFY changed)
    Q_PROPERTY(bool hasAdapter READ hasAdapter NOTIFY changed)
    Q_PROPERTY(bool powered READ powered NOTIFY changed)
    // For the list of pages: Off, Not Connected, or what is connected.
    Q_PROPERTY(QString summary READ summary NOTIFY changed)
    // BlueZ is looking for devices for this page.
    Q_PROPERTY(bool discovering READ discovering NOTIFY changed)
    // A device's sound goes over Bluetooth and a search would disturb it: the
    // page does not look for devices by itself, but with search().
    Q_PROPERTY(bool searchDisturbs READ searchDisturbs NOTIFY changed)
    // The names of those devices: "JBL Flip 5", "Headphones and JBL Flip 5".
    Q_PROPERTY(QString searchDisturbsWhat READ searchDisturbsWhat NOTIFY changed)
    // Something is being paired, connected or disconnected.
    Q_PROPERTY(bool busy READ busy NOTIFY changed)
    // The devices paired with this computer.
    Q_PROPERTY(BluetoothDevices *devices READ devices CONSTANT)
    // The others in range that say their names.
    Q_PROPERTY(BluetoothDevices *nearby READ nearby CONSTANT)
    // The page shows: look for devices. Turning it off cancels a pairing.
    Q_PROPERTY(bool active READ active WRITE setActive NOTIFY activeChanged)

public:
    explicit Bluetooth(QObject *parent = nullptr);

    bool available() const { return m_available; }
    bool hasAdapter() const { return !m_adapters.isEmpty(); }
    bool powered() const;
    QString summary() const;
    bool discovering() const { return !m_discoveryOn.isEmpty(); }
    bool searchDisturbs() const { return !m_transports.isEmpty(); }
    QString searchDisturbsWhat() const;
    bool busy() const { return !m_doing.isEmpty(); }
    BluetoothDevices *devices() const { return m_paired; }
    BluetoothDevices *nearby() const { return m_nearby; }
    bool active() const { return m_active; }
    void setActive(bool active);

    Q_INVOKABLE void setPowered(bool powered);
    // Looks for devices once, although it disturbs the sound.
    Q_INVOKABLE void search();
    // How long that is, in milliseconds.
    int searchTime() const { return m_searchTime.interval(); }
    void setSearchTime(int time) { m_searchTime.setInterval(time); }
    // Pairs a nearby device, trusts it and connects it. One at a time.
    Q_INVOKABLE void pair(const QString &path);
    Q_INVOKABLE void cancelPairing();
    // The answers to codeToCompare and pinNeeded.
    Q_INVOKABLE void answerCode();
    Q_INVOKABLE void answerPin(const QString &pin);
    Q_INVOKABLE void connectDevice(const QString &path);
    Q_INVOKABLE void disconnectDevice(const QString &path);
    // Unpairs it: BlueZ forgets it.
    Q_INVOKABLE void forget(const QString &path);
    // A device by its path: name, status, connected, paired, battery and
    // busy; empty once it is gone.
    Q_INVOKABLE QVariantMap device(const QString &path) const;
    // What is wrong with a PIN typed for pinNeeded, or "".
    Q_INVOKABLE QString pinProblem(const QString &pin, bool number) const;

Q_SIGNALS:
    void changed();
    void activeChanged();
    // Pairing name: show the code, to type on it (typed keys have been).
    void codeShown(const QString &name, const QString &code, int typed);
    // Pairing name: does it show this code? answerCode() or cancelPairing().
    void codeToCompare(const QString &name, const QString &code);
    // Pairing name: ask for its PIN, or for the number it shows; answerPin()
    // or cancelPairing().
    void pinNeeded(const QString &name, bool number);
    // The code or question shown is over, answered or not.
    void questionOver();
    void paired(const QString &name);
    // Something asked for did not happen. what: "power", "pair", "connect",
    // "disconnect" or "forget"; message says why.
    void failed(const QString &name, const QString &what, const QString &message);

private Q_SLOTS:
    void onInterfacesAdded(const QDBusMessage &message);
    void onInterfacesRemoved(const QDBusMessage &message);
    void onPropertiesChanged(const QString &interface, const QVariantMap &changed, const QStringList &invalidated,
                             const QDBusMessage &message);

private:
    struct Pairing {
        QString path;
        QString name;
        bool cancelled = false;
        // The agent is registered, so BlueZ's Pair may be called.
        bool ready = false;
        // Pair has been called.
        bool asked = false;
    };

    void ownerChanged(const QString &owner);
    // Nothing is known of BlueZ any more: it stopped, or started anew.
    void forgetAll();
    void readAll();
    void update();
    bool adapterOn(const QString &path) const;
    // The adapter used: the first that is on, else the first; "" for none.
    QString adapter() const;
    BluetoothLogic::Device deviceAt(const QString &path) const;
    // Turns every adapter on or off, unblocking the ones rfkill blocks.
    void turnAdapters(bool powered);
    void setAdapterPowered(const QString &path, bool powered);
    void powerUnblocked();
    // One of the adapters is done, or none is left to do: with that the
    // switch shows what BlueZ says again.
    void turned();
    void updateDiscovery();
    // Calls Pair, once the agent is registered and the search has stopped.
    void pairWhenReady();
    // Pairing is over; error is BlueZ's name for what went wrong, or "".
    void endPairing(const QString &error, const QString &message);
    void endQuestion();
    // After pairing, a link that drops is made once more (again).
    void connectTo(const QString &path, bool afterPairing, bool again = false);
    void setDoing(const QString &path, const QString &doing);

    QDBusServiceWatcher *m_watcher;
    BluetoothAgent *m_agent;
    BluetoothDevices *m_paired;
    BluetoothDevices *m_nearby;
    // Which run of BlueZ's this is: replies from an earlier one are dropped.
    int m_generation = 0;
    bool m_available = false;
    bool m_active = false;
    // By object path: adapters' and devices' properties, and batteries.
    QHash<QString, QVariantMap> m_adapters;
    QHash<QString, QVariantMap> m_devices;
    QHash<QString, int> m_batteries;
    // The object paths of the sound that goes over Bluetooth.
    QSet<QString> m_transports;
    // What is being done, by the device's path.
    QHash<QString, QString> m_doing;
    // What the switch was set to, until every adapter has followed.
    std::optional<bool> m_turning;
    int m_turnsLeft = 0;
    // Adapters to turn on once rfkill no longer blocks them.
    QSet<QString> m_unblocking;
    QTimer m_unblockWait;
    // The adapter that looks for devices for this page.
    QString m_discoveryOn;
    // BlueZ has yet to answer StartDiscovery or StopDiscovery.
    bool m_discoveryAsked = false;
    QTimer m_discoveryRetry;
    // Runs while a search that was asked for does.
    QTimer m_searchTime;
    std::optional<Pairing> m_pairing;
    // A code or question of m_pairing's shows.
    bool m_question = false;
    QString m_logged;
};
