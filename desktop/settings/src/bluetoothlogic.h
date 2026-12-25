// What the Bluetooth page decides without BlueZ: a device from BlueZ's
// properties, the words beside it and beside Bluetooth in the list of pages,
// pairing codes and PINs, and what to say when something did not work.
#pragma once

#include <QList>
#include <QString>
#include <QVariantMap>

namespace BluetoothLogic {

struct Device {
    QString path;
    // What people call it: the name given to it here, else its own, else its
    // address.
    QString name;
    // It says its own name. A nearby device that does not is left out.
    bool named = false;
    bool paired = false;
    bool connected = false;
    // 0 to 100, or -1 when it does not say.
    int battery = -1;

    bool operator==(const Device &other) const = default;
};

// A device from org.bluez.Device1's properties; battery from
// org.bluez.Battery1, or -1.
Device device(const QString &path, const QVariantMap &properties, int battery);

// Beside a device: what is being done with it ("Connecting") if anything,
// else whether it is connected, with its battery.
QString status(const Device &device, const QString &doing);

// Beside Bluetooth in the list of pages.
QString summary(bool hasAdapter, bool powered, const QList<Device> &devices);

// A passkey as devices show it: six digits.
QString code(uint passkey);

// What is wrong with a PIN typed for an old device, or a passkey (number)
// that a new one shows; "" when it can be right.
QString pinProblem(const QString &pin, bool number);

// Connect failed because the device has nothing this computer connects to,
// as many phones: once paired, that is all there is to do.
bool nothingToConnect(const QString &error, const QString &message);
// Connect failed because BlueZ is already connecting the device.
bool alreadyConnecting(const QString &error, const QString &message);
// Connect failed because the link could not be made, or went while it was
// being made: all that BlueZ says of a low-energy device that is not there.
bool linkDropped(const QString &message);

// Why pairing or connecting did not work, for the person; "" when there is
// nothing to tell them.
QString pairFailure(const QString &name, const QString &error, const QString &message);
QString connectFailure(const QString &name, const QString &error, const QString &message);

} // namespace BluetoothLogic
