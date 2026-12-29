// Bluetooth for the status bar, from BlueZ on the system bus: whether there
// is an adapter, whether one is on, and which devices are connected. It
// reads BlueZ's objects once and follows its InterfacesAdded,
// InterfacesRemoved and PropertiesChanged signals: nothing is polled.
// Control Centre turns the adapters on and off through BlueZ. An adapter that
// rfkill blocks (BlueZ's PowerState "off-blocked") is unblocked first, and
// turned on once BlueZ says the block has gone. It also has the sound of a
// speaker connected that linked without it (SpeakerSound).
#pragma once

#include "speakersound.h"

#include <QDBusMessage>
#include <QHash>
#include <QObject>
#include <QSet>
#include <QStringList>
#include <QVariantMap>
#include <QtQml/qqmlregistration.h>

class QDBusServiceWatcher;

class Bluetooth : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON
    // There is a Bluetooth adapter.
    Q_PROPERTY(bool available READ available NOTIFY changed)
    // An adapter is on.
    Q_PROPERTY(bool powered READ powered NOTIFY changed)
    // How many devices are connected.
    Q_PROPERTY(int connected READ connected NOTIFY changed)
    // Their names, for the status bar's Bluetooth menu.
    Q_PROPERTY(QStringList connectedNames READ connectedNames NOTIFY changed)

public:
    explicit Bluetooth(QObject *parent = nullptr);

    bool available() const { return m_available; }
    bool powered() const { return m_powered; }
    int connected() const { return m_connected; }
    QStringList connectedNames() const { return m_connectedNames; }

    // Turns every adapter on or off; powered follows when BlueZ says so.
    Q_INVOKABLE void setPowered(bool powered);

    // The connected devices' names, sorted: BlueZ's Alias, else its Name,
    // else the last part of the object's path.
    static QStringList deviceNames(const QHash<QString, QVariantMap> &devices);

Q_SIGNALS:
    void changed();

private Q_SLOTS:
    void onInterfacesAdded(const QDBusMessage &message);
    void onInterfacesRemoved(const QDBusMessage &message);
    void onPropertiesChanged(const QDBusMessage &message);

private:
    void readAll();
    void update();
    void setAdapterPowered(const QString &path, bool powered);
    void powerUnblocked();
    void connectSound(const QString &path, const SpeakerSound::Done &done);

    QDBusServiceWatcher *m_watcher;
    // Adapters and devices: object path to their properties.
    QHash<QString, QVariantMap> m_adapters;
    QHash<QString, QVariantMap> m_devices;
    // BlueZ's media transports, by path: one is there while a device has its
    // sound connected.
    QSet<QString> m_transports;
    int m_generation = 0;
    // Adapters to turn on once rfkill no longer blocks them.
    QSet<QString> m_waitingForUnblock;

    bool m_available = false;
    bool m_powered = false;
    int m_connected = 0;
    QStringList m_connectedNames;
    SpeakerSound m_speakerSound;
};
