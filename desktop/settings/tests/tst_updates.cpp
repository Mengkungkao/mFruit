// Finding and installing updates (SoftwareUpdates) against a stand-in for
// PackageKit on a private bus: what there is, what installing it does, the
// steps of an installation, one that is running already, what goes wrong,
// and when a restart is needed.
#include "mockbus.h"
#include "mockpackagekit.h"
#include "packagekit.h"
#include "softwareupdates.h"

#include <QSignalSpy>
#include <QTest>

using namespace Qt::StringLiterals;

namespace {
// What apt says while another program has its lock.
const QString lockHeld = u"E: Could not get lock /var/lib/dpkg/lock-frontend. It is held by process 9 (apt)\nE: Unable "
                         "to acquire the dpkg frontend lock (/var/lib/dpkg/lock-frontend), is another process using "
                         "it?\n"_s;
} // namespace

class TestUpdates : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void initTestCase()
    {
        MockPackageKit::isolate();
        if (!MockBus::available())
            QSKIP("needs dbus-daemon and python3-dbusmock");
        m_bus = new MockBus;
        QVERIFY2(m_bus->start(), qPrintable(m_bus->why()));
        m_kit = new MockPackageKit;
        QVERIFY(m_kit->start());
        PackageKitTransaction::retryMs = 40;
        PackageKitTransaction::queuedMs = 60;
    }

    void cleanupTestCase()
    {
        delete m_kit;
        delete m_bus;
    }

    void init()
    {
        m_kit->reset();
    }

    void asksNothingUntilItsPageIsOpen()
    {
        m_kit->setFiles(false, 12);
        SoftwareUpdates updates;
        QTest::qWait(100);
        QCOMPARE(updates.state(), SoftwareUpdates::Unknown);
        QCOMPARE(m_kit->calls(), QStringList());
        // What the daily check found.
        QCOMPARE(updates.summary(), u"12 Updates"_s);
    }

    void upToDate()
    {
        SoftwareUpdates updates;
        QCOMPARE(updates.summary(), QString());
        updates.setActive(true);
        QCOMPARE(updates.state(), SoftwareUpdates::Checking);
        QTRY_COMPARE(updates.state(), SoftwareUpdates::UpToDate);
        QCOMPARE(m_kit->calls(), QStringList({u"RefreshCache"_s, u"GetUpdates"_s}));
        QVERIFY(updates.changes().isEmpty());
        QVERIFY(updates.problem().isEmpty());
        QVERIFY(!updates.restartNeeded());
        // Opened again soon after, it does not look again.
        updates.setActive(false);
        updates.setActive(true);
        QTest::qWait(50);
        QCOMPARE(m_kit->calls().size(), 2);
        // Unless asked.
        updates.check();
        QTRY_COMPARE(m_kit->calls().size(), 4);
    }

    void findsWhatInstallingDoes()
    {
        m_kit->addUpdate(u"chromium"_s, u"1:143.0-1"_s, u"web browser"_s, 8);
        m_kit->addUpdate(u"mfruitos-shell"_s, u"0.20"_s, u"The desktop of mFruit OS"_s);
        m_kit->addUpdate(u"held"_s, u"2"_s, u"waits"_s, 9);
        m_kit->addConsequence(u"install"_s, u"libnew1"_s, u"1.0"_s);
        m_kit->addConsequence(u"remove"_s, u"oldthing"_s, u"0.9"_s);
        m_kit->setDownloadSize(84'400'000);
        SoftwareUpdates updates;
        QSignalSpy changed(&updates, &SoftwareUpdates::changesChanged);
        updates.setActive(true);
        QTRY_COMPARE(updates.state(), SoftwareUpdates::Available);
        QCOMPARE(m_kit->calls().constLast(), u"simulate chromium mfruitos-shell"_s);
        QCOMPARE(m_kit->hints().contains(u"interactive=false"_s), true);
        const QVariantList changes = updates.changes();
        QCOMPARE(changes.size(), 3);
        QCOMPARE(changes[0].toMap(), QVariantMap({{u"name"_s, u"mfruitos-shell"_s},
                                                  {u"version"_s, u"0.20"_s},
                                                  {u"summary"_s, u"The desktop of mFruit OS"_s}}));
        QCOMPARE(changes[1].toMap().value(u"name"_s), u"chromium"_s);
        QCOMPARE(changes[1].toMap().value(u"version"_s), u"143.0-1"_s);
        QCOMPARE(changes[2].toMap().value(u"name"_s), u"libnew1"_s);
        QCOMPARE(updates.removals(), QStringList{u"oldthing"_s});
        QCOMPARE(updates.heldBack(), 1);
        QCOMPARE(updates.downloadSize(), u"84 MB"_s);
        QCOMPARE(updates.summary(), u"3 Updates"_s);
        QCOMPARE(changed.count(), 1);
    }

    void installs()
    {
        m_kit->addUpdate(u"chromium"_s, u"143"_s, u"web browser"_s);
        m_kit->addUpdate(u"thonny"_s, u"5"_s, u"Python editor"_s);
        SoftwareUpdates updates;
        updates.setActive(true);
        QTRY_COMPARE(updates.state(), SoftwareUpdates::Available);
        m_kit->hold(u"UpdatePackages"_s);
        updates.install();
        QCOMPARE(updates.state(), SoftwareUpdates::Preparing);
        QVERIFY(updates.installing());
        QCOMPARE(updates.progress(), -1.0);
        QTRY_VERIFY(m_kit->holding());
        // Only packages signed by someone the computer trusts.
        QCOMPARE(m_kit->flags(), 2.0);
        QCOMPARE(updates.summary(), u"Installing\u2026"_s);

        m_kit->step(30, 101, true);
        QTRY_COMPARE(updates.state(), SoftwareUpdates::Waiting);
        // It tries again, and loads apt's cache for that: it still waits.
        QSignalSpy states(&updates, &SoftwareUpdates::stateChanged);
        m_kit->step(27, 101, true);
        m_kit->step(30, 101, true);
        m_kit->step(8, 45, true, u"chromium"_s);
        QTRY_COMPARE(updates.state(), SoftwareUpdates::Downloading);
        QCOMPARE(states.count(), 1);
        QCOMPARE(updates.progress(), 0.45);
        QVERIFY(updates.canCancel());
        QTRY_COMPARE(updates.current(), u"chromium"_s);
        m_kit->step(9, 10, false, u"thonny"_s);
        QTRY_COMPARE(updates.state(), SoftwareUpdates::Installing);
        QCOMPARE(updates.progress(), 0.10);
        QVERIFY(!updates.canCancel());
        // What it says between two steps does not go back.
        m_kit->step(3, 12, false);
        QTRY_COMPARE(updates.progress(), 0.12);
        QCOMPARE(updates.state(), SoftwareUpdates::Installing);
        // Neither looks again nor starts twice.
        updates.check();
        updates.install();
        const qsizetype before = m_kit->calls().size();
        m_kit->finish();
        QTRY_COMPARE(updates.state(), SoftwareUpdates::UpToDate);
        QCOMPARE(m_kit->calls().size(), before + 1); // what is left
        QCOMPARE(updates.installed(), 2);
        QVERIFY(updates.problem().isEmpty());
        // Neither needs a restart.
        QVERIFY(!updates.restartNeeded());
    }

    void restartForWhatItInstalled()
    {
        m_kit->addUpdate(u"linux-image-rpi-v8"_s, u"6.18.70"_s, u"the kernel"_s);
        {
            SoftwareUpdates updates;
            updates.setActive(true);
            QTRY_COMPARE(updates.state(), SoftwareUpdates::Available);
            QSignalSpy needed(&updates, &SoftwareUpdates::restartNeededChanged);
            updates.install();
            QTRY_COMPARE(updates.state(), SoftwareUpdates::UpToDate);
            QVERIFY(updates.restartNeeded());
            QCOMPARE(needed.count(), 1);
            QCOMPARE(updates.summary(), u"Restart Needed"_s);
        }
        // Opened again before the restart.
        SoftwareUpdates later;
        QVERIFY(later.restartNeeded());
    }

    void restartAfterAQuickInstallation()
    {
        // PackageKit does not always say that it installs: apt was done first.
        m_kit->addUpdate(u"linux-image-rpi-v8"_s, u"6.18.70"_s, {});
        SoftwareUpdates updates;
        updates.setActive(true);
        QTRY_COMPARE(updates.state(), SoftwareUpdates::Available);
        m_kit->hold(u"UpdatePackages"_s);
        updates.install();
        QTRY_VERIFY(m_kit->holding());
        m_kit->step(8, 0, true, u"linux-image-rpi-v8"_s);
        QTRY_COMPARE(updates.state(), SoftwareUpdates::Downloading);
        m_kit->finish();
        QTRY_COMPARE(updates.state(), SoftwareUpdates::UpToDate);
        QCOMPARE(updates.installed(), 1);
        QVERIFY(updates.restartNeeded());
    }

    void restartWhenPackageKitSaysSo()
    {
        m_kit->addUpdate(u"something"_s, u"2"_s, {});
        SoftwareUpdates updates;
        updates.setActive(true);
        QTRY_COMPARE(updates.state(), SoftwareUpdates::Available);
        m_kit->hold(u"UpdatePackages"_s);
        updates.install();
        QTRY_VERIFY(m_kit->holding());
        m_kit->requireRestart();
        m_kit->finish();
        QTRY_COMPARE(updates.state(), SoftwareUpdates::UpToDate);
        QVERIFY(updates.restartNeeded());
    }

    void restartWhenTheSystemSaysSo()
    {
        m_kit->setFiles(true, -1);
        SoftwareUpdates updates;
        QVERIFY(updates.restartNeeded());
    }

    void cancelsTheDownload()
    {
        m_kit->addUpdate(u"linux-image-rpi-v8"_s, u"6.18.70"_s, {});
        SoftwareUpdates updates;
        updates.setActive(true);
        QTRY_COMPARE(updates.state(), SoftwareUpdates::Available);
        m_kit->hold(u"UpdatePackages"_s);
        updates.install();
        QTRY_VERIFY(m_kit->holding());
        m_kit->step(8, 20, true, u"linux-image-rpi-v8"_s);
        QTRY_VERIFY(updates.canCancel());
        updates.cancel();
        // Back to what there is to install; nothing went wrong, and nothing
        // was installed that needs a restart.
        QTRY_COMPARE(updates.state(), SoftwareUpdates::Available);
        QVERIFY(m_kit->calls().contains(u"Cancel"_s));
        QCOMPARE(updates.changes().size(), 1);
        QVERIFY(updates.problem().isEmpty());
        QVERIFY(!updates.restartNeeded());
        QCOMPARE(updates.installed(), 0);
    }

    void installationFails()
    {
        m_kit->addUpdate(u"labwc"_s, u"0.10"_s, {});
        SoftwareUpdates updates;
        updates.setActive(true);
        QTRY_COMPARE(updates.state(), SoftwareUpdates::Available);
        m_kit->hold(u"UpdatePackages"_s);
        updates.install();
        QTRY_VERIFY(m_kit->holding());
        m_kit->step(9, 50, false, u"labwc"_s);
        QTRY_COMPARE(updates.state(), SoftwareUpdates::Installing);
        m_kit->finish(16, u"E: Sub-process /usr/bin/dpkg returned an error code (1)"_s);
        // It says why, over what is still to install.
        QTRY_COMPARE(updates.state(), SoftwareUpdates::Available);
        QCOMPARE(updates.problem(), u"Sub-process /usr/bin/dpkg returned an error code (1)"_s);
        QCOMPARE(updates.installed(), 0);
        // labwc may be the new one already.
        QVERIFY(updates.restartNeeded());
        // Trying again forgets it.
        updates.install();
        QVERIFY(updates.problem().isEmpty());
        QTRY_COMPARE(updates.state(), SoftwareUpdates::UpToDate);
    }

    // mFruit Store installs some of them itself: what is left is looked at
    // again, without getting the lists.
    void looksAgainOnceOneIsInstalled()
    {
        m_kit->addUpdate(u"chromium"_s, u"1:143"_s, {});
        m_kit->addUpdate(u"thonny"_s, u"5"_s, {});
        SoftwareUpdates updates;
        updates.setActive(true);
        QTRY_COMPARE(updates.state(), SoftwareUpdates::Available);
        m_kit->reset();
        m_kit->addUpdate(u"thonny"_s, u"5"_s, {});
        // Something else was.
        updates.setInstalled({{u"chromium"_s, u"1:142"_s}, {u"thonny"_s, u"4"_s}, {u"vlc"_s, u"3"_s}});
        QVERIFY(!updates.busy());
        QCOMPARE(m_kit->calls(), QStringList());
        updates.setInstalled({{u"chromium"_s, u"1:143"_s}, {u"thonny"_s, u"4"_s}});
        // Not to be installed as it is.
        QVERIFY(updates.busy());
        QTRY_COMPARE(updates.state(), SoftwareUpdates::Available);
        QCOMPARE(updates.changes().size(), 1);
        QCOMPARE(m_kit->calls(), QStringList({u"GetUpdates"_s, u"simulate thonny"_s}));
    }

    // With its page closed it does so when that is opened; and one that was
    // removed has no update either.
    void looksAgainWhenItIsOpened()
    {
        m_kit->addUpdate(u"chromium"_s, u"143"_s, {});
        SoftwareUpdates updates;
        updates.setActive(true);
        QTRY_COMPARE(updates.state(), SoftwareUpdates::Available);
        updates.setActive(false);
        m_kit->reset();
        updates.setInstalled({{u"vlc"_s, u"3"_s}});
        QTest::qWait(50);
        QCOMPARE(m_kit->calls(), QStringList());
        updates.setActive(true);
        QTRY_COMPARE(updates.state(), SoftwareUpdates::UpToDate);
        QCOMPARE(m_kit->calls(), QStringList{u"GetUpdates"_s});
    }

    // One that was installed while it was looking.
    void looksAgainAfterAChangeMeanwhile()
    {
        m_kit->addUpdate(u"chromium"_s, u"143"_s, {});
        SoftwareUpdates updates;
        updates.setActive(true);
        m_kit->hold(u"simulate"_s);
        QTRY_VERIFY(m_kit->holding());
        updates.setInstalled({{u"chromium"_s, u"143"_s}});
        m_kit->finish();
        QTRY_COMPARE(m_kit->calls().count(u"GetUpdates"_s), 2);
        QTRY_COMPARE(updates.state(), SoftwareUpdates::Available);
        QTest::qWait(100);
        QCOMPARE(m_kit->calls().count(u"GetUpdates"_s), 2);
    }

    // One that is installed already is still listed, as for another
    // architecture: it looks once, not for ever.
    void looksOnceForOneThatStays()
    {
        m_kit->addUpdate(u"libc6"_s, u"2.41"_s, {});
        SoftwareUpdates updates;
        updates.setActive(true);
        QTRY_COMPARE(updates.state(), SoftwareUpdates::Available);
        m_kit->clearCalls();
        updates.setInstalled({{u"libc6"_s, u"2.41"_s}});
        QTRY_COMPARE(updates.state(), SoftwareUpdates::Available);
        QTest::qWait(100);
        QCOMPARE(m_kit->calls().count(u"GetUpdates"_s), 1);
    }

    void offline()
    {
        m_kit->fail(u"RefreshCache"_s, 2, u"Cannot refresh cache whilst offline"_s);
        SoftwareUpdates updates;
        updates.setActive(true);
        // Not "up to date": it could not ask.
        QTRY_VERIFY(!updates.problem().isEmpty());
        QTRY_COMPARE(updates.state(), SoftwareUpdates::Unknown);
        QVERIFY(updates.problem().contains(u"not connected"_s));
        QCOMPARE(m_kit->calls(), QStringList({u"RefreshCache"_s, u"GetUpdates"_s}));

        // Still offline, with updates found before: they are shown, and why
        // there may be more.
        m_kit->addUpdate(u"chromium"_s, u"143"_s, {});
        updates.check();
        QTRY_COMPARE(updates.state(), SoftwareUpdates::Available);
        QVERIFY(updates.problem().contains(u"not connected"_s));

        m_kit->fail(u"RefreshCache"_s, 0);
        updates.check();
        QTRY_COMPARE(updates.state(), SoftwareUpdates::Available);
        QVERIFY(updates.problem().isEmpty());
    }

    void updatesThatDoNotFit()
    {
        m_kit->addUpdate(u"chromium"_s, u"143"_s, u"web browser"_s);
        m_kit->fail(u"simulate"_s, 13, u"The following packages have unmet dependencies:"_s);
        SoftwareUpdates updates;
        updates.setActive(true);
        QTRY_COMPARE(updates.state(), SoftwareUpdates::Available);
        QVERIFY(updates.problem().contains(u"do not fit"_s));
        QCOMPARE(updates.changes().size(), 1);
    }

    // apt runs in a terminal: PackageKit gives up after ten seconds, and is
    // asked again until it gets the lock.
    void waitsForTheLock()
    {
        m_kit->addUpdate(u"chromium"_s, u"143"_s, u"web browser"_s);
        SoftwareUpdates updates;
        updates.setActive(true);
        QTRY_COMPARE(updates.state(), SoftwareUpdates::Available);
        m_kit->clearCalls();
        m_kit->fail(u"UpdatePackages"_s, 26, lockHeld);
        QStringList problems;
        connect(&updates, &SoftwareUpdates::problemChanged, this, [&] { problems << updates.problem(); });
        updates.install();
        QTRY_COMPARE(updates.state(), SoftwareUpdates::Waiting);
        QVERIFY(updates.canCancel());
        // It keeps saying so, from one attempt to the next.
        QSignalSpy states(&updates, &SoftwareUpdates::stateChanged);
        QTRY_VERIFY(m_kit->calls().count(u"UpdatePackages chromium"_s) >= 3);
        QCOMPARE(states.count(), 0);
        QCOMPARE(updates.state(), SoftwareUpdates::Waiting);
        m_kit->fail(u"UpdatePackages"_s, 0);
        QTRY_COMPARE(updates.state(), SoftwareUpdates::UpToDate);
        QCOMPARE(updates.installed(), 1);
        QCOMPARE(problems, QStringList());
    }

    void waitsForTheListsToo()
    {
        // The daily "apt-get update" has the lock of the lists.
        m_kit->fail(u"RefreshCache"_s, 64,
                    u"E: Could not get lock /var/lib/apt/lists/lock. It is held by process 9 "
                    "(apt-get)\nE: Unable to lock directory /var/lib/apt/lists/\n"_s);
        SoftwareUpdates updates;
        updates.setActive(true);
        QTRY_VERIFY(m_kit->calls().count(u"RefreshCache"_s) >= 2);
        QCOMPARE(updates.state(), SoftwareUpdates::Checking);
        m_kit->fail(u"RefreshCache"_s, 0);
        QTRY_COMPARE(updates.state(), SoftwareUpdates::UpToDate);
        QVERIFY(updates.problem().isEmpty());
    }

    // Between two attempts there is nothing at PackageKit to cancel.
    void cancelledWhileItWaits()
    {
        m_kit->addUpdate(u"chromium"_s, u"143"_s, u"web browser"_s);
        SoftwareUpdates updates;
        updates.setActive(true);
        QTRY_COMPARE(updates.state(), SoftwareUpdates::Available);
        PackageKitTransaction::retryMs = 400;
        m_kit->fail(u"UpdatePackages"_s, 26, lockHeld);
        updates.install();
        QTRY_COMPARE(updates.state(), SoftwareUpdates::Waiting);
        updates.cancel();
        QTRY_COMPARE(updates.state(), SoftwareUpdates::Available);
        QVERIFY(updates.problem().isEmpty());
        m_kit->fail(u"UpdatePackages"_s, 0);
        QTest::qWait(600);
        PackageKitTransaction::retryMs = 40;
        QCOMPARE(m_kit->calls().count(u"UpdatePackages chromium"_s), 1);
        QCOMPARE(updates.changes().size(), 1);
    }

    // The same error of PackageKit's, for what waiting does not repair.
    void interruptedIsNotWaitedFor()
    {
        m_kit->addUpdate(u"chromium"_s, u"143"_s, u"web browser"_s);
        SoftwareUpdates updates;
        updates.setActive(true);
        QTRY_COMPARE(updates.state(), SoftwareUpdates::Available);
        m_kit->fail(u"UpdatePackages"_s, 26,
                    u"E: dpkg was interrupted, you must manually run 'sudo dpkg --configure -a' to correct the "
                    "problem. \n"_s);
        updates.install();
        QTRY_VERIFY(updates.problem().contains(u"sudo dpkg --configure -a"_s));
        QTRY_COMPARE(updates.state(), SoftwareUpdates::Available);
        QTest::qWait(150);
        QCOMPARE(m_kit->calls().count(u"UpdatePackages chromium"_s), 1);
    }

    // PackageKit does one thing at a time, and says that this one waits.
    void waitsItsTurn()
    {
        m_kit->addUpdate(u"chromium"_s, u"143"_s, u"web browser"_s);
        SoftwareUpdates updates;
        updates.setActive(true);
        QTRY_COMPARE(updates.state(), SoftwareUpdates::Available);
        m_kit->hold(u"UpdatePackages"_s);
        updates.install();
        QTRY_VERIFY(m_kit->holding());
        PackageKitTransaction::queuedMs = 500;
        m_kit->step(1, 101, true);
        // Every transaction does for a moment; that is not waiting.
        QTest::qWait(10);
        QCOMPARE(updates.state(), SoftwareUpdates::Preparing);
        QTRY_COMPARE(updates.state(), SoftwareUpdates::Waiting);
        PackageKitTransaction::queuedMs = 60;
        m_kit->step(4, 101, true);
        QTRY_COMPARE(updates.state(), SoftwareUpdates::Preparing);
        m_kit->finish();
        QTRY_COMPARE(updates.state(), SoftwareUpdates::UpToDate);
    }

    void joinsAnInstallationThatIsRunning()
    {
        m_kit->startForeign();
        SoftwareUpdates updates;
        updates.setActive(true);
        QTRY_COMPARE(updates.state(), SoftwareUpdates::Installing);
        QCOMPARE(updates.progress(), 0.40);
        QCOMPARE(m_kit->calls(), QStringList());
        m_kit->step(9, 80, false, u"mfruitos-shell"_s);
        QTRY_COMPARE(updates.progress(), 0.80);
        QTRY_COMPARE(updates.current(), u"mfruitos-shell"_s);
        m_kit->finish();
        QTRY_COMPARE(updates.state(), SoftwareUpdates::UpToDate);
        QVERIFY(updates.restartNeeded());
        QCOMPARE(updates.installed(), 1);
    }

    void packageKitDies()
    {
        m_kit->addUpdate(u"chromium"_s, u"143"_s, {});
        SoftwareUpdates updates;
        updates.setActive(true);
        QTRY_COMPARE(updates.state(), SoftwareUpdates::Available);
        m_kit->hold(u"UpdatePackages"_s);
        updates.install();
        QTRY_VERIFY(m_kit->holding());
        m_kit->stop();
        QVERIFY(m_kit->start());
        QTRY_VERIFY(!updates.busy());
        QVERIFY(updates.problem().contains(u"stopped before it had finished"_s));
    }

    void withoutPackageKit()
    {
        m_kit->stop();
        SoftwareUpdates updates;
        updates.setActive(true);
        QTRY_VERIFY(updates.missing());
        QCOMPARE(updates.state(), SoftwareUpdates::Unknown);
        QVERIFY(!updates.busy());
        // Installed meanwhile.
        QVERIFY(m_kit->start());
        updates.check();
        QTRY_COMPARE(updates.state(), SoftwareUpdates::UpToDate);
        QVERIFY(!updates.missing());
    }

private:
    MockBus *m_bus = nullptr;
    MockPackageKit *m_kit = nullptr;
};

QTEST_GUILESS_MAIN(TestUpdates)
#include "tst_updates.moc"
