// Wifi and SystemSettings against stand-ins on a private bus: python-
// dbusmock's NetworkManager, polkit, and a mfruitos-system that keeps the
// Wi-Fi country. Skips without dbus-daemon and python3-dbusmock.
#include "mockbus.h"
#include "systemsettings.h"
#include "wifi.h"

#include <QAbstractItemModelTester>
#include <QDBusObjectPath>
#include <QSignalSpy>
#include <QTest>

using namespace Qt::StringLiterals;

namespace {
constexpr uint open = 0;
constexpr uint psk = 0x100;
constexpr uint enterprise = 0x200;

QStringList names(const WifiNetworks *networks)
{
    QStringList list;
    for (int i = 0; i < networks->rowCount(); ++i)
        list << networks->data(networks->index(i), WifiNetworks::SsidRole).toString();
    return list;
}

QVariant role(const WifiNetworks *networks, const QString &ssid, int role)
{
    for (int i = 0; i < networks->rowCount(); ++i) {
        if (networks->data(networks->index(i), WifiNetworks::SsidRole).toString() == ssid)
            return networks->data(networks->index(i), role);
    }
    return {};
}
} // namespace

class TestWifi : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void initTestCase();
    void init();

    void noDevice();
    void networksInRange();
    void joinedNetwork();
    void joinedNetworkDetails();
    void autoJoinOff();
    void autoJoinOn();
    void autoJoinCancelled();
    void autoJoinNotAllowed();
    void autoJoinFails();
    void autoJoinOfNothing();
    void accessPointsComeAndGo();
    void turnOffAndOn();
    void joinOpen();
    void joinAsksForPassword();
    void joinWithPassword();
    void passwordTooShort();
    void wrongPassword();
    void joinKnown();
    void refused();
    void asksPolkitFirst();
    void joinCancelled();
    void joinNotAllowed_data();
    void joinNotAllowed();
    void joinWithoutPolkit();
    void joinKnownAsksNoOne();
    void newPasswordCancelled();
    void unsupported();
    void forget();
    void forgetCancelled();
    void forgetNotAllowed();
    void country();
    void countryRefused();
    void countryCancelled();
    void restartCancelled();

private:
    // Joined to Home, on the connection this returns.
    QString joinHome();

    MockBus *m_mock = nullptr;
};

void TestWifi::initTestCase()
{
    if (!MockBus::available())
        QSKIP("needs dbus-daemon and python3-dbusmock");
    m_mock = new MockBus(this);
    QVERIFY2(m_mock->start(), qPrintable(m_mock->why()));
}

void TestWifi::init()
{
    m_mock->reset();
    m_mock->resetSystem(u"GB"_s);
}

void TestWifi::noDevice()
{
    Wifi wifi;
    QTRY_VERIFY(wifi.available());
    QVERIFY(!wifi.hasDevice());
    QCOMPARE(wifi.summary(), QString());
    QCOMPARE(wifi.networks()->rowCount(), 0);
}

void TestWifi::networksInRange()
{
    m_mock->addWifiDevice();
    m_mock->addAccessPoint(u"AP1"_s, u"Home"_s, 80, psk);
    m_mock->addAccessPoint(u"AP2"_s, u"Café"_s, 30, open);
    m_mock->addAccessPoint(u"AP3"_s, u"Café"_s, 55, open);
    m_mock->addAccessPoint(u"AP4"_s, u"Office"_s, 60, enterprise);
    m_mock->addAccessPoint(u"AP5"_s, QString(), 90, psk);
    Wifi wifi;
    QAbstractItemModelTester tester(wifi.networks(), QAbstractItemModelTester::FailureReportingMode::QtTest);
    // What QML bindings see: the properties as they were at each changed.
    QStringList seen;
    connect(&wifi, &Wifi::changed, this, [&] {
        const auto word = [](bool value) { return value ? u"true"_s : u"false"_s; };
        seen << u"%1 %2 %3"_s.arg(word(wifi.available()), word(wifi.hasDevice()), wifi.summary());
    });
    // One row a name, in the order of the names, the hidden one left out.
    QTRY_COMPARE(names(wifi.networks()), (QStringList{u"Café"_s, u"Home"_s, u"Office"_s}));
    QTRY_COMPARE(seen.value(seen.size() - 1), u"true true Not Connected"_s);
    QVERIFY(wifi.hasDevice());
    QVERIFY(wifi.enabled());
    QCOMPARE(wifi.summary(), u"Not Connected"_s);
    QCOMPARE(wifi.current(), QString());
    // The strongest of the two Cafés.
    QCOMPARE(role(wifi.networks(), u"Café"_s, WifiNetworks::StrengthRole).toInt(), 55);
    QCOMPARE(role(wifi.networks(), u"Café"_s, WifiNetworks::BarsRole).toInt(), 2);
    QCOMPARE(role(wifi.networks(), u"Café"_s, WifiNetworks::SecuredRole).toBool(), false);
    QCOMPARE(role(wifi.networks(), u"Home"_s, WifiNetworks::BarsRole).toInt(), 3);
    QCOMPARE(role(wifi.networks(), u"Home"_s, WifiNetworks::SecurityRole).toString(), u"psk"_s);
    QCOMPARE(role(wifi.networks(), u"Home"_s, WifiNetworks::SecuredRole).toBool(), true);
    QCOMPARE(role(wifi.networks(), u"Office"_s, WifiNetworks::SupportedRole).toBool(), false);
    QCOMPARE(role(wifi.networks(), u"Home"_s, WifiNetworks::KnownRole).toBool(), false);
    QCOMPARE(wifi.securityOf(u"Office"_s), u"enterprise"_s);
}

void TestWifi::joinedNetwork()
{
    m_mock->addWifiDevice();
    const QString home = m_mock->addAccessPoint(u"AP1"_s, u"Home"_s, 70, psk);
    m_mock->addAccessPoint(u"AP2"_s, u"Library"_s, 40, open);
    const QString connection = m_mock->addConnection(u"Con1"_s, u"Home"_s);
    m_mock->activate(connection, home);
    Wifi wifi;
    QTRY_COMPARE(wifi.current(), u"Home"_s);
    QTRY_COMPARE(wifi.currentStrength(), 70);
    QCOMPARE(wifi.currentSecurity(), u"psk"_s);
    QCOMPARE(wifi.summary(), u"Home"_s);
    // The joined network is shown on its own, not among the others.
    QTRY_COMPARE(names(wifi.networks()), QStringList{u"Library"_s});
    QTRY_COMPARE(wifi.known(), QStringList{u"Home"_s});
}

QString TestWifi::joinHome()
{
    m_mock->addWifiDevice();
    const QString home = m_mock->addAccessPoint(u"AP1"_s, u"Home"_s, 70, psk);
    const QString connection = m_mock->addConnection(u"Con1"_s, u"Home"_s);
    m_mock->activate(connection, home);
    return connection;
}

void TestWifi::joinedNetworkDetails()
{
    joinHome();
    Wifi wifi;
    QTRY_COMPARE(wifi.current(), u"Home"_s);
    QCOMPARE(wifi.address(), QString());
    // The router gives an address a moment later.
    m_mock->setAddresses(u"192.168.1.20"_s, u"192.168.1.1"_s, {u"192.168.1.1"_s, u"9.9.9.9"_s});
    QTRY_COMPARE(wifi.address(), u"192.168.1.20"_s);
    QCOMPARE(wifi.router(), u"192.168.1.1"_s);
    QCOMPARE(wifi.dns(), u"192.168.1.1, 9.9.9.9"_s);
    QTRY_COMPARE(wifi.hardwareAddress(), u"11:22:33:44:55:66"_s);
    QTRY_COMPARE(wifi.band(), u"2.4 GHz"_s);
    // Another address from the router.
    m_mock->setAddresses(u"192.168.1.33"_s, u"192.168.1.1"_s, {});
    QTRY_COMPARE(wifi.address(), u"192.168.1.33"_s);
    QCOMPARE(wifi.dns(), QString());
    // The same for who comes later.
    Wifi later;
    QTRY_COMPARE(later.address(), u"192.168.1.33"_s);
}

void TestWifi::autoJoinOff()
{
    const QString connection = joinHome();
    Wifi wifi;
    // Without a word about it NetworkManager joins it by itself.
    QTRY_VERIFY(wifi.autoJoin());
    const QStringList before = m_mock->settingsOf(connection);
    QVERIFY(before.contains(u"connection.id=Home"_s));
    wifi.setAutoJoin(false);
    // Shown at once.
    QVERIFY(!wifi.autoJoin());
    QTRY_COMPARE(m_mock->updates(connection), 1);
    // Nothing else changed.
    QStringList after = m_mock->settingsOf(connection);
    QCOMPARE(after.removeAll(u"connection.autoconnect=false"_s), 1);
    QCOMPARE(after, before);
    QCOMPARE(m_mock->polkitAsked().size(), 1);
    QVERIFY(m_mock->polkitAsked().constFirst().startsWith(
        u"org.freedesktop.NetworkManager.settings.modify.system 1 "_s));
    // Still joined, and known.
    QTest::qWait(200);
    QVERIFY(!wifi.autoJoin());
    QCOMPARE(wifi.current(), u"Home"_s);
    QCOMPARE(wifi.known(), QStringList{u"Home"_s});
}

void TestWifi::autoJoinOn()
{
    const QString connection = joinHome();
    m_mock->setAutoconnect(connection, false);
    Wifi wifi;
    QTRY_COMPARE(wifi.known(), QStringList{u"Home"_s});
    QTRY_COMPARE(wifi.current(), u"Home"_s);
    QVERIFY(!wifi.autoJoin());
    wifi.setAutoJoin(true);
    QTRY_VERIFY(m_mock->settingsOf(connection).contains(u"connection.autoconnect=true"_s));
    QTRY_VERIFY(wifi.autoJoin());
    // Changed elsewhere, by nmcli say.
    m_mock->setAutoconnect(connection, false);
    QTRY_VERIFY(!wifi.autoJoin());
}

void TestWifi::autoJoinCancelled()
{
    const QString connection = joinHome();
    m_mock->polkitSays(u"cancelled"_s);
    Wifi wifi;
    QTRY_VERIFY(wifi.autoJoin());
    QSignalSpy failed(&wifi, &Wifi::failed);
    wifi.setAutoJoin(false);
    QVERIFY(!wifi.autoJoin());
    // Back as it was, without a word.
    QTRY_VERIFY(wifi.autoJoin());
    QTest::qWait(200);
    QCOMPARE(m_mock->updates(connection), 0);
    QCOMPARE(failed.size(), 0);
}

void TestWifi::autoJoinNotAllowed()
{
    const QString connection = joinHome();
    m_mock->polkitSays(u"no"_s);
    Wifi wifi;
    QTRY_VERIFY(wifi.autoJoin());
    QSignalSpy failed(&wifi, &Wifi::failed);
    wifi.setAutoJoin(false);
    QTRY_COMPARE(failed.size(), 1);
    QCOMPARE(failed.first().at(1).toString(), u"Only an administrator can change the network settings."_s);
    QTRY_VERIFY(wifi.autoJoin());
    QCOMPARE(m_mock->updates(connection), 0);
}

void TestWifi::autoJoinFails()
{
    const QString connection = joinHome();
    m_mock->refuseUpdates(connection);
    Wifi wifi;
    QTRY_VERIFY(wifi.autoJoin());
    QSignalSpy failed(&wifi, &Wifi::failed);
    wifi.setAutoJoin(false);
    QTRY_COMPARE(failed.size(), 1);
    QCOMPARE(failed.first().at(1).toString(), u"The disk is full"_s);
    QTRY_VERIFY(wifi.autoJoin());
}

void TestWifi::autoJoinOfNothing()
{
    m_mock->addWifiDevice();
    Wifi wifi;
    QTRY_VERIFY(wifi.hasDevice());
    QVERIFY(!wifi.autoJoin());
    QCOMPARE(wifi.address(), QString());
    QCOMPARE(wifi.band(), QString());
    wifi.setAutoJoin(true);
    QTest::qWait(200);
    QVERIFY(!wifi.autoJoin());
    QCOMPARE(m_mock->polkitAsked(), QStringList());
}

void TestWifi::accessPointsComeAndGo()
{
    m_mock->addWifiDevice();
    m_mock->addAccessPoint(u"AP1"_s, u"Bakery"_s, 50, open);
    Wifi wifi;
    QAbstractItemModelTester tester(wifi.networks(), QAbstractItemModelTester::FailureReportingMode::QtTest);
    QTRY_COMPARE(names(wifi.networks()), QStringList{u"Bakery"_s});
    QSignalSpy inserted(wifi.networks(), &QAbstractItemModel::rowsInserted);
    QSignalSpy reset(wifi.networks(), &QAbstractItemModel::modelReset);
    const QString zoo = m_mock->addAccessPoint(u"AP2"_s, u"Zoo"_s, 50, open);
    m_mock->addAccessPoint(u"AP3"_s, u"Apple Orchard"_s, 50, psk);
    QTRY_COMPARE(names(wifi.networks()), (QStringList{u"Apple Orchard"_s, u"Bakery"_s, u"Zoo"_s}));
    // Rows put in where they go; the list is not made again.
    QCOMPARE(inserted.size(), 2);
    QCOMPARE(reset.size(), 0);
    m_mock->removeAccessPoint(zoo);
    QTRY_COMPARE(names(wifi.networks()), (QStringList{u"Apple Orchard"_s, u"Bakery"_s}));
}

void TestWifi::turnOffAndOn()
{
    m_mock->addWifiDevice();
    m_mock->addAccessPoint(u"AP1"_s, u"Bakery"_s, 50, open);
    Wifi wifi;
    QTRY_COMPARE(wifi.networks()->rowCount(), 1);
    wifi.setEnabled(false);
    // At once, before NetworkManager says so.
    QVERIFY(!wifi.enabled());
    QCOMPARE(wifi.summary(), u"Off"_s);
    QCOMPARE(wifi.networks()->rowCount(), 0);
    QTRY_VERIFY(!m_mock->wirelessEnabled());
    wifi.setEnabled(true);
    QTRY_VERIFY(m_mock->wirelessEnabled());
    QTRY_COMPARE(wifi.networks()->rowCount(), 1);
    // NetworkManager turned it off itself.
    m_mock->setManagerProperty(u"WirelessEnabled"_s, false);
    QTRY_VERIFY(!wifi.enabled());
}

void TestWifi::joinOpen()
{
    m_mock->addWifiDevice();
    m_mock->addAccessPoint(u"AP1"_s, u"Library"_s, 50, open);
    Wifi wifi;
    QTRY_COMPARE(wifi.networks()->rowCount(), 1);
    QSignalSpy joined(&wifi, &Wifi::joined);
    QSignalSpy asked(&wifi, &Wifi::passwordNeeded);
    wifi.join(u"Library"_s);
    QTRY_COMPARE(joined.size(), 1);
    QCOMPARE(joined.first().first().toString(), u"Library"_s);
    QCOMPARE(asked.size(), 0);
    const QStringList settings = m_mock->lastAddedSettings();
    QVERIFY2(settings.contains(u"802-11-wireless.ssid=Library"_s), qPrintable(settings.join(u' ')));
    QVERIFY(settings.contains(u"connection.type=802-11-wireless"_s));
    QVERIFY(settings.contains(u"connection.autoconnect=true"_s));
    QVERIFY(!settings.join(u' ').contains(u"802-11-wireless-security"_s));
    QTRY_COMPARE(wifi.current(), u"Library"_s);
}

void TestWifi::joinAsksForPassword()
{
    m_mock->addWifiDevice();
    m_mock->addAccessPoint(u"AP1"_s, u"Home"_s, 80, psk);
    Wifi wifi;
    QTRY_COMPARE(wifi.networks()->rowCount(), 1);
    QSignalSpy asked(&wifi, &Wifi::passwordNeeded);
    wifi.join(u"Home"_s);
    QCOMPARE(asked.size(), 1);
    QCOMPARE(asked.first(), (QVariantList{u"Home"_s, u"psk"_s, false}));
    QCOMPARE(m_mock->calls(u"/org/freedesktop/NetworkManager"_s, u"AddAndActivateConnection"_s).size(), 0);
}

void TestWifi::joinWithPassword()
{
    m_mock->addWifiDevice();
    m_mock->addAccessPoint(u"AP1"_s, u"Home"_s, 80, psk);
    Wifi wifi;
    QTRY_COMPARE(wifi.networks()->rowCount(), 1);
    QSignalSpy joined(&wifi, &Wifi::joined);
    wifi.join(u"Home"_s, u"correct horse"_s);
    QCOMPARE(wifi.joining(), u"Home"_s);
    QTRY_COMPARE(joined.size(), 1);
    const QStringList settings = m_mock->lastAddedSettings();
    QVERIFY2(settings.contains(u"802-11-wireless-security.key-mgmt=wpa-psk"_s), qPrintable(settings.join(u' ')));
    QVERIFY(settings.contains(u"802-11-wireless-security.psk=correct horse"_s));
    QVERIFY(settings.contains(u"802-11-wireless.mode=infrastructure"_s));
    // The access point it was asked to use, on the Wi-Fi device.
    const QVariantList call = m_mock->calls(u"/org/freedesktop/NetworkManager"_s, u"AddAndActivateConnection"_s)
                                  .last()
                                  .toList();
    QCOMPARE(call.value(1).value<QDBusObjectPath>().path(), m_mock->device());
    QVERIFY(call.value(2).value<QDBusObjectPath>().path().endsWith(u"/AP1"_s));
    QTRY_COMPARE(wifi.current(), u"Home"_s);
    QCOMPARE(wifi.joining(), QString());
    QTRY_COMPARE(wifi.known(), QStringList{u"Home"_s});
}

void TestWifi::passwordTooShort()
{
    m_mock->addWifiDevice();
    m_mock->addAccessPoint(u"AP1"_s, u"Home"_s, 80, psk);
    Wifi wifi;
    QTRY_COMPARE(wifi.networks()->rowCount(), 1);
    QSignalSpy failed(&wifi, &Wifi::failed);
    wifi.join(u"Home"_s, u"short"_s);
    QCOMPARE(failed.size(), 1);
    QCOMPARE(failed.first().at(1).toString(), u"The password needs at least 8 characters."_s);
    QCOMPARE(m_mock->calls(u"/org/freedesktop/NetworkManager"_s, u"AddAndActivateConnection"_s).size(), 0);
}

void TestWifi::wrongPassword()
{
    m_mock->addWifiDevice();
    m_mock->addAccessPoint(u"AP1"_s, u"Home"_s, 80, psk);
    // NetworkManager asks for another password, finds no one to ask and
    // gives up (NO_SECRETS), before it answers the call.
    m_mock->failJoins(7);
    Wifi wifi;
    QTRY_COMPARE(wifi.networks()->rowCount(), 1);
    QSignalSpy asked(&wifi, &Wifi::passwordNeeded);
    QSignalSpy joined(&wifi, &Wifi::joined);
    wifi.join(u"Home"_s, u"wrong password"_s);
    QTRY_COMPARE(asked.size(), 1);
    QCOMPARE(asked.first(), (QVariantList{u"Home"_s, u"psk"_s, true}));
    QCOMPARE(joined.size(), 0);
    // The connection made for it does not stay.
    QTRY_COMPARE(m_mock->connections(), QStringList());
    QTRY_COMPARE(wifi.known(), QStringList());
    QCOMPARE(wifi.joining(), QString());
}

void TestWifi::joinKnown()
{
    m_mock->addWifiDevice();
    m_mock->addAccessPoint(u"AP1"_s, u"Home"_s, 80, psk);
    const QString connection = m_mock->addConnection(u"Con1"_s, u"Home"_s);
    Wifi wifi;
    QTRY_COMPARE(wifi.known(), QStringList{u"Home"_s});
    QTRY_COMPARE(role(wifi.networks(), u"Home"_s, WifiNetworks::KnownRole).toBool(), true);
    QSignalSpy asked(&wifi, &Wifi::passwordNeeded);
    QSignalSpy joined(&wifi, &Wifi::joined);
    // Joined before: no password, the saved connection.
    wifi.join(u"Home"_s);
    QTRY_COMPARE(joined.size(), 1);
    QCOMPARE(asked.size(), 0);
    const QVariantList calls = m_mock->calls(u"/org/freedesktop/NetworkManager"_s, u"ActivateConnection"_s);
    QCOMPARE(calls.size(), 1);
    QCOMPARE(calls.first().toList().value(0).value<QDBusObjectPath>().path(), connection);
    QCOMPARE(m_mock->calls(u"/org/freedesktop/NetworkManager"_s, u"AddAndActivateConnection"_s).size(), 0);
}

void TestWifi::refused()
{
    m_mock->addWifiDevice();
    m_mock->addAccessPoint(u"AP1"_s, u"Library"_s, 50, open);
    m_mock->refuseJoins();
    Wifi wifi;
    QTRY_COMPARE(wifi.networks()->rowCount(), 1);
    QSignalSpy failed(&wifi, &Wifi::failed);
    wifi.join(u"Library"_s);
    QTRY_COMPARE(failed.size(), 1);
    QCOMPARE(failed.first(), (QVariantList{u"Library"_s, u"Only an administrator can change the network settings."_s}));
    QCOMPARE(wifi.joining(), QString());
}

// Joining a new network adds it for everyone on the computer, which needs an
// administrator: Settings asks polkit itself, for its own process, letting
// it ask the person for a password. NetworkManager could not say that they
// put the prompt away.
void TestWifi::asksPolkitFirst()
{
    m_mock->addWifiDevice();
    m_mock->addAccessPoint(u"AP1"_s, u"Library"_s, 50, open);
    Wifi wifi;
    QTRY_COMPARE(wifi.networks()->rowCount(), 1);
    QSignalSpy joined(&wifi, &Wifi::joined);
    wifi.join(u"Library"_s);
    QCOMPARE(wifi.joining(), u"Library"_s);
    QTRY_COMPARE(joined.size(), 1);
    QCOMPARE(m_mock->polkitAsked(), QStringList{u"org.freedesktop.NetworkManager.settings.modify.system 1 "_s
                                                + QDBusConnection::systemBus().baseService()});
}

void TestWifi::joinCancelled()
{
    m_mock->addWifiDevice();
    m_mock->addAccessPoint(u"AP1"_s, u"Library"_s, 50, open);
    m_mock->polkitSays(u"cancelled"_s);
    Wifi wifi;
    QTRY_COMPARE(wifi.networks()->rowCount(), 1);
    QSignalSpy failed(&wifi, &Wifi::failed);
    wifi.join(u"Library"_s);
    QVERIFY(role(wifi.networks(), u"Library"_s, WifiNetworks::JoiningRole).toBool());
    QTRY_COMPARE(wifi.joining(), QString());
    QVERIFY(!role(wifi.networks(), u"Library"_s, WifiNetworks::JoiningRole).toBool());
    wifi.joinHidden(u"Attic"_s, u"open"_s, {});
    QCOMPARE(wifi.joining(), u"Attic"_s);
    QTRY_COMPARE(wifi.joining(), QString());
    QCOMPARE(m_mock->polkitAsked().size(), 2);
    QCOMPARE(m_mock->connections(), QStringList());
    // The person knows: nothing to say.
    QCOMPARE(failed.size(), 0);
}

void TestWifi::joinNotAllowed_data()
{
    QTest::addColumn<QString>("answer");
    QTest::newRow("no, or a wrong password") << u"no"_s;
    QTest::newRow("nothing to ask with") << u"challenge"_s;
}

void TestWifi::joinNotAllowed()
{
    QFETCH(const QString, answer);
    m_mock->addWifiDevice();
    m_mock->addAccessPoint(u"AP1"_s, u"Library"_s, 50, open);
    m_mock->polkitSays(answer);
    Wifi wifi;
    QTRY_COMPARE(wifi.networks()->rowCount(), 1);
    QSignalSpy failed(&wifi, &Wifi::failed);
    wifi.join(u"Library"_s);
    QTRY_COMPARE(failed.size(), 1);
    QCOMPARE(failed.first(), (QVariantList{u"Library"_s, u"Only an administrator can change the network settings."_s}));
    QCOMPARE(wifi.joining(), QString());
    QCOMPARE(m_mock->connections(), QStringList());
}

// NetworkManager can do without polkit, and then decides itself.
void TestWifi::joinWithoutPolkit()
{
    m_mock->addWifiDevice();
    m_mock->addAccessPoint(u"AP1"_s, u"Library"_s, 50, open);
    m_mock->polkitSays(u"missing"_s);
    Wifi wifi;
    QTRY_COMPARE(wifi.networks()->rowCount(), 1);
    QSignalSpy joined(&wifi, &Wifi::joined);
    wifi.join(u"Library"_s);
    QTRY_COMPARE(joined.size(), 1);
}

// Anyone at the screen may join a network the computer knows.
void TestWifi::joinKnownAsksNoOne()
{
    m_mock->addWifiDevice();
    m_mock->addAccessPoint(u"AP1"_s, u"Home"_s, 80, psk);
    m_mock->addConnection(u"Con1"_s, u"Home"_s);
    m_mock->polkitSays(u"no"_s);
    Wifi wifi;
    QTRY_COMPARE(wifi.known(), QStringList{u"Home"_s});
    QTRY_COMPARE(wifi.networks()->rowCount(), 1);
    QSignalSpy joined(&wifi, &Wifi::joined);
    wifi.join(u"Home"_s);
    QTRY_COMPARE(joined.size(), 1);
    QCOMPARE(m_mock->polkitAsked(), QStringList());
}

// The old password stays when the new one is not let in.
void TestWifi::newPasswordCancelled()
{
    m_mock->addWifiDevice();
    m_mock->addAccessPoint(u"AP1"_s, u"Home"_s, 80, psk);
    const QString connection = m_mock->addConnection(u"Con1"_s, u"Home"_s);
    m_mock->polkitSays(u"cancelled"_s);
    Wifi wifi;
    QTRY_COMPARE(wifi.known(), QStringList{u"Home"_s});
    QTRY_COMPARE(wifi.networks()->rowCount(), 1);
    wifi.join(u"Home"_s, u"correct horse"_s);
    QCOMPARE(wifi.joining(), u"Home"_s);
    QTRY_COMPARE(wifi.joining(), QString());
    QCOMPARE(m_mock->connections(), QStringList{connection});
}

void TestWifi::unsupported()
{
    m_mock->addWifiDevice();
    m_mock->addAccessPoint(u"AP1"_s, u"Office"_s, 60, enterprise);
    Wifi wifi;
    QTRY_COMPARE(wifi.networks()->rowCount(), 1);
    QSignalSpy failed(&wifi, &Wifi::failed);
    wifi.join(u"Office"_s, u"password"_s);
    QCOMPARE(failed.size(), 1);
    QVERIFY(failed.first().at(1).toString().contains(u"user name"_s));
}

void TestWifi::forget()
{
    m_mock->addWifiDevice();
    const QString home = m_mock->addAccessPoint(u"AP1"_s, u"Home"_s, 80, psk);
    const QString connection = m_mock->addConnection(u"Con1"_s, u"Home"_s);
    m_mock->activate(connection, home);
    Wifi wifi;
    QTRY_COMPARE(wifi.known(), QStringList{u"Home"_s});
    wifi.forget(u"Home"_s);
    QTRY_COMPARE(m_mock->connections(), QStringList());
    QTRY_COMPARE(wifi.known(), QStringList());
}

void TestWifi::forgetCancelled()
{
    m_mock->addWifiDevice();
    m_mock->addAccessPoint(u"AP1"_s, u"Home"_s, 80, psk);
    const QString connection = m_mock->addConnection(u"Con1"_s, u"Home"_s);
    m_mock->polkitSays(u"cancelled"_s);
    Wifi wifi;
    QTRY_COMPARE(wifi.known(), QStringList{u"Home"_s});
    QSignalSpy failed(&wifi, &Wifi::failed);
    wifi.forget(u"Home"_s);
    QTRY_COMPARE(m_mock->polkitAsked().size(), 1);
    // Time for what must not happen.
    QTest::qWait(200);
    QCOMPARE(m_mock->connections(), QStringList{connection});
    QCOMPARE(wifi.known(), QStringList{u"Home"_s});
    QCOMPARE(failed.size(), 0);
}

void TestWifi::forgetNotAllowed()
{
    m_mock->addWifiDevice();
    m_mock->addAccessPoint(u"AP1"_s, u"Home"_s, 80, psk);
    const QString connection = m_mock->addConnection(u"Con1"_s, u"Home"_s);
    m_mock->polkitSays(u"no"_s);
    Wifi wifi;
    QTRY_COMPARE(wifi.known(), QStringList{u"Home"_s});
    QSignalSpy failed(&wifi, &Wifi::failed);
    wifi.forget(u"Home"_s);
    QTRY_COMPARE(failed.size(), 1);
    QCOMPARE(failed.first().at(1).toString(), u"Only an administrator can change the network settings."_s);
    QCOMPARE(m_mock->connections(), QStringList{connection});
}

void TestWifi::country()
{
    SystemSettings system;
    QTRY_VERIFY(system.available());
    QCOMPARE(system.values().value(u"wifiCountry"_s).toString(), u"GB"_s);
    QSignalSpy done(&system, &SystemSettings::done);
    system.set(u"wifiCountry"_s, u"AU"_s);
    QCOMPARE(system.busy(), QStringList{u"wifiCountry"_s});
    QTRY_COMPARE(done.size(), 1);
    QCOMPARE(done.first(), (QVariantList{u"wifiCountry"_s, false}));
    QCOMPARE(system.values().value(u"wifiCountry"_s).toString(), u"AU"_s);
    QCOMPARE(system.busy(), QStringList());
    const QVariantList calls = m_mock->systemCalls(u"Set"_s);
    QCOMPARE(calls.size(), 1);
    QCOMPARE(calls.first().toList().value(0).toString(), u"wifiCountry"_s);
    QCOMPARE(calls.first().toList().value(1).toString(), u"AU"_s);
    // Another program changed it: the Changed signal.
    SystemSettings other;
    QTRY_VERIFY(other.available());
    other.set(u"wifiCountry"_s, u"NZ"_s);
    QTRY_COMPARE(system.values().value(u"wifiCountry"_s).toString(), u"NZ"_s);
}

void TestWifi::countryRefused()
{
    m_mock->resetSystem(u"GB"_s, true);
    SystemSettings system;
    QTRY_VERIFY(system.available());
    QSignalSpy failed(&system, &SystemSettings::failed);
    system.set(u"wifiCountry"_s, u"AU"_s);
    QTRY_COMPARE(failed.size(), 1);
    QCOMPARE(failed.first(), (QVariantList{u"wifiCountry"_s, u"Only an administrator can change this."_s, true}));
    QCOMPARE(system.values().value(u"wifiCountry"_s).toString(), u"GB"_s);
}

// The person put the password prompt away: nothing changes, and there is
// nothing to tell them.
void TestWifi::countryCancelled()
{
    m_mock->cancelPrompts();
    SystemSettings system;
    QTRY_VERIFY(system.available());
    QSignalSpy failed(&system, &SystemSettings::failed);
    QSignalSpy done(&system, &SystemSettings::done);
    system.set(u"wifiCountry"_s, u"AU"_s);
    QCOMPARE(system.busy(), QStringList{u"wifiCountry"_s});
    QTRY_COMPARE(system.busy(), QStringList());
    QCOMPARE(system.values().value(u"wifiCountry"_s).toString(), u"GB"_s);
    QCOMPARE(failed.size(), 0);
    QCOMPARE(done.size(), 0);
}

void TestWifi::restartCancelled()
{
    m_mock->cancelPrompts();
    SystemSettings system;
    QTRY_VERIFY(system.available());
    QSignalSpy failed(&system, &SystemSettings::failed);
    system.restart();
    QCOMPARE(system.busy(), QStringList{u"restart"_s});
    QTRY_COMPARE(system.busy(), QStringList());
    QCOMPARE(failed.size(), 0);
}

QTEST_GUILESS_MAIN(TestWifi)
#include "tst_wifi.moc"
