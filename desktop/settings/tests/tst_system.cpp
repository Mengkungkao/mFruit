// mfruitos-system's settings for the pages (SystemSettings) against a
// stand-in on a private bus: what waits for a restart, restarting, what the
// firmware says about power and heat, clearing the downloaded packages, the
// passcode, and who is logged in. Changing a setting is tested with the Wi-Fi country
// (tst_wifi) and the clock (tst_datetime).
#include "displaysettings.h"
#include "mockbus.h"
#include "mockscreens.h"
#include "passcodesettings.h"
#include "systemsettings.h"

#include <QSignalSpy>
#include <QTest>

#include <pwd.h>
#include <unistd.h>

using namespace Qt::StringLiterals;

class TestSystem : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void initTestCase()
    {
        MockScreens::isolate();
        if (!MockBus::available())
            QSKIP("needs dbus-daemon and python3-dbusmock");
        m_mock = new MockBus;
        QVERIFY2(m_mock->start(), qPrintable(m_mock->why()));
    }

    void cleanupTestCase()
    {
        delete m_mock;
    }

    void init()
    {
        m_mock->configureSystem({{u"i2c"_s, false}, {u"ssh"_s, false}, {u"serial"_s, u"off"_s}});
    }

    void waitsForARestart()
    {
        SystemSettings system;
        QTRY_VERIFY(system.available());
        QCOMPARE(system.restartNeeded(), QStringList());
        QSignalSpy done(&system, &SystemSettings::done);
        system.set(u"i2c"_s, true);
        QTRY_COMPARE(done.count(), 1);
        QCOMPARE(done[0], QVariantList({u"i2c"_s, true}));
        QTRY_COMPARE(system.restartNeeded(), QStringList{u"i2c"_s});

        // One that does not, one more that does, and one changed back.
        system.set(u"ssh"_s, true);
        QTRY_COMPARE(done.count(), 2);
        QCOMPARE(done[1], QVariantList({u"ssh"_s, false}));
        system.set(u"serial"_s, u"console"_s);
        QTRY_COMPARE(system.restartNeeded(), QStringList({u"i2c"_s, u"serial"_s}));
        system.set(u"i2c"_s, false);
        QTRY_COMPARE(system.restartNeeded(), QStringList{u"serial"_s});

        // Changed before this one looked, as on another page.
        SystemSettings later;
        QTRY_COMPARE(later.restartNeeded(), QStringList{u"serial"_s});
    }

    void restarts()
    {
        SystemSettings system;
        QTRY_VERIFY(system.available());
        QSignalSpy failed(&system, &SystemSettings::failed);
        system.restart();
        QCOMPARE(system.busy(), QStringList{u"restart"_s});
        QTRY_COMPARE(m_mock->systemCalls(u"Reboot"_s).size(), 1);
        // It goes on until the session ends.
        QTest::qWait(100);
        QCOMPARE(system.busy(), QStringList{u"restart"_s});
        QCOMPARE(failed.count(), 0);
    }

    void restartRefused()
    {
        m_mock->refuseRestart();
        SystemSettings system;
        QTRY_VERIFY(system.available());
        QSignalSpy failed(&system, &SystemSettings::failed);
        system.restart();
        QTRY_COMPARE(failed.count(), 1);
        QCOMPARE(failed[0], QVariantList({u"restart"_s, u"Operation inhibited by \"Backup\""_s, false}));
        QCOMPARE(system.busy(), QStringList());
    }

    void powerAndHeat()
    {
        SystemSettings system;
        QCOMPARE(system.throttled(), -1);
        QSignalSpy changed(&system, &SystemSettings::throttledChanged);
        system.readThrottled();
        QTRY_COMPARE(system.throttled(), 0);
        m_mock->setThrottled(0x50005);
        // Asked twice at once, it is one question.
        const qsizetype asked = m_mock->systemCalls(u"GetThrottled"_s).size();
        system.readThrottled();
        system.readThrottled();
        QTRY_COMPARE(system.throttled(), 0x50005);
        QCOMPARE(m_mock->systemCalls(u"GetThrottled"_s).size(), asked + 1);
        // Not a Raspberry Pi.
        m_mock->setThrottled(-1);
        system.readThrottled();
        QTRY_COMPARE(system.throttled(), -1);
        QCOMPARE(changed.count(), 3);
    }

    void clearsTheDownloadedPackages()
    {
        SystemSettings system;
        QSignalSpy done(&system, &SystemSettings::done);
        QSignalSpy failed(&system, &SystemSettings::failed);
        const qsizetype asked = m_mock->systemCalls(u"ClearPackages"_s).size();
        system.clearPackages();
        QCOMPARE(system.busy(), QStringList{u"packages"_s});
        // Once is enough, however often it is asked for.
        system.clearPackages();
        QTRY_COMPARE(done.count(), 1);
        QCOMPARE(done[0], QVariantList({u"packages"_s, false}));
        QCOMPARE(system.busy(), QStringList());
        QCOMPARE(m_mock->systemCalls(u"ClearPackages"_s).size(), asked + 1);
        QCOMPARE(failed.count(), 0);
    }

    void passcode()
    {
        m_mock->setPasscode(QString());
        PasscodeSettings passcode;
        QVERIFY(!passcode.on());
        QSignalSpy done(&passcode, &PasscodeSettings::done);
        QSignalSpy denied(&passcode, &PasscodeSettings::denied);
        QSignalSpy failed(&passcode, &PasscodeSettings::failed);
        passcode.set(u"123456"_s, u"pear"_s);
        QVERIFY(passcode.busy());
        // One at a time.
        passcode.set(u"123456"_s, u"apple"_s);
        QTRY_COMPARE(denied.count(), 1);
        QVERIFY(!passcode.busy() && !passcode.on());
        QCOMPARE(m_mock->systemCalls(u"Set"_s).size(), 1);

        passcode.set(u"123456"_s, u"apple"_s);
        QTRY_COMPARE(done.count(), 1);
        QVERIFY(passcode.on() && passcode.opensSaved());
        QCOMPARE(m_mock->passcode(), u"123456"_s);
        // Another look at it, as when the page opens.
        QVERIFY(PasscodeSettings().on());
        // One from before it opened the saved passwords.
        m_mock->setPasscodeOpensSaved(false);
        passcode.refresh();
        QVERIFY(passcode.on() && !passcode.opensSaved());

        passcode.remove(u"pear"_s);
        QTRY_COMPARE(denied.count(), 2);
        QVERIFY(passcode.on());
        passcode.remove(u"apple"_s);
        QTRY_COMPARE(done.count(), 2);
        QVERIFY(!passcode.on());
        QCOMPARE(m_mock->passcode(), QString());
        QCOMPARE(failed.count(), 0);
    }

    // What opens the Lock Screen page.
    void whoItIs()
    {
        m_mock->setPasscode(u"123456"_s);
        PasscodeSettings passcode;
        QVERIFY(passcode.on() && passcode.usable());
        QSignalSpy confirmed(&passcode, &PasscodeSettings::confirmed);
        QSignalSpy rejected(&passcode, &PasscodeSettings::rejected);
        QSignalSpy failed(&passcode, &PasscodeSettings::failed);
        passcode.check(u"000000"_s);
        QTRY_COMPARE(rejected.count(), 1);
        QCOMPARE(confirmed.count(), 0);
        QVERIFY(passcode.usable());
        passcode.check(u"123456"_s);
        QTRY_COMPARE(confirmed.count(), 1);
        // Wrong too often: not even the right one.
        m_mock->setPasscodeSpent(true);
        passcode.check(u"123456"_s);
        QTRY_COMPARE(rejected.count(), 2);
        QVERIFY(passcode.on() && !passcode.usable());
        passcode.confirm();
        QTRY_COMPARE(confirmed.count(), 2);
        QCOMPARE(failed.count(), 0);
        // The prompt is put away, then the password is wrong.
        m_mock->cancelPrompts();
        passcode.confirm();
        QTRY_VERIFY(!passcode.busy());
        QCOMPARE(failed.count(), 0);
        m_mock->configureSystem({}, true);
        passcode.confirm();
        QTRY_COMPARE(failed.count(), 1);
        // Without the service nobody gets in either.
        m_mock->removeSystem();
        passcode.confirm();
        QTRY_COMPARE(failed.count(), 2);
        passcode.check(u"123456"_s);
        QTRY_COMPARE(failed.count(), 3);
        QCOMPARE(confirmed.count(), 2);
        m_mock->setPasscodeSpent(false);
        m_mock->setPasscode(QString());
    }

    // Not a word about the password where there is nobody to check it.
    void passcodeWithoutTheService()
    {
        m_mock->setPasscode(QString());
        PasscodeSettings passcode;
        QSignalSpy done(&passcode, &PasscodeSettings::done);
        QSignalSpy denied(&passcode, &PasscodeSettings::denied);
        QSignalSpy failed(&passcode, &PasscodeSettings::failed);
        m_mock->removeSystem();
        passcode.set(u"123456"_s, u"apple"_s);
        QTRY_COMPARE(failed.count(), 1);
        QVERIFY2(failed[0][0].toString().contains(u"is not installed"_s), qPrintable(failed[0][0].toString()));
        QCOMPARE(done.count() + denied.count(), 0);
    }

    void clearingRefused_data()
    {
        QTest::addColumn<QString>("details");
        QTest::addColumn<QString>("message");
        QTest::newRow("installing") << u"E: Could not get lock /var/cache/apt/archives/lock. It is held by process 412 "
                                       "(apt-get)\nE: Unable to lock directory /var/cache/apt/archives/"_s
                                    << u"Something is being installed or updated. Try again when it is done."_s;
        QTest::newRow("another reason") << u"E: Read-only file system"_s << u"E: Read-only file system"_s;
    }

    void clearingRefused()
    {
        QFETCH(QString, details);
        QFETCH(QString, message);
        m_mock->failClearing(details);
        SystemSettings system;
        QSignalSpy failed(&system, &SystemSettings::failed);
        system.clearPackages();
        QTRY_COMPARE(failed.count(), 1);
        QCOMPARE(failed[0], QVariantList({u"packages"_s, message, false}));
        QCOMPARE(system.busy(), QStringList());
    }

    void clearingNeedsAPassword()
    {
        SystemSettings system;
        QSignalSpy done(&system, &SystemSettings::done);
        QSignalSpy failed(&system, &SystemSettings::failed);
        // Put away: nothing to say.
        m_mock->cancelPrompts();
        system.clearPackages();
        QTRY_COMPARE(system.busy(), QStringList());
        QCOMPARE(failed.count(), 0);
        QCOMPARE(done.count(), 0);
        // Wrong.
        m_mock->configureSystem({}, true);
        system.clearPackages();
        QTRY_COMPARE(failed.count(), 1);
        QCOMPARE(failed[0], QVariantList({u"packages"_s, u"Only an administrator can change this."_s, true}));
    }

    // How a built-in panel is turned goes for the login screen too, and for
    // nothing else on the Display page.
    void theLoginScreenIsTurnedAlong()
    {
        m_mock->configureSystem({{u"panelRotation"_s, u"0"_s}});
        MockScreens screens;
        QVERIFY2(screens.start(), qPrintable(screens.why()));
        screens.reset();
        screens.plug(u"DSI-1"_s, QString(), {u"800x1280@60000!"_s});
        screens.plug(u"HDMI-A-1"_s, u"Dell Inc.|DELL U2415|7MT0"_s, {u"1920x1080@60000!"_s});
        DisplaySettings display;
        QSignalSpy failed(&display, &DisplaySettings::failed);
        QTRY_COMPARE(display.screens()->rowCount(), 2);
        const auto turn = [&](const QString &screen, const QString &turns) {
            QTRY_VERIFY(display.property("ready").toBool() || !display.asking());
            display.choose(screen, u"rotation"_s, turns);
            QTRY_VERIFY(display.asking());
            display.keep();
        };
        turn(u"HDMI-A-1"_s, u"2"_s);
        QTRY_COMPARE(m_mock->systemCalls(u"Get"_s).size(), 1);
        QTest::qWait(100);
        QCOMPARE(m_mock->systemCalls(u"Set"_s).size(), 0);
        turn(u"DSI-1"_s, u"3"_s);
        QTRY_COMPARE(m_mock->systemCalls(u"Set"_s).size(), 1);
        SystemSettings system;
        QTRY_COMPARE(system.values().value(u"panelRotation"_s).toString(), u"270"_s);
        QCOMPARE(failed.count(), 0);
        // Not allowed: the screen stays as it was set, and the person is told.
        m_mock->configureSystem({{u"panelRotation"_s, u"270"_s}}, true);
        turn(u"DSI-1"_s, u"1"_s);
        QTRY_COMPARE(failed.count(), 1);
        QVERIFY(screens.state(u"DSI-1"_s).endsWith(u"transform 1"_s));
        // A prompt put away says nothing more.
        m_mock->configureSystem({{u"panelRotation"_s, u"270"_s}});
        m_mock->cancelPrompts();
        turn(u"DSI-1"_s, u"0"_s);
        QTRY_COMPARE(m_mock->systemCalls(u"Set"_s).size(), 1);
        QTest::qWait(100);
        QCOMPARE(failed.count(), 1);
        QCOMPARE(screens.mistakes(), QString());
    }

    void whoIsLoggedIn()
    {
        const passwd *entry = getpwuid(getuid());
        QVERIFY(entry);
        SystemSettings system;
        QCOMPARE(system.userName(), QString::fromLocal8Bit(entry->pw_name));
    }

private:
    MockBus *m_mock = nullptr;
};

QTEST_GUILESS_MAIN(TestSystem)
#include "tst_system.moc"
