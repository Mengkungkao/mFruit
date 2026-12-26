// mfruitos-system's settings for the pages (SystemSettings) against a
// stand-in on a private bus: what waits for a restart, restarting, what the
// firmware says about power and heat, and who is logged in. Changing a setting is tested with the Wi-Fi country
// (tst_wifi) and the clock (tst_datetime).
#include "mockbus.h"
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
