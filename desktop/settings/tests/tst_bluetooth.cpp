// Bluetooth and its pairing agent against MockBluez, a stand-in for BlueZ on
// a private bus. Skips without dbus-daemon and python3-dbusmock, which
// MockBus needs.
#include "bluetooth.h"
#include "bluetoothagent.h"
#include "mockbluez.h"
#include "mockbus.h"

#include <QAbstractItemModelTester>
#include <QDBusObjectPath>
#include <QDBusPendingCallWatcher>
#include <QFile>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>
#include <linux/rfkill.h>

using namespace Qt::StringLiterals;

namespace {
const QString hci0 = u"/org/bluez/hci0"_s;
const QVariantMap paired{{u"Paired"_s, true}, {u"Trusted"_s, true}};
const QVariantMap connected{{u"Paired"_s, true}, {u"Trusted"_s, true}, {u"Connected"_s, true}};

QStringList column(const BluetoothDevices *devices, int role)
{
    QStringList list;
    for (int i = 0; i < devices->rowCount(); ++i)
        list << devices->data(devices->index(i), role).toString();
    return list;
}

QStringList names(const BluetoothDevices *devices)
{
    return column(devices, BluetoothDevices::NameRole);
}

QStringList statuses(const BluetoothDevices *devices)
{
    return column(devices, BluetoothDevices::StatusRole);
}
} // namespace

// Ends the test when the pairing did not start.
#define START_PAIRING(bluetooth, kind) \
    startPairing(bluetooth, kind); \
    if (QTest::currentTestFailed()) \
    return

class TestBluetooth : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void initTestCase();
    void init();
    void cleanup();

    void noBluez();
    void noAdapter();
    void lists();
    void devicesComeAndGo();
    void secondAdapter();
    void bluezRestarts();

    void turnOffAndOn();
    void changeOfMind();
    void turnOnFails();
    void blockedRadio();
    void blockedByASwitch();
    void blockCannotBeLifted();

    void searchFollowsThePage();
    void searchTriesAgain();
    void noSearchByItselfWithSound();
    void searchWithSound();
    void searchWithSoundIsOneRound();
    void whatASearchDisturbs();
    void soundThatComesStopsTheSearch();

    void pairs();
    void pairsWhenBluezAsksLeave();
    void typeACodeOnTheDevice();
    void typeAPinOnTheDevice();
    void compareCodes();
    void codesDiffer();
    void pinOfTheDevice();
    void numberOnTheDevice();
    void bluezGivesUpItsQuestion();
    void cancelPairing();
    void cancelAtOnce();
    void leavingThePageCancels();
    void pairingFails_data();
    void pairingFails();
    void onePairingAtATime();
    void bluezRestartsWhilePairing();
    void onlyBluezMayAsk();
    void pairedAndNothingToTell_data();
    void pairedAndNothingToTell();
    void pairedButDoesNotConnect();
    void droppedAfterPairing();
    void droppedAndBackByItself();
    void droppedForGood();
    void droppedAndForgotten();

    void connects();
    void connectFails();
    void connectFailsAtOnce();
    void disconnects();
    void disconnectFails();
    void forgets();
    void forgetFails();
    void deviceDetails();

private:
    // A Bluetooth with a nearby device, being paired as kind says.
    void startPairing(Bluetooth &bluetooth, const QString &kind);

    MockBus *m_mock = nullptr;
    MockBluez *m_bluez = nullptr;
    QString m_device;
};

void TestBluetooth::initTestCase()
{
    if (!MockBus::available())
        QSKIP("needs dbus-daemon and python3-dbusmock");
    m_mock = new MockBus(this);
    QVERIFY2(m_mock->start(), qPrintable(m_mock->why()));
    m_bluez = new MockBluez(m_mock->bus(), this);
}

void TestBluetooth::init()
{
    qunsetenv("MFRUIT_RFKILL_DEVICE");
    m_bluez->stop();
    m_bluez->reset();
    QVERIFY(m_bluez->start());
    m_device.clear();
}

void TestBluetooth::cleanup()
{
    if (!m_bluez)
        return;
    // The calls that the test's Bluetooth made at its end reach the stand-in
    // before this one's answer, not in the next test.
    const QDBusMessage last = QDBusMessage::createMethodCall(
        u"org.bluez"_s, u"/"_s, u"org.freedesktop.DBus.ObjectManager"_s, u"GetManagedObjects"_s);
    QDBusPendingCallWatcher watcher(QDBusConnection::systemBus().asyncCall(last));
    QSignalSpy finished(&watcher, &QDBusPendingCallWatcher::finished);
    QTRY_COMPARE(finished.size(), 1);
}

// Lists --------------------------------------------------------------------------

void TestBluetooth::noBluez()
{
    m_bluez->stop();
    Bluetooth bluetooth;
    QTest::qWait(100);
    QVERIFY(!bluetooth.available());
    QVERIFY(!bluetooth.hasAdapter());
    QCOMPARE(bluetooth.summary(), QString());
}

void TestBluetooth::noAdapter()
{
    Bluetooth bluetooth;
    QTRY_VERIFY(bluetooth.available());
    QVERIFY(!bluetooth.hasAdapter());
    QVERIFY(!bluetooth.powered());
    QCOMPARE(bluetooth.summary(), QString());
}

void TestBluetooth::lists()
{
    m_bluez->addAdapter();
    const QString speaker = m_bluez->addDevice(hci0, u"speaker"_s, paired);
    const QString keyboard = m_bluez->addDevice(hci0, u"Keyboard"_s, connected);
    m_bluez->setBattery(keyboard, 80);
    m_bluez->addDevice(hci0, u"Phone"_s);
    m_bluez->addDevice(hci0, u"headset"_s);
    m_bluez->addDevice(hci0, QString());
    Bluetooth bluetooth;
    QAbstractItemModelTester pairedTester(bluetooth.devices(), QAbstractItemModelTester::FailureReportingMode::QtTest);
    QAbstractItemModelTester nearbyTester(bluetooth.nearby(), QAbstractItemModelTester::FailureReportingMode::QtTest);
    QTRY_COMPARE(names(bluetooth.devices()), (QStringList{u"Keyboard"_s, u"speaker"_s}));
    QCOMPARE(statuses(bluetooth.devices()), (QStringList{u"Connected · 80%"_s, u"Not Connected"_s}));
    QCOMPARE(column(bluetooth.devices(), BluetoothDevices::PathRole), (QStringList{keyboard, speaker}));
    QCOMPARE(column(bluetooth.devices(), BluetoothDevices::BatteryRole), (QStringList{u"80"_s, u"-1"_s}));
    // Without the one that does not say its name.
    QCOMPARE(names(bluetooth.nearby()), (QStringList{u"headset"_s, u"Phone"_s}));
    QVERIFY(bluetooth.available());
    QVERIFY(bluetooth.hasAdapter());
    QVERIFY(bluetooth.powered());
    QVERIFY(!bluetooth.busy());
    QCOMPARE(bluetooth.summary(), u"Keyboard"_s);
}

void TestBluetooth::devicesComeAndGo()
{
    m_bluez->addAdapter();
    Bluetooth bluetooth;
    QTRY_VERIFY(bluetooth.hasAdapter());
    QAbstractItemModelTester tester(bluetooth.nearby(), QAbstractItemModelTester::FailureReportingMode::QtTest);
    QCOMPARE(bluetooth.summary(), u"Not Connected"_s);
    const QString phone = m_bluez->addDevice(hci0, u"Phone"_s);
    const QString late = m_bluez->addDevice(hci0, QString());
    QTRY_COMPARE(names(bluetooth.nearby()), QStringList{u"Phone"_s});
    // BlueZ often learns the name later.
    m_bluez->setDevice(late, u"Alias"_s, u"Mouse"_s);
    m_bluez->setDevice(late, u"Name"_s, u"Mouse"_s);
    QTRY_COMPARE(names(bluetooth.nearby()), (QStringList{u"Mouse"_s, u"Phone"_s}));
    m_bluez->removeDevice(phone);
    QTRY_COMPARE(names(bluetooth.nearby()), QStringList{u"Mouse"_s});
    m_bluez->setDevice(late, u"Paired"_s, true);
    QTRY_COMPARE(names(bluetooth.devices()), QStringList{u"Mouse"_s});
    QCOMPARE(bluetooth.nearby()->rowCount(), 0);
    m_bluez->setDevice(late, u"Connected"_s, true);
    QTRY_COMPARE(bluetooth.summary(), u"Mouse"_s);
    m_bluez->setBattery(late, 50);
    QTRY_COMPARE(statuses(bluetooth.devices()), QStringList{u"Connected · 50%"_s});
    m_bluez->setBattery(late, 49);
    QTRY_COMPARE(statuses(bluetooth.devices()), QStringList{u"Connected · 49%"_s});
    m_bluez->setBattery(late, -1);
    QTRY_COMPARE(statuses(bluetooth.devices()), QStringList{u"Connected"_s});
}

void TestBluetooth::secondAdapter()
{
    // The first is off, so the second one's devices are the ones nearby.
    m_bluez->addAdapter(u"hci0"_s, false);
    const QString second = m_bluez->addAdapter(u"hci1"_s);
    m_bluez->addDevice(hci0, u"Old Phone"_s);
    m_bluez->addDevice(second, u"Phone"_s);
    Bluetooth bluetooth;
    QTRY_VERIFY(bluetooth.powered());
    QTRY_COMPARE(names(bluetooth.nearby()), QStringList{u"Phone"_s});
    bluetooth.setActive(true);
    QTRY_VERIFY(m_bluez->calls().contains(u"StartDiscovery "_s + second));
    // The switch is for both.
    bluetooth.setPowered(false);
    QTRY_VERIFY(m_bluez->calls().contains(u"Set Powered false "_s + second));
    QTRY_VERIFY(!bluetooth.powered());
    m_bluez->clearCalls();
    bluetooth.setPowered(true);
    QTRY_VERIFY(m_bluez->calls().contains(u"Set Powered true "_s + hci0));
    QTRY_VERIFY(m_bluez->calls().contains(u"Set Powered true "_s + second));
}

void TestBluetooth::bluezRestarts()
{
    m_bluez->addAdapter();
    m_bluez->addDevice(hci0, u"Keyboard"_s, connected);
    Bluetooth bluetooth;
    bluetooth.setActive(true);
    QTRY_COMPARE(bluetooth.summary(), u"Keyboard"_s);
    QTRY_VERIFY(bluetooth.discovering());
    m_bluez->stop();
    QTRY_VERIFY(!bluetooth.available());
    QVERIFY(!bluetooth.hasAdapter());
    QVERIFY(!bluetooth.discovering());
    QCOMPARE(bluetooth.devices()->rowCount(), 0);
    m_bluez->setAdapter(hci0, u"Discovering"_s, false);
    m_bluez->clearCalls();
    QVERIFY(m_bluez->start());
    QTRY_COMPARE(bluetooth.summary(), u"Keyboard"_s);
    // The page still shows, so it looks for devices again.
    QTRY_COMPARE(m_bluez->calls(), QStringList{u"StartDiscovery "_s + hci0});
    QTRY_VERIFY(bluetooth.discovering());
}

// On and off ---------------------------------------------------------------------

void TestBluetooth::turnOffAndOn()
{
    m_bluez->addAdapter();
    m_bluez->addDevice(hci0, u"Keyboard"_s, paired);
    m_bluez->addDevice(hci0, u"Phone"_s);
    Bluetooth bluetooth;
    QTRY_VERIFY(bluetooth.powered());
    QStringList seen;
    connect(&bluetooth, &Bluetooth::changed, this, [&] { seen << (bluetooth.powered() ? u"on"_s : u"off"_s); });
    bluetooth.setPowered(false);
    // Shown at once.
    QVERIFY(!bluetooth.powered());
    QCOMPARE(bluetooth.summary(), u"Off"_s);
    QTRY_COMPARE(m_bluez->adapterProperty(hci0, u"Powered"_s).toBool(), false);
    QTRY_COMPARE(bluetooth.nearby()->rowCount(), 0);
    QTest::qWait(50);
    // It never went back on the way.
    QVERIFY(!seen.contains(u"on"_s));
    seen.clear();
    bluetooth.setPowered(true);
    QVERIFY(bluetooth.powered());
    QTRY_COMPARE(m_bluez->adapterProperty(hci0, u"Powered"_s).toBool(), true);
    QTest::qWait(50);
    QVERIFY(!seen.contains(u"off"_s));
    QCOMPARE(bluetooth.summary(), u"Not Connected"_s);
    // Turned off elsewhere, as in Control Centre.
    m_bluez->setAdapter(hci0, u"Powered"_s, false);
    QTRY_VERIFY(!bluetooth.powered());
    QCOMPARE(bluetooth.summary(), u"Off"_s);
}

void TestBluetooth::changeOfMind()
{
    // Off, and on again before BlueZ has turned it off.
    m_bluez->addAdapter();
    Bluetooth bluetooth;
    QTRY_VERIFY(bluetooth.powered());
    m_bluez->holdCall(u"Set"_s);
    bluetooth.setPowered(false);
    QTRY_COMPARE(m_bluez->calls(), QStringList{u"Set Powered false "_s + hci0});
    bluetooth.setPowered(true);
    QVERIFY(bluetooth.powered());
    m_bluez->release();
    QTRY_COMPARE(m_bluez->calls(), (QStringList{u"Set Powered false "_s + hci0, u"Set Powered true "_s + hci0}));
    QTRY_COMPARE(m_bluez->adapterProperty(hci0, u"Powered"_s).toBool(), true);
    QTest::qWait(50);
    QVERIFY(bluetooth.powered());
    // Three times: the last one is what BlueZ already does.
    m_bluez->clearCalls();
    m_bluez->holdCall(u"Set"_s);
    bluetooth.setPowered(false);
    bluetooth.setPowered(true);
    bluetooth.setPowered(false);
    QTRY_COMPARE(m_bluez->calls().size(), 1);
    m_bluez->release();
    QTRY_COMPARE(m_bluez->adapterProperty(hci0, u"Powered"_s).toBool(), false);
    QTest::qWait(50);
    QCOMPARE(m_bluez->calls(), QStringList{u"Set Powered false "_s + hci0});
    QVERIFY(!bluetooth.powered());
}

void TestBluetooth::turnOnFails()
{
    m_bluez->addAdapter(u"hci0"_s, false);
    m_bluez->fail(u"Set"_s, u"org.bluez.Error.Failed"_s, u"Failed"_s);
    Bluetooth bluetooth;
    QTRY_VERIFY(bluetooth.hasAdapter());
    QSignalSpy failed(&bluetooth, &Bluetooth::failed);
    bluetooth.setPowered(true);
    QTRY_COMPARE(failed.size(), 1);
    QCOMPARE(failed[0], (QVariantList{QString(), u"power"_s, u"Bluetooth did not turn on. Try again."_s}));
    QVERIFY(!bluetooth.powered());
}

void TestBluetooth::blockedRadio()
{
    QTemporaryDir dir;
    QFile rfkill(dir.filePath(u"rfkill"_s));
    QVERIFY(rfkill.open(QIODevice::ReadWrite));
    qputenv("MFRUIT_RFKILL_DEVICE", rfkill.fileName().toUtf8());
    m_bluez->addAdapter(u"hci0"_s, false);
    m_bluez->setAdapter(hci0, u"PowerState"_s, u"off-blocked"_s);
    Bluetooth bluetooth;
    QTRY_VERIFY(bluetooth.hasAdapter());
    QSignalSpy failed(&bluetooth, &Bluetooth::failed);
    bluetooth.setPowered(true);
    QVERIFY(bluetooth.powered());
    // Bluetooth's radios, unblocked.
    const QByteArray written = rfkill.readAll();
    QCOMPARE(written.size(), RFKILL_EVENT_SIZE_V1);
    rfkill_event event = {};
    memcpy(&event, written.constData(), RFKILL_EVENT_SIZE_V1);
    QCOMPARE(int(event.type), int(RFKILL_TYPE_BLUETOOTH));
    QCOMPARE(int(event.op), int(RFKILL_OP_CHANGE_ALL));
    QCOMPARE(int(event.soft), 0);
    // BlueZ is asked once it has seen the block go, not before.
    QTest::qWait(50);
    QCOMPARE(m_bluez->calls(), QStringList());
    m_bluez->setAdapter(hci0, u"PowerState"_s, u"off"_s);
    QTRY_COMPARE(m_bluez->calls(), QStringList{u"Set Powered true "_s + hci0});
    QTRY_COMPARE(m_bluez->adapterProperty(hci0, u"Powered"_s).toBool(), true);
    QVERIFY(bluetooth.powered());
    QCOMPARE(failed.size(), 0);
}

void TestBluetooth::blockedByASwitch()
{
    QTemporaryDir dir;
    QFile rfkill(dir.filePath(u"rfkill"_s));
    QVERIFY(rfkill.open(QIODevice::ReadWrite));
    qputenv("MFRUIT_RFKILL_DEVICE", rfkill.fileName().toUtf8());
    m_bluez->addAdapter(u"hci0"_s, false);
    m_bluez->setAdapter(hci0, u"PowerState"_s, u"off-blocked"_s);
    Bluetooth bluetooth;
    QTRY_VERIFY(bluetooth.hasAdapter());
    QSignalSpy failed(&bluetooth, &Bluetooth::failed);
    bluetooth.setPowered(true);
    // The block stays.
    QTRY_COMPARE(failed.size(), 1);
    QCOMPARE(failed[0], (QVariantList{QString(), u"power"_s, u"A switch on this computer keeps Bluetooth off."_s}));
    QVERIFY(!bluetooth.powered());
    QCOMPARE(m_bluez->calls(), QStringList());
}

void TestBluetooth::blockCannotBeLifted()
{
    qputenv("MFRUIT_RFKILL_DEVICE", "/nonexistent/rfkill");
    m_bluez->addAdapter(u"hci0"_s, false);
    m_bluez->setAdapter(hci0, u"PowerState"_s, u"off-blocked"_s);
    Bluetooth bluetooth;
    QTRY_VERIFY(bluetooth.hasAdapter());
    QSignalSpy failed(&bluetooth, &Bluetooth::failed);
    bluetooth.setPowered(true);
    QTRY_COMPARE(failed.size(), 1);
    QCOMPARE(failed[0], (QVariantList{QString(), u"power"_s,
                                      u"Bluetooth is blocked, and Settings could not unblock it."_s}));
    QVERIFY(!bluetooth.powered());
}

// The search ------------------------------------------------------------------------

void TestBluetooth::searchFollowsThePage()
{
    m_bluez->addAdapter();
    Bluetooth bluetooth;
    QTRY_VERIFY(bluetooth.powered());
    QTest::qWait(50);
    QCOMPARE(m_bluez->calls(), QStringList());
    QVERIFY(!bluetooth.discovering());
    bluetooth.setActive(true);
    QTRY_VERIFY(bluetooth.discovering());
    bluetooth.setActive(false);
    QTRY_VERIFY(!bluetooth.discovering());
    QCOMPARE(m_bluez->calls(), (QStringList{u"StartDiscovery "_s + hci0, u"StopDiscovery "_s + hci0}));
    // Not while Bluetooth is off; again once it is on.
    bluetooth.setPowered(false);
    QTRY_COMPARE(m_bluez->adapterProperty(hci0, u"Powered"_s).toBool(), false);
    // And Bluetooth has heard it.
    QTRY_VERIFY(!bluetooth.powered());
    QTRY_VERIFY(!bluetooth.busy());
    m_bluez->clearCalls();
    bluetooth.setActive(true);
    QTest::qWait(50);
    QCOMPARE(m_bluez->calls(), QStringList());
    bluetooth.setPowered(true);
    QTRY_VERIFY(bluetooth.discovering());
    QCOMPARE(m_bluez->calls(), (QStringList{u"Set Powered true "_s + hci0, u"StartDiscovery "_s + hci0}));
}

void TestBluetooth::searchTriesAgain()
{
    m_bluez->addAdapter();
    m_bluez->fail(u"StartDiscovery"_s, u"org.bluez.Error.NotReady"_s, u"Resource Not Ready"_s);
    Bluetooth bluetooth;
    bluetooth.setActive(true);
    QTRY_COMPARE(m_bluez->calls().size(), 1);
    QTest::qWait(50);
    QVERIFY(!bluetooth.discovering());
    QCOMPARE(m_bluez->calls().size(), 1);
    m_bluez->fail(u"StartDiscovery"_s, QString());
    QTRY_VERIFY(bluetooth.discovering());
    QCOMPARE(m_bluez->calls().size(), 2);
}

// A speaker plays over Bluetooth: a search makes it stutter, so opening the
// page does not start one.
void TestBluetooth::noSearchByItselfWithSound()
{
    m_bluez->addAdapter();
    const QString speaker = m_bluez->addDevice(hci0, u"JBL Flip 5"_s, connected);
    m_bluez->setSound(speaker, true);
    Bluetooth bluetooth;
    QTRY_VERIFY(bluetooth.searchDisturbs());
    bluetooth.setActive(true);
    QTest::qWait(100);
    QCOMPARE(m_bluez->calls(), QStringList());
    QVERIFY(!bluetooth.discovering());
    // The speaker goes: the page looks for devices by itself again.
    m_bluez->setSound(speaker, false);
    QTRY_VERIFY(bluetooth.discovering());
    QVERIFY(!bluetooth.searchDisturbs());
}

// Asked for, it searches for a while and stops by itself.
void TestBluetooth::searchWithSound()
{
    m_bluez->addAdapter();
    const QString speaker = m_bluez->addDevice(hci0, u"JBL Flip 5"_s, connected);
    m_bluez->setSound(speaker, true);
    Bluetooth bluetooth;
    bluetooth.setSearchTime(300);
    QTRY_VERIFY(bluetooth.searchDisturbs());
    // Not while the page does not show.
    bluetooth.search();
    QTest::qWait(50);
    QCOMPARE(m_bluez->calls(), QStringList());
    bluetooth.setActive(true);
    QTest::qWait(50);
    QCOMPARE(m_bluez->calls(), QStringList());
    bluetooth.search();
    QTRY_VERIFY(bluetooth.discovering());
    QTRY_VERIFY(!bluetooth.discovering());
    QCOMPARE(m_bluez->calls(), (QStringList{u"StartDiscovery "_s + hci0, u"StopDiscovery "_s + hci0}));
    // Leaving the page ends it, for good.
    bluetooth.setSearchTime(60000);
    bluetooth.search();
    QTRY_VERIFY(bluetooth.discovering());
    bluetooth.setActive(false);
    QTRY_VERIFY(!bluetooth.discovering());
    m_bluez->clearCalls();
    bluetooth.setActive(true);
    QTest::qWait(50);
    QCOMPARE(m_bluez->calls(), QStringList());
}

// BlueZ goes through all channels in a little over ten seconds, rests for five
// and starts again: the search ends in that rest, before the sound breaks up
// a second time.
void TestBluetooth::searchWithSoundIsOneRound()
{
    Bluetooth bluetooth;
    QVERIFY2(bluetooth.searchTime() >= 11000, qPrintable(QString::number(bluetooth.searchTime())));
    QVERIFY2(bluetooth.searchTime() <= 14000, qPrintable(QString::number(bluetooth.searchTime())));
}

// The names of the devices whose sound a search breaks up, for the question.
void TestBluetooth::whatASearchDisturbs()
{
    m_bluez->addAdapter();
    const QString speaker = m_bluez->addDevice(hci0, u"JBL Flip 5"_s, connected);
    m_bluez->addDevice(hci0, u"Keyboard"_s, connected);
    const QString headphones = m_bluez->addDevice(hci0, u"Headphones"_s, connected);
    Bluetooth bluetooth;
    QTRY_VERIFY(bluetooth.powered());
    QCOMPARE(bluetooth.searchDisturbsWhat(), QString());
    m_bluez->setSound(speaker, true);
    QTRY_COMPARE(bluetooth.searchDisturbsWhat(), u"JBL Flip 5"_s);
    m_bluez->setSound(headphones, true);
    QTRY_COMPARE(bluetooth.searchDisturbsWhat(), u"Headphones and JBL Flip 5"_s);
    m_bluez->setSound(speaker, false);
    QTRY_COMPARE(bluetooth.searchDisturbsWhat(), u"Headphones"_s);
}

// A speaker connected while the page looks for devices.
void TestBluetooth::soundThatComesStopsTheSearch()
{
    m_bluez->addAdapter();
    const QString speaker = m_bluez->addDevice(hci0, u"JBL Flip 5"_s, paired);
    Bluetooth bluetooth;
    bluetooth.setActive(true);
    QTRY_VERIFY(bluetooth.discovering());
    m_bluez->setDevice(speaker, u"Connected"_s, true);
    m_bluez->setSound(speaker, true);
    QTRY_VERIFY(!bluetooth.discovering());
    QVERIFY(bluetooth.searchDisturbs());
    // Nor does BlueZ starting anew forget it.
    m_bluez->stop();
    QTRY_VERIFY(!bluetooth.available());
    QVERIFY(!bluetooth.searchDisturbs());
    m_bluez->clearCalls();
    QVERIFY(m_bluez->start());
    QTRY_VERIFY(bluetooth.searchDisturbs());
    QTest::qWait(50);
    QCOMPARE(m_bluez->calls(), QStringList());
}

// Pairing -----------------------------------------------------------------------------

void TestBluetooth::startPairing(Bluetooth &bluetooth, const QString &kind)
{
    m_bluez->addAdapter();
    m_device = m_bluez->addDevice(hci0, u"Thing"_s);
    m_bluez->setPairing(kind);
    bluetooth.setActive(true);
    QTRY_VERIFY(bluetooth.discovering());
    QTRY_COMPARE(bluetooth.nearby()->rowCount(), 1);
    m_bluez->clearCalls();
    bluetooth.pair(m_device);
    QVERIFY(bluetooth.busy());
    QCOMPARE(statuses(bluetooth.nearby()), QStringList{u"Pairing…"_s});
}

void TestBluetooth::pairs()
{
    Bluetooth bluetooth;
    QSignalSpy paired(&bluetooth, &Bluetooth::paired);
    QSignalSpy failed(&bluetooth, &Bluetooth::failed);
    START_PAIRING(bluetooth, u"works"_s);
    QTRY_COMPARE(paired.size(), 1);
    QCOMPARE(paired[0], QVariantList{u"Thing"_s});
    QTRY_COMPARE(statuses(bluetooth.devices()), QStringList{u"Connected"_s});
    QCOMPARE(bluetooth.nearby()->rowCount(), 0);
    QCOMPARE(bluetooth.summary(), u"Thing"_s);
    // The search is over before the pairing, and starts again after it.
    QTRY_VERIFY(bluetooth.discovering());
    const QStringList calls = m_bluez->calls();
    QCOMPARE(calls.filter(u"Agent"_s).size(), 2);
    QStringList rest = calls;
    rest.removeIf([](const QString &call) { return call.contains(u"Agent"_s); });
    QCOMPARE(rest, (QStringList{u"StopDiscovery "_s + hci0, u"Pair "_s + m_device,
                                u"Set Trusted true "_s + m_device, u"Connect "_s + m_device,
                                u"StartDiscovery "_s + hci0}));
    QVERIFY(calls.indexOf(u"RegisterAgent /org/bluez"_s) < calls.indexOf(u"Pair "_s + m_device));
    QVERIFY(!m_bluez->hasAgent());
    QVERIFY(!bluetooth.busy());
    QCOMPARE(failed.size(), 0);
}

void TestBluetooth::pairsWhenBluezAsksLeave()
{
    // Tapping the device was the person's leave.
    Bluetooth bluetooth;
    QSignalSpy paired(&bluetooth, &Bluetooth::paired);
    START_PAIRING(bluetooth, u"authorize"_s);
    QTRY_COMPARE(paired.size(), 1);
    QCOMPARE(m_bluez->answer(), u"yes"_s);
}

void TestBluetooth::typeACodeOnTheDevice()
{
    Bluetooth bluetooth;
    QSignalSpy shown(&bluetooth, &Bluetooth::codeShown);
    QSignalSpy over(&bluetooth, &Bluetooth::questionOver);
    QSignalSpy paired(&bluetooth, &Bluetooth::paired);
    START_PAIRING(bluetooth, u"type"_s);
    QTRY_COMPARE(shown.size(), 1);
    QCOMPARE(shown[0], (QVariantList{u"Thing"_s, u"004242"_s, 0}));
    m_bluez->typed(3);
    QTRY_COMPARE(shown.size(), 2);
    QCOMPARE(shown[1], (QVariantList{u"Thing"_s, u"004242"_s, 3}));
    QCOMPARE(over.size(), 0);
    m_bluez->finishPairing();
    QTRY_COMPARE(paired.size(), 1);
    QCOMPARE(over.size(), 1);
}

void TestBluetooth::typeAPinOnTheDevice()
{
    Bluetooth bluetooth;
    QSignalSpy shown(&bluetooth, &Bluetooth::codeShown);
    START_PAIRING(bluetooth, u"type-pin"_s);
    QTRY_COMPARE(shown.size(), 1);
    QCOMPARE(shown[0], (QVariantList{u"Thing"_s, u"9876"_s, 0}));
    m_bluez->finishPairing();
    QTRY_VERIFY(!bluetooth.busy());
}

void TestBluetooth::compareCodes()
{
    Bluetooth bluetooth;
    QSignalSpy compare(&bluetooth, &Bluetooth::codeToCompare);
    QSignalSpy over(&bluetooth, &Bluetooth::questionOver);
    QSignalSpy paired(&bluetooth, &Bluetooth::paired);
    START_PAIRING(bluetooth, u"compare"_s);
    QTRY_COMPARE(compare.size(), 1);
    QCOMPARE(compare[0], (QVariantList{u"Thing"_s, u"004242"_s}));
    // BlueZ waits for the person.
    QTest::qWait(50);
    QCOMPARE(paired.size(), 0);
    QCOMPARE(m_bluez->answer(), QString());
    bluetooth.answerCode();
    QTRY_COMPARE(paired.size(), 1);
    QCOMPARE(m_bluez->answer(), u"yes"_s);
    QCOMPARE(over.size(), 1);
}

void TestBluetooth::codesDiffer()
{
    Bluetooth bluetooth;
    QSignalSpy compare(&bluetooth, &Bluetooth::codeToCompare);
    QSignalSpy failed(&bluetooth, &Bluetooth::failed);
    START_PAIRING(bluetooth, u"compare"_s);
    QTRY_COMPARE(compare.size(), 1);
    bluetooth.cancelPairing();
    QTRY_COMPARE(m_bluez->answer(), u"org.bluez.Error.Rejected"_s);
    QTRY_VERIFY(!bluetooth.busy());
    QCOMPARE(m_bluez->deviceProperty(m_device, u"Paired"_s).toBool(), false);
    QCOMPARE(failed.size(), 0);
}

void TestBluetooth::pinOfTheDevice()
{
    Bluetooth bluetooth;
    QSignalSpy needed(&bluetooth, &Bluetooth::pinNeeded);
    QSignalSpy paired(&bluetooth, &Bluetooth::paired);
    START_PAIRING(bluetooth, u"pin"_s);
    QTRY_COMPARE(needed.size(), 1);
    QCOMPARE(needed[0], (QVariantList{u"Thing"_s, false}));
    QCOMPARE(bluetooth.pinProblem(u"0000"_s, false), QString());
    QVERIFY(!bluetooth.pinProblem(QString(), false).isEmpty());
    bluetooth.answerPin(u"0000"_s);
    QTRY_COMPARE(paired.size(), 1);
    QCOMPARE(m_bluez->answer(), u"0000"_s);
}

void TestBluetooth::numberOnTheDevice()
{
    Bluetooth bluetooth;
    QSignalSpy needed(&bluetooth, &Bluetooth::pinNeeded);
    QSignalSpy paired(&bluetooth, &Bluetooth::paired);
    START_PAIRING(bluetooth, u"number"_s);
    QTRY_COMPARE(needed.size(), 1);
    QCOMPARE(needed[0], (QVariantList{u"Thing"_s, true}));
    bluetooth.answerPin(u"004321"_s);
    QTRY_COMPARE(paired.size(), 1);
    QCOMPARE(m_bluez->answer(), u"4321"_s);
}

void TestBluetooth::bluezGivesUpItsQuestion()
{
    Bluetooth bluetooth;
    QSignalSpy needed(&bluetooth, &Bluetooth::pinNeeded);
    QSignalSpy over(&bluetooth, &Bluetooth::questionOver);
    QSignalSpy failed(&bluetooth, &Bluetooth::failed);
    START_PAIRING(bluetooth, u"pin"_s);
    QTRY_COMPARE(needed.size(), 1);
    m_bluez->cancelQuestion();
    QTRY_COMPARE(over.size(), 1);
    m_bluez->failPairing(u"org.bluez.Error.AuthenticationTimeout"_s, u"Authentication Timeout"_s);
    QTRY_COMPARE(failed.size(), 1);
    QCOMPARE(over.size(), 1);
    // Too late: nothing is asked any more.
    bluetooth.answerPin(u"0000"_s);
    QTest::qWait(50);
    QVERIFY(!bluetooth.busy());
}

void TestBluetooth::cancelPairing()
{
    Bluetooth bluetooth;
    QSignalSpy shown(&bluetooth, &Bluetooth::codeShown);
    QSignalSpy over(&bluetooth, &Bluetooth::questionOver);
    QSignalSpy failed(&bluetooth, &Bluetooth::failed);
    START_PAIRING(bluetooth, u"type"_s);
    QTRY_COMPARE(shown.size(), 1);
    bluetooth.cancelPairing();
    QTRY_VERIFY(m_bluez->calls().contains(u"CancelPairing "_s + m_device));
    QTRY_VERIFY(!bluetooth.busy());
    QCOMPARE(over.size(), 1);
    QCOMPARE(statuses(bluetooth.nearby()), QStringList{u"Not Connected"_s});
    // The person did it, so there is nothing to tell them.
    QCOMPARE(failed.size(), 0);
    QTRY_VERIFY(bluetooth.discovering());
    QTRY_VERIFY(!m_bluez->hasAgent());
}

void TestBluetooth::cancelAtOnce()
{
    // Before BlueZ has been asked to pair it: then it never is.
    Bluetooth bluetooth;
    QSignalSpy failed(&bluetooth, &Bluetooth::failed);
    START_PAIRING(bluetooth, u"works"_s);
    bluetooth.cancelPairing();
    QTRY_VERIFY(!bluetooth.busy());
    QTRY_VERIFY(bluetooth.discovering());
    QVERIFY(!m_bluez->calls().contains(u"Pair "_s + m_device));
    QTRY_VERIFY(!m_bluez->hasAgent());
    QCOMPARE(failed.size(), 0);
}

void TestBluetooth::leavingThePageCancels()
{
    Bluetooth bluetooth;
    QSignalSpy compare(&bluetooth, &Bluetooth::codeToCompare);
    QSignalSpy failed(&bluetooth, &Bluetooth::failed);
    START_PAIRING(bluetooth, u"compare"_s);
    QTRY_COMPARE(compare.size(), 1);
    bluetooth.setActive(false);
    QTRY_VERIFY(!bluetooth.busy());
    QCOMPARE(m_bluez->deviceProperty(m_device, u"Paired"_s).toBool(), false);
    QCOMPARE(failed.size(), 0);
    QTest::qWait(50);
    QVERIFY(!bluetooth.discovering());
}

void TestBluetooth::pairingFails_data()
{
    QTest::addColumn<QString>("error");
    QTest::addColumn<QString>("message");
    QTest::newRow("timed out") << u"org.bluez.Error.AuthenticationTimeout"_s
                               << u"“Thing” did not answer. Make sure it is on, nearby and in pairing mode."_s;
    QTest::newRow("refused") << u"org.bluez.Error.AuthenticationRejected"_s
                             << u"“Thing” turned the pairing down."_s;
    QTest::newRow("cancelled there") << u"org.bluez.Error.AuthenticationCanceled"_s
                                     << u"The pairing was cancelled on “Thing”."_s;
}

void TestBluetooth::pairingFails()
{
    QFETCH(QString, error);
    QFETCH(QString, message);
    Bluetooth bluetooth;
    QSignalSpy failed(&bluetooth, &Bluetooth::failed);
    QSignalSpy paired(&bluetooth, &Bluetooth::paired);
    START_PAIRING(bluetooth, u"hold"_s);
    QTRY_VERIFY(m_bluez->calls().contains(u"Pair "_s + m_device));
    m_bluez->failPairing(error);
    QTRY_COMPARE(failed.size(), 1);
    QCOMPARE(failed[0], (QVariantList{u"Thing"_s, u"pair"_s, message}));
    QVERIFY(!bluetooth.busy());
    QCOMPARE(paired.size(), 0);
    QVERIFY(!m_bluez->calls().contains(u"Connect "_s + m_device));
    QTRY_VERIFY(bluetooth.discovering());
}

void TestBluetooth::onePairingAtATime()
{
    Bluetooth bluetooth;
    START_PAIRING(bluetooth, u"hold"_s);
    const QString other = m_bluez->addDevice(hci0, u"Other"_s);
    QTRY_COMPARE(bluetooth.nearby()->rowCount(), 2);
    bluetooth.pair(other);
    QTRY_VERIFY(m_bluez->calls().contains(u"Pair "_s + m_device));
    QTest::qWait(50);
    QVERIFY(!m_bluez->calls().contains(u"Pair "_s + other));
    QCOMPARE(statuses(bluetooth.nearby()), (QStringList{u"Not Connected"_s, u"Pairing…"_s}));
}

void TestBluetooth::bluezRestartsWhilePairing()
{
    Bluetooth bluetooth;
    QSignalSpy compare(&bluetooth, &Bluetooth::codeToCompare);
    QSignalSpy over(&bluetooth, &Bluetooth::questionOver);
    QSignalSpy failed(&bluetooth, &Bluetooth::failed);
    START_PAIRING(bluetooth, u"compare"_s);
    QTRY_COMPARE(compare.size(), 1);
    m_bluez->stop();
    QTRY_COMPARE(failed.size(), 1);
    QCOMPARE(failed[0].at(0).toString(), u"Thing"_s);
    QCOMPARE(failed[0].at(2).toString(), u"The Bluetooth service is not running."_s);
    QCOMPARE(over.size(), 1);
    QVERIFY(!bluetooth.busy());
    m_bluez->setAdapter(hci0, u"Discovering"_s, false);
    m_bluez->setPairing(u"works"_s);
    QVERIFY(m_bluez->start());
    QTRY_COMPARE(names(bluetooth.nearby()), QStringList{u"Thing"_s});
    QSignalSpy paired(&bluetooth, &Bluetooth::paired);
    bluetooth.pair(m_device);
    QTRY_COMPARE(paired.size(), 1);
    QCOMPARE(failed.size(), 1);
}

void TestBluetooth::onlyBluezMayAsk()
{
    Bluetooth bluetooth;
    QSignalSpy compare(&bluetooth, &Bluetooth::codeToCompare);
    QSignalSpy shown(&bluetooth, &Bluetooth::codeShown);
    START_PAIRING(bluetooth, u"hold"_s);
    const QString other = m_bluez->addDevice(hci0, u"Other"_s);
    QTRY_VERIFY(m_bluez->calls().contains(u"Pair "_s + m_device));
    // BlueZ, about a device that is not being paired here.
    const QVariant otherPath = QVariant::fromValue(QDBusObjectPath(other));
    for (const auto &[method, arguments] : QList<QPair<QString, QVariantList>>{
             {u"RequestConfirmation"_s, {otherPath, 1234u}},
             {u"RequestAuthorization"_s, {otherPath}},
             {u"RequestPinCode"_s, {otherPath}},
             {u"DisplayPasskey"_s, {otherPath, 1234u, QVariant::fromValue(ushort(0))}}}) {
        m_bluez->ask(method, arguments);
        QTRY_COMPARE(m_bluez->answer(), u"org.bluez.Error.Rejected"_s);
    }
    // Another program, about the device that is.
    {
        QDBusConnection stranger = QDBusConnection::connectToBus(qEnvironmentVariable("DBUS_SYSTEM_BUS_ADDRESS"),
                                                                 u"stranger"_s);
        QVERIFY(stranger.isConnected());
        QDBusMessage call = QDBusMessage::createMethodCall(m_bluez->agentService(), m_bluez->agentPath(),
                                                           u"org.bluez.Agent1"_s, u"RequestConfirmation"_s);
        call << QVariant::fromValue(QDBusObjectPath(m_device)) << 1234u;
        QDBusPendingCallWatcher watcher(stranger.asyncCall(call));
        QSignalSpy finished(&watcher, &QDBusPendingCallWatcher::finished);
        QTRY_COMPARE(finished.size(), 1);
        QCOMPARE(watcher.reply().errorName(), u"org.bluez.Error.Rejected"_s);
    }
    QDBusConnection::disconnectFromBus(u"stranger"_s);
    QCOMPARE(compare.size(), 0);
    QCOMPARE(shown.size(), 0);
    QVERIFY(bluetooth.busy());
}

void TestBluetooth::pairedAndNothingToTell_data()
{
    QTest::addColumn<QString>("error");
    QTest::addColumn<QString>("message");
    // A phone, say, has nothing for this computer to connect to.
    QTest::newRow("nothing to connect") << u"org.bluez.Error.Failed"_s << u"br-connection-profile-unavailable"_s;
    QTest::newRow("not available") << u"org.bluez.Error.NotAvailable"_s << u"Operation currently not available"_s;
    // BlueZ is connecting it, as a keyboard does once it is paired.
    QTest::newRow("in progress") << u"org.bluez.Error.InProgress"_s << u"Operation already in progress"_s;
    QTest::newRow("busy") << u"org.bluez.Error.Failed"_s << u"br-connection-busy"_s;
    QTest::newRow("LE in progress") << u"org.bluez.Error.Failed"_s << u"Operation already in progress"_s;
    QTest::newRow("connected") << u"org.bluez.Error.AlreadyConnected"_s << u"Already Connected"_s;
}

void TestBluetooth::pairedAndNothingToTell()
{
    QFETCH(QString, error);
    QFETCH(QString, message);
    Bluetooth bluetooth;
    QSignalSpy paired(&bluetooth, &Bluetooth::paired);
    QSignalSpy failed(&bluetooth, &Bluetooth::failed);
    m_bluez->fail(u"Connect"_s, error, message);
    START_PAIRING(bluetooth, u"works"_s);
    QTRY_COMPARE(paired.size(), 1);
    QTRY_VERIFY(!bluetooth.busy());
    QCOMPARE(statuses(bluetooth.devices()), QStringList{u"Not Connected"_s});
    QTest::qWait(50);
    QCOMPARE(failed.size(), 0);
}

void TestBluetooth::pairedButDoesNotConnect()
{
    Bluetooth bluetooth;
    QSignalSpy failed(&bluetooth, &Bluetooth::failed);
    m_bluez->fail(u"Connect"_s, u"org.bluez.Error.Failed"_s, u"br-connection-refused"_s);
    START_PAIRING(bluetooth, u"works"_s);
    QTRY_COMPARE(failed.size(), 1);
    QCOMPARE(failed[0].at(1).toString(), u"connect"_s);
    QCOMPARE(names(bluetooth.devices()), QStringList{u"Thing"_s});
}

// Some keyboards drop the link once they are paired, and BlueZ's Connect fails
// when it comes just then (seen with a Logi K250).
void TestBluetooth::droppedAfterPairing()
{
    Bluetooth bluetooth;
    QSignalSpy failed(&bluetooth, &Bluetooth::failed);
    m_bluez->fail(u"Connect"_s, u"org.bluez.Error.Failed"_s, u"le-connection-abort-by-local"_s);
    START_PAIRING(bluetooth, u"works"_s);
    QTRY_COMPARE(m_bluez->calls().filter(u"Connect "_s).size(), 1);
    m_bluez->fail(u"Connect"_s, {});
    // It is still connecting, as far as the page is concerned.
    QTest::qWait(100);
    QCOMPARE(statuses(bluetooth.devices()), QStringList{u"Connecting…"_s});
    QTRY_COMPARE(statuses(bluetooth.devices()), QStringList{u"Connected"_s});
    QVERIFY(!bluetooth.busy());
    QCOMPARE(m_bluez->calls().filter(u"Connect "_s).size(), 2);
    QCOMPARE(failed.size(), 0);
}

void TestBluetooth::droppedAndBackByItself()
{
    Bluetooth bluetooth;
    QSignalSpy failed(&bluetooth, &Bluetooth::failed);
    m_bluez->fail(u"Connect"_s, u"org.bluez.Error.Failed"_s, u"le-connection-abort-by-local"_s);
    START_PAIRING(bluetooth, u"works"_s);
    QTRY_COMPARE(m_bluez->calls().filter(u"Connect "_s).size(), 1);
    m_bluez->setDevice(m_device, u"Connected"_s, true);
    QTRY_COMPARE(statuses(bluetooth.devices()), QStringList{u"Connected"_s});
    QVERIFY(!bluetooth.busy());
    QCOMPARE(m_bluez->calls().filter(u"Connect "_s).size(), 1);
    QCOMPARE(failed.size(), 0);
}

void TestBluetooth::droppedForGood()
{
    Bluetooth bluetooth;
    QSignalSpy failed(&bluetooth, &Bluetooth::failed);
    m_bluez->fail(u"Connect"_s, u"org.bluez.Error.Failed"_s, u"le-connection-abort-by-local"_s);
    START_PAIRING(bluetooth, u"works"_s);
    QTRY_COMPARE(failed.size(), 1);
    QCOMPARE(failed[0], (QVariantList{u"Thing"_s, u"connect"_s,
                                      u"“Thing” did not answer. Make sure it is on and nearby."_s}));
    QVERIFY(!bluetooth.busy());
    // Tried again once, not for ever.
    QTest::qWait(2500);
    QCOMPARE(m_bluez->calls().filter(u"Connect "_s).size(), 2);
    QCOMPARE(failed.size(), 1);
}

void TestBluetooth::droppedAndForgotten()
{
    Bluetooth bluetooth;
    QSignalSpy failed(&bluetooth, &Bluetooth::failed);
    m_bluez->fail(u"Connect"_s, u"org.bluez.Error.Failed"_s, u"le-connection-abort-by-local"_s);
    START_PAIRING(bluetooth, u"works"_s);
    QTRY_COMPARE(m_bluez->calls().filter(u"Connect "_s).size(), 1);
    bluetooth.forget(m_device);
    QTRY_COMPARE(bluetooth.devices()->rowCount(), 0);
    QTRY_VERIFY(!bluetooth.busy());
    QCOMPARE(m_bluez->calls().filter(u"Connect "_s).size(), 1);
    QCOMPARE(failed.size(), 0);
}

// Paired devices ------------------------------------------------------------------------

void TestBluetooth::connects()
{
    m_bluez->addAdapter();
    const QString speaker = m_bluez->addDevice(hci0, u"Speaker"_s, paired);
    m_bluez->holdCall(u"Connect"_s);
    Bluetooth bluetooth;
    bluetooth.setActive(true);
    QTRY_VERIFY(bluetooth.discovering());
    m_bluez->clearCalls();
    bluetooth.connectDevice(speaker);
    QCOMPARE(statuses(bluetooth.devices()), QStringList{u"Connecting…"_s});
    QVERIFY(bluetooth.busy());
    // Tapped again while it connects: nothing more.
    bluetooth.connectDevice(speaker);
    QTRY_VERIFY(m_bluez->calls().contains(u"Connect "_s + speaker));
    QTRY_VERIFY(!bluetooth.discovering());
    m_bluez->release();
    QTRY_COMPARE(statuses(bluetooth.devices()), QStringList{u"Connected"_s});
    QVERIFY(!bluetooth.busy());
    QCOMPARE(m_bluez->calls().filter(u"Connect "_s).size(), 1);
    QTRY_VERIFY(bluetooth.discovering());
}

void TestBluetooth::connectFails()
{
    m_bluez->addAdapter();
    const QString speaker = m_bluez->addDevice(hci0, u"Speaker"_s, paired);
    m_bluez->fail(u"Connect"_s, u"org.bluez.Error.Failed"_s, u"br-connection-page-timeout"_s);
    Bluetooth bluetooth;
    QTRY_COMPARE(bluetooth.devices()->rowCount(), 1);
    QSignalSpy failed(&bluetooth, &Bluetooth::failed);
    bluetooth.connectDevice(speaker);
    QTRY_COMPARE(failed.size(), 1);
    QCOMPARE(failed[0], (QVariantList{u"Speaker"_s, u"connect"_s,
                                      u"“Speaker” did not answer. Make sure it is on and nearby."_s}));
    QCOMPARE(statuses(bluetooth.devices()), QStringList{u"Not Connected"_s});
}

// The person tapped a paired device: they are told at once, and may tap again.
void TestBluetooth::connectFailsAtOnce()
{
    m_bluez->addAdapter();
    const QString keyboard = m_bluez->addDevice(hci0, u"Keyboard"_s, paired);
    m_bluez->fail(u"Connect"_s, u"org.bluez.Error.Failed"_s, u"le-connection-abort-by-local"_s);
    Bluetooth bluetooth;
    QTRY_COMPARE(bluetooth.devices()->rowCount(), 1);
    QSignalSpy failed(&bluetooth, &Bluetooth::failed);
    bluetooth.connectDevice(keyboard);
    QTRY_COMPARE_WITH_TIMEOUT(failed.size(), 1, 1000);
    QVERIFY(!bluetooth.busy());
    QCOMPARE(m_bluez->calls().filter(u"Connect "_s).size(), 1);
}

void TestBluetooth::disconnects()
{
    m_bluez->addAdapter();
    const QString speaker = m_bluez->addDevice(hci0, u"Speaker"_s, connected);
    Bluetooth bluetooth;
    QTRY_COMPARE(bluetooth.summary(), u"Speaker"_s);
    bluetooth.disconnectDevice(speaker);
    QCOMPARE(statuses(bluetooth.devices()), QStringList{u"Disconnecting…"_s});
    QTRY_COMPARE(statuses(bluetooth.devices()), QStringList{u"Not Connected"_s});
    QCOMPARE(m_bluez->calls().join(u'\n'), u"Disconnect "_s + speaker);
    QCOMPARE(bluetooth.summary(), u"Not Connected"_s);
}

void TestBluetooth::disconnectFails()
{
    m_bluez->addAdapter();
    const QString speaker = m_bluez->addDevice(hci0, u"Speaker"_s, connected);
    m_bluez->fail(u"Disconnect"_s, u"org.bluez.Error.Failed"_s, u"Failed"_s);
    Bluetooth bluetooth;
    QTRY_COMPARE(bluetooth.devices()->rowCount(), 1);
    QSignalSpy failed(&bluetooth, &Bluetooth::failed);
    bluetooth.disconnectDevice(speaker);
    QTRY_COMPARE(failed.size(), 1);
    QCOMPARE(failed[0], (QVariantList{u"Speaker"_s, u"disconnect"_s, u"“Speaker” could not be disconnected."_s}));
    QCOMPARE(statuses(bluetooth.devices()), QStringList{u"Connected"_s});
}

void TestBluetooth::forgets()
{
    // A device is forgotten by the adapter it is paired with.
    m_bluez->addAdapter();
    const QString second = m_bluez->addAdapter(u"hci1"_s);
    const QString speaker = m_bluez->addDevice(second, u"Speaker"_s, connected);
    Bluetooth bluetooth;
    QTRY_COMPARE(bluetooth.devices()->rowCount(), 1);
    bluetooth.forget(speaker);
    QTRY_COMPARE(bluetooth.devices()->rowCount(), 0);
    QCOMPARE(m_bluez->calls(), QStringList{u"RemoveDevice "_s + speaker + u' ' + second});
    QVERIFY(!m_bluez->hasDevice(speaker));
}

void TestBluetooth::forgetFails()
{
    m_bluez->addAdapter();
    const QString speaker = m_bluez->addDevice(hci0, u"Speaker"_s, paired);
    m_bluez->fail(u"RemoveDevice"_s, u"org.bluez.Error.Failed"_s, u"Failed"_s);
    Bluetooth bluetooth;
    QTRY_COMPARE(bluetooth.devices()->rowCount(), 1);
    QSignalSpy failed(&bluetooth, &Bluetooth::failed);
    bluetooth.forget(speaker);
    QTRY_COMPARE(failed.size(), 1);
    QCOMPARE(failed[0], (QVariantList{u"Speaker"_s, u"forget"_s, u"“Speaker” could not be forgotten."_s}));
    QCOMPARE(bluetooth.devices()->rowCount(), 1);
}

void TestBluetooth::deviceDetails()
{
    m_bluez->addAdapter();
    const QString keyboard = m_bluez->addDevice(hci0, u"Keyboard"_s, connected);
    m_bluez->setBattery(keyboard, 80);
    Bluetooth bluetooth;
    QTRY_COMPARE(bluetooth.devices()->rowCount(), 1);
    QCOMPARE(bluetooth.device(keyboard),
             (QVariantMap{{u"path"_s, keyboard},
                          {u"name"_s, u"Keyboard"_s},
                          {u"status"_s, u"Connected · 80%"_s},
                          {u"paired"_s, true},
                          {u"connected"_s, true},
                          {u"battery"_s, 80},
                          {u"busy"_s, false}}));
    m_bluez->removeDevice(keyboard);
    QTRY_COMPARE(bluetooth.device(keyboard), QVariantMap());
}

QTEST_GUILESS_MAIN(TestBluetooth)
#include "tst_bluetooth.moc"
