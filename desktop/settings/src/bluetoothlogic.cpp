#include "bluetoothlogic.h"

#include <algorithm>

using namespace Qt::StringLiterals;

namespace BluetoothLogic {
namespace {
// What pairing and connecting have in common.
QString commonFailure(const QString &name, const QString &error)
{
    if (error == u"org.bluez.Error.InProgress"_s)
        return u"Bluetooth is busy. Wait a moment and try again."_s;
    if (error == u"org.bluez.Error.NotReady"_s)
        return u"Bluetooth is off."_s;
    // BlueZ drops a device it has not heard from for a while.
    if (error == u"org.freedesktop.DBus.Error.UnknownObject"_s || error == u"org.freedesktop.DBus.Error.UnknownMethod"_s
        || error == u"org.bluez.Error.DoesNotExist"_s)
        return u"“%1” is no longer in range."_s.arg(name);
    if (error == u"org.freedesktop.DBus.Error.ServiceUnknown"_s)
        return u"The Bluetooth service is not running."_s;
    return {};
}

QString otherFailure(const QString &what, const QString &message)
{
    return message.isEmpty() ? what + u'.' : u"%1: %2."_s.arg(what, message);
}
} // namespace

Device device(const QString &path, const QVariantMap &properties, int battery)
{
    const QString own = properties.value(u"Name"_s).toString().simplified();
    const QString alias = properties.value(u"Alias"_s).toString().simplified();
    Device d;
    d.path = path;
    d.name = !alias.isEmpty() ? alias : !own.isEmpty() ? own : properties.value(u"Address"_s).toString();
    d.named = !own.isEmpty();
    d.paired = properties.value(u"Paired"_s).toBool();
    d.connected = properties.value(u"Connected"_s).toBool();
    d.battery = battery;
    return d;
}

QString status(const Device &device, const QString &doing)
{
    if (!doing.isEmpty())
        return doing + u'…';
    if (!device.connected)
        return u"Not Connected"_s;
    return device.battery < 0 ? u"Connected"_s : u"Connected · %1%"_s.arg(device.battery);
}

QString summary(bool hasAdapter, bool powered, const QList<Device> &devices)
{
    if (!hasAdapter)
        return {};
    if (!powered)
        return u"Off"_s;
    const auto count = std::count_if(devices.cbegin(), devices.cend(), [](const Device &d) { return d.connected; });
    if (count == 0)
        return u"Not Connected"_s;
    if (count > 1)
        return u"%1 Connected"_s.arg(count);
    return std::find_if(devices.cbegin(), devices.cend(), [](const Device &d) { return d.connected; })->name;
}

QString code(uint passkey)
{
    return u"%1"_s.arg(passkey, 6, 10, QChar(u'0'));
}

QString pinProblem(const QString &pin, bool number)
{
    if (pin.isEmpty())
        return u"Enter the code the device shows or came with."_s;
    if (number) {
        const bool digits = std::all_of(pin.cbegin(), pin.cend(), [](QChar c) { return c >= u'0' && c <= u'9'; });
        return digits && pin.size() <= 6 ? QString() : u"This code is a number of up to 6 digits."_s;
    }
    return pin.toUtf8().size() <= 16 ? QString() : u"A PIN has at most 16 characters."_s;
}

bool nothingToConnect(const QString &error, const QString &message)
{
    return error == u"org.bluez.Error.NotAvailable"_s || message.contains(u"profile-unavailable"_s);
}

bool alreadyConnecting(const QString &error, const QString &message)
{
    // The kernel's words for it, which BlueZ passes on for a low-energy device.
    return error == u"org.bluez.Error.InProgress"_s || message.contains(u"connection-busy"_s)
        || message.contains(u"already in progress"_s);
}

bool linkDropped(const QString &message)
{
    return message.contains(u"by-local"_s);
}

QString pairFailure(const QString &name, const QString &error, const QString &message)
{
    if (error == u"org.bluez.Error.ConnectionAttemptFailed"_s || error == u"org.bluez.Error.AuthenticationTimeout"_s
        || error == u"org.freedesktop.DBus.Error.NoReply"_s)
        return u"“%1” did not answer. Make sure it is on, nearby and in pairing mode."_s.arg(name);
    if (error == u"org.bluez.Error.AuthenticationFailed"_s)
        return u"The code was not right, or “%1” turned the pairing down. Try again."_s.arg(name);
    if (error == u"org.bluez.Error.AuthenticationRejected"_s)
        return u"“%1” turned the pairing down."_s.arg(name);
    if (error == u"org.bluez.Error.AuthenticationCanceled"_s)
        return u"The pairing was cancelled on “%1”."_s.arg(name);
    const QString common = commonFailure(name, error);
    return !common.isEmpty() ? common : otherFailure(u"“%1” could not be paired"_s.arg(name), message);
}

QString connectFailure(const QString &name, const QString &error, const QString &message)
{
    if (error == u"org.bluez.Error.AlreadyConnected"_s || message.contains(u"already-connected"_s))
        return {};
    if (message.contains(u"key-missing"_s))
        return u"“%1” no longer knows this computer. Forget it here, put it in pairing mode and pair it again."_s
            .arg(name);
    if (nothingToConnect(error, message))
        return u"“%1” offers nothing that this computer can use."_s.arg(name);
    if (message.contains(u"refused"_s) || message.contains(u"by-remote"_s))
        return u"“%1” turned the connection down. It may be connected to another device."_s.arg(name);
    if (alreadyConnecting(error, message))
        return commonFailure(name, u"org.bluez.Error.InProgress"_s);
    if (error == u"org.freedesktop.DBus.Error.NoReply"_s || message.contains(u"timeout"_s)
        || message.contains(u"by-local"_s) || message.contains(u"create-socket"_s)
        || message.contains(u"Host is down"_s))
        return u"“%1” did not answer. Make sure it is on and nearby."_s.arg(name);
    const QString common = commonFailure(name, error);
    return !common.isEmpty() ? common : otherFailure(u"“%1” could not be connected"_s.arg(name), message);
}

} // namespace BluetoothLogic
