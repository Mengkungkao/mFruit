// BluetoothLogic: what the Bluetooth page decides without BlueZ.
#include "bluetoothlogic.h"

#include <QTest>

using namespace Qt::StringLiterals;
using namespace BluetoothLogic;

namespace {
Device named(const QString &name, bool connected = false, int battery = -1)
{
    return {u"/org/bluez/hci0/dev_"_s + name, name, true, true, connected, battery};
}
} // namespace

class TestBluetoothLogic : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void deviceNames_data();
    void deviceNames();
    void deviceState();
    void statusWords_data();
    void statusWords();
    void summaryWords();
    void codes();
    void pins_data();
    void pins();
    void pairFailures_data();
    void pairFailures();
    void connectFailures_data();
    void connectFailures();
};

void TestBluetoothLogic::deviceNames_data()
{
    QTest::addColumn<QVariantMap>("properties");
    QTest::addColumn<QString>("name");
    QTest::addColumn<bool>("named");

    const QString address = u"AA:BB:CC:DD:EE:FF"_s;
    QTest::newRow("its own name") << QVariantMap{{u"Name"_s, u"K380"_s}, {u"Alias"_s, u"K380"_s}} << u"K380"_s << true;
    QTest::newRow("a name given here") << QVariantMap{{u"Name"_s, u"K380"_s}, {u"Alias"_s, u"Desk"_s}} << u"Desk"_s
                                       << true;
    // BlueZ makes an Alias of the address when there is no name.
    QTest::newRow("no name") << QVariantMap{{u"Alias"_s, u"AA-BB-CC-DD-EE-FF"_s}, {u"Address"_s, address}}
                             << u"AA-BB-CC-DD-EE-FF"_s << false;
    QTest::newRow("only an address") << QVariantMap{{u"Address"_s, address}} << address << false;
    QTest::newRow("a blank name") << QVariantMap{{u"Name"_s, u"  "_s}, {u"Alias"_s, u"  "_s}, {u"Address"_s, address}}
                                  << address << false;
    QTest::newRow("spaces and a line break") << QVariantMap{{u"Name"_s, u" My\nMouse "_s}, {u"Alias"_s, u" My\nMouse "_s}}
                                             << u"My Mouse"_s << true;
}

void TestBluetoothLogic::deviceNames()
{
    QFETCH(QVariantMap, properties);
    const Device d = device(u"/org/bluez/hci0/dev_1"_s, properties, -1);
    QCOMPARE(d.path, u"/org/bluez/hci0/dev_1"_s);
    QTEST(d.name, "name");
    QTEST(d.named, "named");
}

void TestBluetoothLogic::deviceState()
{
    const QVariantMap properties{{u"Name"_s, u"K380"_s}, {u"Paired"_s, true}, {u"Connected"_s, true}};
    const Device d = device(u"/d"_s, properties, 80);
    QVERIFY(d.paired);
    QVERIFY(d.connected);
    QCOMPARE(d.battery, 80);
    const Device other = device(u"/d"_s, {{u"Name"_s, u"K380"_s}}, -1);
    QVERIFY(!other.paired);
    QVERIFY(!other.connected);
    QCOMPARE(other.battery, -1);
}

void TestBluetoothLogic::statusWords_data()
{
    QTest::addColumn<Device>("device");
    QTest::addColumn<QString>("doing");
    QTest::addColumn<QString>("words");

    QTest::newRow("away") << named(u"K380"_s) << QString() << u"Not Connected"_s;
    QTest::newRow("connected") << named(u"K380"_s, true) << QString() << u"Connected"_s;
    QTest::newRow("battery") << named(u"K380"_s, true, 80) << QString() << u"Connected · 80%"_s;
    QTest::newRow("flat") << named(u"K380"_s, true, 0) << QString() << u"Connected · 0%"_s;
    // The last level known says nothing once it is away.
    QTest::newRow("away, battery") << named(u"K380"_s, false, 80) << QString() << u"Not Connected"_s;
    QTest::newRow("connecting") << named(u"K380"_s) << u"Connecting"_s << u"Connecting…"_s;
}

void TestBluetoothLogic::statusWords()
{
    QFETCH(Device, device);
    QFETCH(QString, doing);
    QTEST(status(device, doing), "words");
}

void TestBluetoothLogic::summaryWords()
{
    QCOMPARE(summary(false, false, {}), QString());
    QCOMPARE(summary(true, false, {}), u"Off"_s);
    // BlueZ can still have a device as connected for a moment.
    QCOMPARE(summary(true, false, {named(u"K380"_s, true)}), u"Off"_s);
    QCOMPARE(summary(true, true, {named(u"K380"_s)}), u"Not Connected"_s);
    QCOMPARE(summary(true, true, {named(u"JBL"_s), named(u"K380"_s, true)}), u"K380"_s);
    QCOMPARE(summary(true, true, {named(u"JBL"_s, true), named(u"K380"_s, true)}), u"2 Connected"_s);
}

void TestBluetoothLogic::codes()
{
    QCOMPARE(code(123456), u"123456"_s);
    QCOMPARE(code(42), u"000042"_s);
    QCOMPARE(code(0), u"000000"_s);
}

void TestBluetoothLogic::pins_data()
{
    QTest::addColumn<QString>("pin");
    QTest::addColumn<bool>("number");
    QTest::addColumn<QString>("problem");

    const QString empty = u"Enter the code the device shows or came with."_s;
    QTest::newRow("0000") << u"0000"_s << false << QString();
    QTest::newRow("letters") << u"abc1"_s << false << QString();
    QTest::newRow("no PIN") << QString() << false << empty;
    QTest::newRow("17 characters") << u"12345678901234567"_s << false << u"A PIN has at most 16 characters."_s;
    QTest::newRow("a passkey") << u"000042"_s << true << QString();
    QTest::newRow("no passkey") << QString() << true << empty;
    QTest::newRow("letters in a passkey") << u"12a456"_s << true << u"This code is a number of up to 6 digits."_s;
    QTest::newRow("7 digits") << u"1234567"_s << true << u"This code is a number of up to 6 digits."_s;
}

void TestBluetoothLogic::pins()
{
    QFETCH(QString, pin);
    QFETCH(bool, number);
    QTEST(pinProblem(pin, number), "problem");
}

void TestBluetoothLogic::pairFailures_data()
{
    QTest::addColumn<QString>("error");
    QTest::addColumn<QString>("message");
    QTest::addColumn<QString>("words");

    const QString silent = u"“K380” did not answer. Make sure it is on, nearby and in pairing mode."_s;
    QTest::newRow("no answer") << u"org.bluez.Error.ConnectionAttemptFailed"_s << u"Page Timeout"_s << silent;
    QTest::newRow("too slow") << u"org.bluez.Error.AuthenticationTimeout"_s << u"Authentication Timeout"_s << silent;
    QTest::newRow("no reply") << u"org.freedesktop.DBus.Error.NoReply"_s << QString() << silent;
    QTest::newRow("wrong code") << u"org.bluez.Error.AuthenticationFailed"_s << u"Authentication Failed"_s
                                << u"The code was not right, or “K380” turned the pairing down. Try again."_s;
    QTest::newRow("turned down") << u"org.bluez.Error.AuthenticationRejected"_s << u"Authentication Rejected"_s
                                 << u"“K380” turned the pairing down."_s;
    QTest::newRow("cancelled there") << u"org.bluez.Error.AuthenticationCanceled"_s << u"Authentication Canceled"_s
                                     << u"The pairing was cancelled on “K380”."_s;
    QTest::newRow("busy") << u"org.bluez.Error.InProgress"_s << u"In Progress"_s
                          << u"Bluetooth is busy. Wait a moment and try again."_s;
    QTest::newRow("off") << u"org.bluez.Error.NotReady"_s << u"Resource Not Ready"_s << u"Bluetooth is off."_s;
    const QString gone = u"“K380” is no longer in range."_s;
    QTest::newRow("gone") << u"org.freedesktop.DBus.Error.UnknownObject"_s << QString() << gone;
    QTest::newRow("gone, older BlueZ") << u"org.freedesktop.DBus.Error.UnknownMethod"_s << QString() << gone;
    QTest::newRow("no BlueZ") << u"org.freedesktop.DBus.Error.ServiceUnknown"_s << QString()
                              << u"The Bluetooth service is not running."_s;
    // Something else: BlueZ's own words.
    QTest::newRow("other") << u"org.bluez.Error.Failed"_s << u"Something odd"_s
                           << u"“K380” could not be paired: Something odd."_s;
    QTest::newRow("other, no words") << u"org.bluez.Error.Failed"_s << QString() << u"“K380” could not be paired."_s;
}

void TestBluetoothLogic::pairFailures()
{
    QFETCH(QString, error);
    QFETCH(QString, message);
    QTEST(pairFailure(u"K380"_s, error, message), "words");
}

void TestBluetoothLogic::connectFailures_data()
{
    QTest::addColumn<QString>("error");
    QTest::addColumn<QString>("message");
    QTest::addColumn<QString>("words");

    // BlueZ's own words (src/error.h) and the kernel's strerror.
    const QString failed = u"org.bluez.Error.Failed"_s;
    const QString silent = u"“K380” did not answer. Make sure it is on and nearby."_s;
    QTest::newRow("page timeout") << failed << u"br-connection-page-timeout"_s << silent;
    QTest::newRow("host is down") << failed << u"Host is down"_s << silent;
    QTest::newRow("LE abort") << failed << u"le-connection-abort-by-local"_s << silent;
    QTest::newRow("classic abort") << failed << u"br-connection-aborted-by-local"_s << silent;
    QTest::newRow("no socket") << failed << u"br-connection-create-socket"_s << silent;
    const QString down = u"“K380” turned the connection down. It may be connected to another device."_s;
    QTest::newRow("refused") << failed << u"br-connection-refused"_s << down;
    QTest::newRow("LE refused") << failed << u"le-connection-abort-by-remote"_s << down;
    QTest::newRow("classic, refused later") << failed << u"br-connection-aborted-by-remote"_s << down;
    QTest::newRow("radio busy") << failed << u"br-connection-busy"_s
                                << u"Bluetooth is busy. Wait a moment and try again."_s;
    QTest::newRow("LE in progress") << failed << u"Operation already in progress"_s
                                    << u"Bluetooth is busy. Wait a moment and try again."_s;
    QTest::newRow("LE already") << failed << u"le-connection-already-connected"_s << QString();
    QTest::newRow("no reply") << u"org.freedesktop.DBus.Error.NoReply"_s << QString() << silent;
    QTest::newRow("key gone") << failed << u"br-connection-key-missing"_s
                              << u"“K380” no longer knows this computer. Forget it here, put it in pairing mode and "
                                 "pair it again."_s;
    const QString useless = u"“K380” offers nothing that this computer can use."_s;
    QTest::newRow("no profile") << u"org.bluez.Error.NotAvailable"_s << u"br-connection-profile-unavailable"_s << useless;
    QTest::newRow("no profile, older") << failed << u"br-connection-profile-unavailable"_s << useless;
    // Connected already: nothing to tell.
    QTest::newRow("already") << u"org.bluez.Error.AlreadyConnected"_s << u"Already Connected"_s << QString();
    QTest::newRow("busy") << u"org.bluez.Error.InProgress"_s << u"In Progress"_s
                          << u"Bluetooth is busy. Wait a moment and try again."_s;
    QTest::newRow("off") << u"org.bluez.Error.NotReady"_s << u"Resource Not Ready"_s << u"Bluetooth is off."_s;
    QTest::newRow("gone") << u"org.freedesktop.DBus.Error.UnknownObject"_s << QString()
                          << u"“K380” is no longer in range."_s;
    QTest::newRow("other") << failed << u"br-connection-unknown"_s
                           << u"“K380” could not be connected: br-connection-unknown."_s;
}

void TestBluetoothLogic::connectFailures()
{
    QFETCH(QString, error);
    QFETCH(QString, message);
    QTEST(connectFailure(u"K380"_s, error, message), "words");
}

QTEST_GUILESS_MAIN(TestBluetoothLogic)

#include "tst_bluetoothlogic.moc"
