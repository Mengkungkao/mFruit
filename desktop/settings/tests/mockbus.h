// For the tests: a private D-Bus bus that plays the system bus, with
// python-dbusmock's stand-in NetworkManager on it and stand-ins for polkit
// and mfruitos-system, and calls to set them up and see what they were asked.
//
// It plays the session bus too, for what a test puts on it. start() sets
// DBUS_SYSTEM_BUS_ADDRESS and DBUS_SESSION_BUS_ADDRESS, so it must run before
// anything uses either bus. Without dbus-daemon or python3-dbusmock, available()
// is false and the tests that need them skip.
#pragma once

#include <QDBusConnection>
#include <QList>
#include <QObject>
#include <QProcess>
#include <QTemporaryDir>
#include <QVariantList>

class MockBus : public QObject
{
    Q_OBJECT

public:
    explicit MockBus(QObject *parent = nullptr);
    ~MockBus() override;

    // dbus-daemon and python3 with dbusmock are there.
    static bool available();
    // Starts the bus and the stand-ins; false (with why()) if one did not.
    bool start();
    // Points both buses nowhere, so tests without the stand-ins cannot
    // reach the computer's own services.
    static void isolate();
    QString why() const { return m_why; }

    QDBusConnection bus() const;

    // NetworkManager ---------------------------------------------------------

    // Back to a NetworkManager with no devices and no connections.
    Q_INVOKABLE void reset();
    Q_INVOKABLE QString addWifiDevice(bool activated = false);
    // security: 0 open, 0x100 WPA with a password, 0x200 enterprise, 0x400 WPA3 only.
    Q_INVOKABLE QString addAccessPoint(const QString &name, const QString &ssid, int strength, uint security);
    Q_INVOKABLE void removeAccessPoint(const QString &path);
    // A saved connection for an access point's network (it must be in range).
    Q_INVOKABLE QString addConnection(const QString &name, const QString &ssid);
    // The device joined to an access point, with the connection.
    Q_INVOKABLE QString activate(const QString &connection, const QString &accessPoint);
    // The device's IPv4 address, router and name servers, as DHCP gives them.
    Q_INVOKABLE void setAddresses(const QString &address, const QString &router, const QStringList &dns);
    // The device's state changed, with NetworkManager's reason.
    Q_INVOKABLE void deviceState(uint state, uint reason);
    Q_INVOKABLE void setManagerProperty(const QString &name, const QVariant &value);
    // From now on AddAndActivateConnection adds the connection, then the
    // device fails with the reason, before the reply, as a wrong password
    // does; or it is refused, as polkit refuses.
    Q_INVOKABLE void failJoins(uint reason);
    Q_INVOKABLE void refuseJoins();
    // The arguments of each call of a method on an object, in order.
    Q_INVOKABLE QVariantList calls(const QString &path, const QString &method) const;
    // The settings that AddAndActivateConnection was last called with, as
    // "setting.key=value" lines, sorted.
    Q_INVOKABLE QStringList lastAddedSettings() const;
    // The settings a connection has now, in the same way.
    Q_INVOKABLE QStringList settingsOf(const QString &connection) const;
    // How many times they were changed.
    Q_INVOKABLE int updates(const QString &connection) const
    {
        return int(calls(connection, QStringLiteral("Update")).size());
    }
    // Whether the connection is joined by itself. Until this says, it is not
    // among its settings: NetworkManager leaves out what is as usual.
    Q_INVOKABLE void setAutoconnect(const QString &connection, bool on);
    // From now on NetworkManager does not change the connection.
    Q_INVOKABLE void refuseUpdates(const QString &connection);
    Q_INVOKABLE QStringList connections() const;
    Q_INVOKABLE bool wirelessEnabled() const;

    // polkit -----------------------------------------------------------------

    // What it answers from now on, reset() too says "yes": "yes", "no",
    // "challenge" (a password is needed and nothing can ask for it),
    // "cancelled" (the person put the prompt away) or "missing" (there is
    // no polkit).
    Q_INVOKABLE void polkitSays(const QString &answer);
    // What it was asked since: "<action> <flags> <whose bus name>".
    Q_INVOKABLE QStringList polkitAsked() const;

    // mfruitos-system --------------------------------------------------------

    // Its settings; Set changes them and sends Changed. A Set of denied
    // fails with AccessDenied.
    Q_INVOKABLE void resetSystem(const QString &wifiCountry, bool denySet = false);
    // The same with these settings, by name, and SetTime and ClearPackages,
    // which denied refuses too.
    Q_INVOKABLE void configureSystem(const QVariantMap &values, bool denySet = false);
    // From now on Set, SetTime, Reboot and ClearPackages say the person put the password
    // prompt away.
    Q_INVOKABLE void cancelPrompts();
    // Restart, which refused by logind (an app blocks it, say) fails.
    // What waits for a restart: hostname, i2c, spi, serial and camera, once
    // Set gave them another value than configureSystem did.
    Q_INVOKABLE void refuseRestart();
    // Clearing the downloaded packages: apt says this instead, as while an
    // app is being installed ("" for clearing them again).
    Q_INVOKABLE void failClearing(const QString &details);
    // What the firmware says about power and heat from now on: 0 after
    // configureSystem; -1 for a computer that is not a Raspberry Pi.
    Q_INVOKABLE void setThrottled(int flags);
    // As if it were not installed, until the next configureSystem or
    // resetSystem.
    Q_INVOKABLE void removeSystem();
    // The person's passcode, as its file says; "" for none. Confirm, Set and
    // Remove are refused and put away as the settings are; the password for
    // the last two is "apple".
    Q_INVOKABLE void setPasscode(const QString &passcode);
    Q_INVOKABLE QString passcode() const;
    // Set does it, and Remove takes it away.
    Q_INVOKABLE void setPasscodeOpensSaved(bool opens);
    // It was wrong too often, or the next one waits (0: not).
    Q_INVOKABLE void setPasscodeSpent(bool spent);
    Q_INVOKABLE void setPasscodeWait(int left, int takes);
    Q_INVOKABLE QVariantList systemCalls(const QString &method) const;

    // The Wi-Fi device added last.
    Q_INVOKABLE QString device() const { return m_device; }

private:
    QVariant mock(const QString &path, const QString &method, const QVariantList &arguments = {}) const;
    // Runs a line or more of Python in the stand-in NetworkManager, self the
    // object at path.
    void python(const QString &path, const QString &code);
    QProcess *spawn(const QStringList &arguments, const QString &log);
    bool waitForName(const QString &name);
    void startSystem();

    QTemporaryDir m_dir;
    QString m_address;
    QString m_why;
    QString m_device;
    QList<QProcess *> m_processes;
    QProcess *m_system = nullptr;
};
