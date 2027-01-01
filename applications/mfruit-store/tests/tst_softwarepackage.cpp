// One package: what mFruit Store finds out about it, installing, updating and
// removing it, waiting for others, and everything that can go wrong. Against
// a stand-in for PackageKit (MockPackages) on a bus of the test's own.
#include "mockpackages.h"
#include "mockpolkit.h"
#include "packagekit.h"
#include "softwarepackage.h"
#include "testbus.h"
#include "testcatalogue.h"

#include <QDBusConnection>
#include <QDBusObjectPath>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QElapsedTimer>
#include <QSignalSpy>
#include <QTest>

using namespace Qt::StringLiterals;

namespace {
// What apt says while another program has its lock.
const QString lockHeld = u"E: Could not get lock /var/lib/dpkg/lock-frontend. It is held by process 9 (apt)\nE: Unable "
                         "to acquire the dpkg frontend lock (/var/lib/dpkg/lock-frontend), is another process using "
                         "it?\n"_s;
// PackageKit's statuses.
constexpr uint loadingCache = 27;
constexpr uint waitingForLock = 30;
} // namespace

class TestSoftwarePackage : public QObject
{
    Q_OBJECT

    TestBus m_bus{TestBus::System};
    MockPackages *m_kit = nullptr;
    MockPolkit *m_polkit = nullptr;

    // Looked at, as when its page is opened.
    std::unique_ptr<SoftwarePackage> vlc()
    {
        auto package = std::make_unique<SoftwarePackage>(u"vlc"_s, u"VLC"_s, m_kit->installed(u"vlc"_s));
        package->look();
        return package;
    }

    // PackageKit has no transaction, and has told the Store how each ended: its
    // answer comes after that.
    static bool noAttemptRuns()
    {
        const QDBusMessage question = QDBusMessage::createMethodCall(
            PackageKitTransaction::service, PackageKitTransaction::path, PackageKitTransaction::service,
            u"GetTransactionList"_s);
        QDBusPendingCallWatcher watcher(QDBusConnection::systemBus().asyncCall(question));
        QSignalSpy answered(&watcher, &QDBusPendingCallWatcher::finished);
        const QDBusPendingReply<QList<QDBusObjectPath>> reply = watcher;
        return answered.wait() && reply.isValid() && reply.value().isEmpty();
    }

    // Something else installs a package that needs VLC.
    void installPlugin()
    {
        m_kit->setInstalled(u"vlc-plugin"_s, u"1"_s);
        m_kit->addConsequence(u"RemovePackages"_s, u"vlc"_s, u"remove"_s, u"vlc-plugin"_s);
    }

private Q_SLOTS:
    void initTestCase()
    {
        TestBus::isolate();
        TestCatalogue::isolate();
        if (!m_bus.start())
            QSKIP(qPrintable(m_bus.why()));
        m_kit = new MockPackages(this);
        QVERIFY(m_kit->start());
        m_polkit = new MockPolkit(this);
        QVERIFY(m_polkit->start());
        PackageKitTransaction::retryMs = 40;
        PackageKitTransaction::queuedMs = 60;
    }

    void init()
    {
        if (m_kit == nullptr)
            QSKIP("no bus");
        m_kit->reset();
        m_polkit->reset();
        m_kit->addPackage(u"vlc"_s, u"1:3.0.24-0+deb13u1+rpt4"_s);
    }

    void available()
    {
        m_kit->addConsequence(u"InstallPackages"_s, u"vlc"_s, u"install"_s, u"libvlc5"_s);
        m_kit->addConsequence(u"InstallPackages"_s, u"vlc"_s, u"install"_s, u"vlc-bin"_s);
        m_kit->setDownloadSize(84e6);
        const auto package = vlc();
        // Before it knows anything, the page can offer to install.
        QCOMPARE(package->state(), SoftwarePackage::Available);
        QVERIFY(package->looking());
        QTRY_VERIFY(!package->looking());
        QCOMPARE(package->state(), SoftwarePackage::Available);
        QCOMPARE(package->version(), u"3.0.24"_s);
        QCOMPARE(package->newVersion(), QString());
        QCOMPARE(package->downloadSize(), u"84 MB"_s);
        QCOMPARE(package->extraCount(), 2);
        QCOMPARE(package->replaced(), QStringList());
        QVERIFY(!package->removable());
        QVERIFY(!package->busy());
        QCOMPARE(m_kit->calls(), (QStringList{u"Resolve vlc"_s, u"simulate InstallPackages vlc"_s}));
    }

    void unavailable()
    {
        SoftwarePackage package(u"nothing"_s, u"Nothing"_s, {});
        package.look();
        QTRY_VERIFY(!package.looking());
        QCOMPARE(package.state(), SoftwarePackage::Unavailable);
        package.install();
        QTRY_VERIFY(!package.busy());
        QCOMPARE(package.problem(), u"Nothing is not available for this computer."_s);
        QVERIFY(m_kit->actions().isEmpty());
    }

    void installs()
    {
        const auto package = vlc();
        QTRY_VERIFY(!package->looking());
        m_kit->hold(u"InstallPackages"_s);
        package->install();
        QCOMPARE(package->activity(), SoftwarePackage::Preparing);
        QCOMPARE(package->progress(), -1.0);
        QTRY_VERIFY(m_kit->holding());
        m_kit->step(8, 20, true, u"vlc"_s);
        QTRY_COMPARE(package->activity(), SoftwarePackage::Downloading);
        QCOMPARE(package->progress(), 0.2);
        QVERIFY(package->canCancel());
        m_kit->step(9, 60, false, u"vlc"_s);
        QTRY_COMPARE(package->activity(), SoftwarePackage::Installing);
        QCOMPARE(package->progress(), 0.6);
        QVERIFY(!package->canCancel());
        QSignalSpy changed(package.get(), &SoftwarePackage::changed);
        m_kit->finish();
        QTRY_VERIFY(!package->busy());
        // Installed from that moment, not after another look.
        QCOMPARE(package->state(), SoftwarePackage::Installed);
        QTRY_VERIFY(package->removable());
        QCOMPARE(package->version(), u"3.0.24"_s);
        QCOMPARE(package->problem(), QString());
        QCOMPARE(m_kit->actions(), QStringList{u"InstallPackages vlc 1:3.0.24-0+deb13u1+rpt4"_s});
        // Signed packages only.
        QCOMPARE(m_kit->flags(), 2.0);
    }

    // The button can be pressed while the page still looks.
    void installsAsSoonAsItKnows()
    {
        const auto package = vlc();
        m_kit->hold(u"Resolve"_s);
        package->install();
        QCOMPARE(package->activity(), SoftwarePackage::Preparing);
        QVERIFY(package->canCancel());
        QTRY_VERIFY(m_kit->holding());
        QVERIFY(m_kit->actions().isEmpty());
        m_kit->finish();
        QTRY_COMPARE(package->state(), SoftwarePackage::Installed);
        QCOMPARE(m_kit->actions().size(), 1);
    }

    void cancelledBeforeItBegins()
    {
        const auto package = vlc();
        m_kit->hold(u"Resolve"_s);
        package->install();
        QTRY_VERIFY(m_kit->holding());
        package->cancel();
        QVERIFY(!package->busy());
        m_kit->finish();
        QTRY_VERIFY(!package->looking());
        QTest::qWait(50);
        QVERIFY(m_kit->actions().isEmpty());
        QCOMPARE(package->state(), SoftwarePackage::Available);
    }

    // polkit is asked before PackageKit, which asks nobody for a password.
    void asksPolkitFirst()
    {
        const auto package = vlc();
        QTRY_VERIFY(!package->looking());
        // Looking changes nothing.
        QCOMPARE(m_polkit->asked(), QStringList());
        package->install();
        QTRY_COMPARE(package->state(), SoftwarePackage::Installed);
        QTRY_VERIFY(!package->looking());
        QCOMPARE(m_polkit->asked(), QStringList{u"org.freedesktop.packagekit.package-install may ask"_s});
        m_polkit->reset();
        package->remove();
        QTRY_COMPARE(package->state(), SoftwarePackage::Available);
        QCOMPARE(m_polkit->asked(), QStringList{u"org.freedesktop.packagekit.package-remove may ask"_s});
        QCOMPARE(m_kit->actions().size(), 2);
        QVERIFY(!m_kit->hinted());
    }

    void asksPolkitForAnUpdate()
    {
        m_kit->setInstalled(u"vlc"_s, u"1:3.0.21-1"_s);
        const auto package = vlc();
        QTRY_VERIFY(!package->looking());
        package->update();
        QTRY_VERIFY(!package->busy());
        QCOMPARE(m_polkit->asked(), QStringList{u"org.freedesktop.packagekit.system-update may ask"_s});
        QCOMPARE(m_kit->actions().size(), 1);
        QVERIFY(!m_kit->hinted());
    }

    // They put the password prompt away: they know why nothing happened.
    void putsThePromptAway()
    {
        const auto package = vlc();
        QTRY_VERIFY(!package->looking());
        m_polkit->says(MockPolkit::Cancelled);
        package->install();
        QTRY_VERIFY(!package->busy());
        QCOMPARE(package->problem(), QString());
        QCOMPARE(package->state(), SoftwarePackage::Available);
        QVERIFY(m_kit->actions().isEmpty());
    }

    void polkitSaysNo()
    {
        const auto package = vlc();
        QTRY_VERIFY(!package->looking());
        m_polkit->says(MockPolkit::No);
        package->install();
        QTRY_VERIFY(!package->busy());
        QVERIFY2(package->problem().startsWith(u"Only an administrator can install or remove apps"_s),
                 qPrintable(package->problem()));
        QCOMPARE(package->state(), SoftwarePackage::Available);
        QVERIFY(m_kit->actions().isEmpty());
    }

    // Cancelled while someone may be typing a password: the answer that comes
    // after that installs nothing.
    void cancelledWhilePolkitAsks()
    {
        const auto package = vlc();
        QTRY_VERIFY(!package->looking());
        m_polkit->hold();
        package->install();
        QTRY_COMPARE(m_polkit->asked().size(), 1);
        QVERIFY(package->canCancel());
        package->cancel();
        QTRY_VERIFY(!package->busy());
        m_polkit->release();
        QTest::qWait(50);
        QVERIFY(m_kit->actions().isEmpty());
        QCOMPARE(package->problem(), QString());
        QCOMPARE(package->state(), SoftwarePackage::Available);
    }

    // Between polkit's answer and PackageKit's first word it cannot be
    // stopped, and the button hears of it at once: a Cancel would be lost.
    void saysWhenItCannotBeCancelled()
    {
        const auto package = vlc();
        QTRY_VERIFY(!package->looking());
        m_polkit->hold();
        m_kit->hold(u"InstallPackages"_s);
        bool said = false;
        connect(package.get(), &SoftwarePackage::changed, this, [&] { said = package->canCancel(); });
        package->install();
        QTRY_COMPARE(m_polkit->asked().size(), 1);
        QVERIFY(package->canCancel());
        QVERIFY(said);
        m_polkit->release();
        // Not QTRY_VERIFY, which looks so late that PackageKit has spoken.
        QElapsedTimer time;
        time.start();
        while (package->canCancel() && time.elapsed() < 5000)
            QCoreApplication::processEvents();
        QVERIFY(!package->canCancel());
        QVERIFY(!said);
        QTRY_VERIFY(m_kit->holding());
        m_kit->step(8, 40, true);
        QTRY_VERIFY(said);
        package->cancel();
        QTRY_VERIFY(!package->busy());
    }

    // Then PackageKit decides, which asks polkit too.
    void withoutPolkit()
    {
        const auto package = vlc();
        QTRY_VERIFY(!package->looking());
        m_polkit->stop();
        package->install();
        QTRY_VERIFY(!package->busy());
        QVERIFY(m_polkit->start());
        QCOMPARE(package->state(), SoftwarePackage::Installed);
        QCOMPARE(m_kit->actions().size(), 1);
    }

    void notAllowed()
    {
        const auto package = vlc();
        QTRY_VERIFY(!package->looking());
        m_kit->fail(u"InstallPackages"_s, 48, u"Failed to obtain authentication."_s);
        package->install();
        QTRY_VERIFY(!package->busy());
        QVERIFY2(package->problem().startsWith(u"Only an administrator can install or remove apps"_s),
                 qPrintable(package->problem()));
    }

    // apt runs in a terminal.
    void waitsForTheLock()
    {
        const auto package = vlc();
        QTRY_VERIFY(!package->looking());
        m_kit->fail(u"InstallPackages"_s, 26, lockHeld);
        package->install();
        QTRY_COMPARE(package->activity(), SoftwarePackage::Waiting);
        QVERIFY(package->waiting());
        QVERIFY(package->canCancel());
        QTRY_VERIFY(m_kit->actions().size() >= 4);
        QCOMPARE(package->activity(), SoftwarePackage::Waiting);
        QCOMPARE(package->problem(), QString());
        m_kit->fail(u"InstallPackages"_s, 0);
        QTRY_COMPARE(package->state(), SoftwarePackage::Installed);
        QCOMPARE(package->problem(), QString());
    }

    // PackageKit tries once a second, and loads apt's cache for each try: it
    // waits all the same, and does not say so anew every second.
    void waitsSteadily()
    {
        const auto package = vlc();
        QTRY_VERIFY(!package->looking());
        m_kit->hold(u"InstallPackages"_s);
        package->install();
        QTRY_VERIFY(m_kit->holding());
        QList<SoftwarePackage::Activity> activities;
        connect(package.get(), &SoftwarePackage::changed, this, [&] {
            if (activities.isEmpty() || activities.last() != package->activity())
                activities << package->activity();
        });
        for (int i = 0; i < 3; ++i) {
            m_kit->step(loadingCache, 101, true);
            m_kit->step(waitingForLock, 101, true);
        }
        m_kit->step(loadingCache, 101, true);
        m_kit->step(8, 20, true, u"vlc"_s);
        QTRY_COMPARE(package->activity(), SoftwarePackage::Downloading);
        activities.removeAll(SoftwarePackage::Preparing);
        QCOMPARE(activities, (QList{SoftwarePackage::Waiting, SoftwarePackage::Downloading}));
        m_kit->finish();
        QTRY_COMPARE(package->state(), SoftwarePackage::Installed);
    }

    // Loading the cache takes a moment on a Raspberry Pi: that is not waiting.
    void loadsWithoutWaiting()
    {
        const auto package = vlc();
        QTRY_VERIFY(!package->looking());
        m_kit->hold(u"InstallPackages"_s);
        package->install();
        QTRY_VERIFY(m_kit->holding());
        QTest::qWait(3 * PackageKitTransaction::queuedMs);
        QCOMPARE(package->activity(), SoftwarePackage::Preparing);
        m_kit->finish();
        QTRY_COMPARE(package->state(), SoftwarePackage::Installed);
    }

    // At once, though PackageKit goes on trying for a while.
    void cancelledWhileItTries()
    {
        const auto package = vlc();
        QTRY_VERIFY(!package->looking());
        m_kit->hold(u"InstallPackages"_s);
        package->install();
        QTRY_VERIFY(m_kit->holding());
        m_kit->step(waitingForLock, 101, true);
        QTRY_COMPARE(package->activity(), SoftwarePackage::Waiting);
        package->cancel();
        QTRY_VERIFY_WITH_TIMEOUT(!package->busy(), 1000);
        QCOMPARE(package->problem(), QString());
        QVERIFY(m_kit->calls().contains(u"Cancel"_s));
    }

    void cancelledWhileItWaits()
    {
        const auto package = vlc();
        QTRY_VERIFY(!package->looking());
        m_kit->fail(u"InstallPackages"_s, 26, lockHeld);
        PackageKitTransaction::retryMs = 300;
        package->install();
        QTRY_COMPARE(package->activity(), SoftwarePackage::Waiting);
        // It says so before the attempt has ended; cancelledWhileItTries is
        // about that. This is between two attempts.
        QTRY_VERIFY(noAttemptRuns());
        package->cancel();
        QVERIFY(!package->busy());
        m_kit->fail(u"InstallPackages"_s, 0);
        QTest::qWait(450);
        PackageKitTransaction::retryMs = 40;
        // Nothing is installed later.
        QCOMPARE(m_kit->installed(u"vlc"_s), QString());
        QCOMPARE(m_kit->actions().size(), 1);
        QCOMPARE(package->problem(), QString());
    }

    // Just as an attempt ends that found the lock taken: PackageKit has nothing
    // to cancel any more, and it would ask again.
    void cancelledAsAnAttemptEnds()
    {
        const auto package = vlc();
        QTRY_VERIFY(!package->looking());
        m_kit->hold(u"InstallPackages"_s);
        package->install();
        QTRY_VERIFY(m_kit->holding());
        m_kit->step(waitingForLock, 101, true);
        QTRY_COMPARE(package->activity(), SoftwarePackage::Waiting);
        m_kit->finish(26, lockHeld);
        package->cancel();
        QTRY_VERIFY_WITH_TIMEOUT(!package->busy(), 1000);
        // Nothing is installed later.
        QTest::qWait(3 * PackageKitTransaction::retryMs);
        QCOMPARE(m_kit->installed(u"vlc"_s), QString());
        QCOMPARE(package->problem(), QString());
    }

    void cancelledWhileItDownloads()
    {
        const auto package = vlc();
        QTRY_VERIFY(!package->looking());
        m_kit->hold(u"InstallPackages"_s);
        package->install();
        QTRY_VERIFY(m_kit->holding());
        m_kit->step(8, 20, true, u"vlc"_s);
        QTRY_COMPARE(package->activity(), SoftwarePackage::Downloading);
        package->cancel();
        QTRY_VERIFY(!package->busy());
        QCOMPARE(package->problem(), QString());
        QCOMPARE(package->state(), SoftwarePackage::Available);
        QCOMPARE(m_kit->actions().constLast(), u"Cancel"_s);
    }

    void interrupted()
    {
        const auto package = vlc();
        QTRY_VERIFY(!package->looking());
        m_kit->fail(u"InstallPackages"_s, 26,
                    u"E: dpkg was interrupted, you must manually run 'sudo dpkg --configure -a' to correct the "
                    "problem. \n"_s);
        package->install();
        QTRY_VERIFY(package->problem().contains(u"sudo dpkg --configure -a"_s));
        QVERIFY(!package->busy());
        QCOMPARE(m_kit->actions().size(), 1);
    }

    // The archives have a newer one than the lists here say.
    void oldLists()
    {
        const auto package = vlc();
        QTRY_VERIFY(!package->looking());
        m_kit->addPackage(u"vlc"_s, u"1:3.0.25-1"_s, true);
        m_kit->hold(u"InstallPackages"_s);
        package->install();
        QTRY_VERIFY(m_kit->holding());
        m_kit->finish(10, u"E: Failed to fetch http://deb/vlc.deb 404 Not Found\n"_s);
        QTRY_COMPARE(package->state(), SoftwarePackage::Installed);
        QCOMPARE(m_kit->installed(u"vlc"_s), u"1:3.0.25-1"_s);
        QCOMPARE(package->problem(), QString());
        QCOMPARE(m_kit->actions(), (QStringList{u"InstallPackages vlc 1:3.0.24-0+deb13u1+rpt4"_s, u"RefreshCache"_s,
                                                u"InstallPackages vlc 1:3.0.25-1"_s}));
    }

    void triesOnceMoreOnly()
    {
        const auto package = vlc();
        QTRY_VERIFY(!package->looking());
        m_kit->fail(u"InstallPackages"_s, 10, u"E: Failed to fetch http://deb/vlc.deb\n"_s);
        package->install();
        QTRY_VERIFY(!package->busy());
        QVERIFY2(package->problem().startsWith(u"VLC could not be downloaded."_s), qPrintable(package->problem()));
        QCOMPARE(m_kit->actions().count(u"RefreshCache"_s), 1);
        QCOMPARE(m_kit->actions().size(), 3);
        // And again when it is asked again.
        m_kit->fail(u"InstallPackages"_s, 0);
        QTRY_VERIFY(!package->looking());
        package->install();
        QCOMPARE(package->problem(), QString());
        QTRY_COMPARE(package->state(), SoftwarePackage::Installed);
    }

    void updates()
    {
        m_kit->setInstalled(u"vlc"_s, u"1:3.0.21-1"_s);
        m_kit->setDownloadSize(3e6);
        const auto package = vlc();
        QCOMPARE(package->state(), SoftwarePackage::Installed);
        QTRY_VERIFY(!package->looking());
        QCOMPARE(package->version(), u"3.0.21"_s);
        QCOMPARE(package->newVersion(), u"3.0.24"_s);
        QCOMPARE(package->downloadSize(), u"3 MB"_s);
        QVERIFY(package->removable());
        package->update();
        QTRY_COMPARE(package->newVersion(), QString());
        QCOMPARE(package->version(), u"3.0.24"_s);
        QCOMPARE(m_kit->actions(), QStringList{u"UpdatePackages vlc 1:3.0.24-0+deb13u1+rpt4"_s});
        QCOMPARE(m_kit->flags(), 2.0);
    }

    // What it takes on this computer, once it is there.
    void installedSize()
    {
        const auto package = vlc();
        QSignalSpy changed(package.get(), &Software::changed);
        package->setInstalledSize(0);
        QCOMPARE(changed.count(), 0);
        QCOMPARE(package->installedSize(), QString());
        m_kit->setInstalled(u"vlc"_s, u"1:3.0.24-0+deb13u1+rpt4"_s);
        package->setInstalledSize(372'000'768);
        QCOMPARE(changed.count(), 1);
        package->setInstalled(u"1:3.0.24-0+deb13u1+rpt4"_s);
        QCOMPARE(package->installedSize(), u"372 MB"_s);
        QTRY_VERIFY(!package->looking());
    }

    // Debian's own part of the version is all that differs.
    void updatesOfThePackageOnly()
    {
        m_kit->setInstalled(u"vlc"_s, u"1:3.0.24-0+deb13u1+rpt3"_s);
        const auto package = vlc();
        QTRY_VERIFY(!package->looking());
        QCOMPARE(package->version(), u"3.0.24-0+deb13u1+rpt3"_s);
        QCOMPARE(package->newVersion(), u"3.0.24-0+deb13u1+rpt4"_s);
    }

    void removes()
    {
        m_kit->setInstalled(u"vlc"_s, u"1:3.0.24-0+deb13u1+rpt4"_s);
        m_kit->setInstalled(u"vlc-plugin"_s, u"1"_s);
        m_kit->addConsequence(u"RemovePackages"_s, u"vlc"_s, u"remove"_s, u"vlc-plugin"_s);
        const auto package = vlc();
        QTRY_VERIFY(package->removable());
        QCOMPARE(package->alsoRemoved(), QStringList{u"vlc-plugin"_s});
        m_kit->hold(u"RemovePackages"_s);
        package->remove();
        QTRY_VERIFY(m_kit->holding());
        // Preparing is not removing.
        m_kit->step(2, 0, true);
        m_kit->step(6, 50, false, u"vlc"_s);
        QTRY_COMPARE(package->activity(), SoftwarePackage::Removing);
        m_kit->finish();
        QTRY_VERIFY(!package->busy());
        QCOMPARE(package->state(), SoftwarePackage::Available);
        QTRY_VERIFY(!package->looking());
        QCOMPARE(m_kit->installed(u"vlc-plugin"_s), QString());
        // With what was named, and never what nothing needs any more.
        QCOMPARE(m_kit->removeOptions(), QStringList{u"deps"_s});
    }

    void removesAlone()
    {
        m_kit->setInstalled(u"vlc"_s, u"1:3.0.24-0+deb13u1+rpt4"_s);
        const auto package = vlc();
        QTRY_VERIFY(package->removable());
        package->remove();
        QTRY_COMPARE(package->state(), SoftwarePackage::Available);
        QCOMPARE(m_kit->removeOptions(), QStringList());
    }

    void requiredByTheDesktop()
    {
        m_kit->setInstalled(u"vlc"_s, u"1:3.0.24-0+deb13u1+rpt4"_s);
        m_kit->setInstalled(u"mfruitos-desktop"_s, u"0.9"_s);
        m_kit->addConsequence(u"RemovePackages"_s, u"vlc"_s, u"remove"_s, u"mfruitos-desktop"_s);
        const auto package = vlc();
        QTRY_VERIFY(!package->looking());
        QVERIFY(package->required());
        QVERIFY(!package->removable());
        package->remove();
        QCOMPARE(package->problem(), u"VLC comes with mFruit OS, which needs it."_s);
        QVERIFY(!package->busy());
        QVERIFY(m_kit->actions().isEmpty());
    }

    void requiredByTheSystem()
    {
        m_kit->setInstalled(u"vlc"_s, u"1:3.0.24-0+deb13u1+rpt4"_s);
        m_kit->fail(u"simulate"_s, 20, u"E: vlc is essential\n"_s);
        const auto package = vlc();
        QTRY_VERIFY(!package->looking());
        QVERIFY(package->required());
        QVERIFY(!package->removable());
    }

    // What removing it does is not known: it is not offered, nor done.
    void removalNotKnown()
    {
        m_kit->setInstalled(u"vlc"_s, u"1:3.0.24-0+deb13u1+rpt4"_s);
        m_kit->fail(u"simulate"_s, 16, u"E: Something is broken\n"_s);
        const auto package = vlc();
        QTRY_VERIFY(!package->looking());
        QVERIFY(!package->required());
        QVERIFY(!package->removable());
        package->remove();
        QTRY_VERIFY(!package->busy());
        QCOMPARE(package->problem(), u"Something is broken"_s);
        QVERIFY(m_kit->actions().isEmpty());
    }

    void installingTakesSomethingAway()
    {
        m_kit->setInstalled(u"old-player"_s, u"1"_s);
        m_kit->addConsequence(u"InstallPackages"_s, u"vlc"_s, u"remove"_s, u"old-player"_s);
        const auto package = vlc();
        QTRY_VERIFY(!package->looking());
        QCOMPARE(package->replaced(), QStringList{u"old-player"_s});
        QCOMPARE(package->extraCount(), 0);
    }

    void neverTakesMfruitOsAway()
    {
        m_kit->setInstalled(u"mfruitos-shell"_s, u"0.22"_s);
        m_kit->addConsequence(u"InstallPackages"_s, u"vlc"_s, u"remove"_s, u"mfruitos-shell"_s);
        const auto package = vlc();
        package->install();
        QTRY_VERIFY(!package->busy());
        QVERIFY2(package->problem().contains(u"does not fit with mFruit OS"_s), qPrintable(package->problem()));
        QVERIFY(m_kit->actions().isEmpty());
        QCOMPARE(m_kit->installed(u"mfruitos-shell"_s), u"0.22"_s);
    }

    // In a terminal, while its page is open.
    void changedElsewhere()
    {
        const auto package = vlc();
        QTRY_VERIFY(!package->looking());
        m_kit->setInstalled(u"vlc"_s, u"1:3.0.24-0+deb13u1+rpt4"_s);
        package->setInstalled(u"1:3.0.24-0+deb13u1+rpt4"_s);
        QCOMPARE(package->state(), SoftwarePackage::Installed);
        QTRY_VERIFY(package->removable());
        m_kit->setInstalled(u"vlc"_s, {});
        package->setInstalled({});
        QCOMPARE(package->state(), SoftwarePackage::Available);
        QVERIFY(!package->removable());
        QTRY_VERIFY(!package->looking());
        QCOMPARE(package->version(), u"3.0.24"_s);
        // The same again is no news.
        m_kit->clearCalls();
        package->setInstalled({});
        QTest::qWait(30);
        QCOMPARE(m_kit->calls(), QStringList());
    }

    // Something else that needs it came: what goes with it is news.
    void namesWhatGoesNow()
    {
        m_kit->setInstalled(u"vlc"_s, u"1:3.0.24-0+deb13u1+rpt4"_s);
        const auto package = vlc();
        QTRY_VERIFY(package->removable());
        QCOMPARE(package->alsoRemoved(), QStringList());
        installPlugin();
        QSignalSpy changed(package.get(), &SoftwarePackage::changed);
        bool removable = true;
        connect(package.get(), &SoftwarePackage::changed, this, [&] { removable &= package->removable(); });
        package->systemChanged();
        QTRY_COMPARE(package->alsoRemoved(), QStringList{u"vlc-plugin"_s});
        // The button did not come and go meanwhile.
        QVERIFY(removable);
    }

    // It waited, and meanwhile something else that needs it was installed:
    // nothing goes that the person was not told of.
    void removesOnlyWhatItNamed()
    {
        m_kit->setInstalled(u"vlc"_s, u"1:3.0.24-0+deb13u1+rpt4"_s);
        const auto package = vlc();
        QTRY_VERIFY(package->removable());
        m_kit->fail(u"RemovePackages"_s, 26, lockHeld);
        package->remove();
        QTRY_COMPARE(package->activity(), SoftwarePackage::Waiting);
        installPlugin();
        package->systemChanged();
        m_kit->fail(u"RemovePackages"_s, 0);
        QTRY_VERIFY(!package->busy());
        QVERIFY(!m_kit->installed(u"vlc"_s).isEmpty());
        QVERIFY(!m_kit->installed(u"vlc-plugin"_s).isEmpty());
        QCOMPARE(package->problem(), u"This would also remove vlc-plugin. If that is fine, choose Remove again."_s);
        QCOMPARE(package->alsoRemoved(), QStringList{u"vlc-plugin"_s});
        // Told now, so it does.
        package->remove();
        QTRY_COMPARE(package->state(), SoftwarePackage::Available);
        QCOMPARE(package->problem(), QString());
        QVERIFY(m_kit->installed(u"vlc-plugin"_s).isEmpty());
    }

    // The same between two tries, while PackageKit says that it loads.
    void removesOnlyWhatItNamedBetweenTwoTries()
    {
        m_kit->setInstalled(u"vlc"_s, u"1:3.0.24-0+deb13u1+rpt4"_s);
        const auto package = vlc();
        QTRY_VERIFY(package->removable());
        m_kit->hold(u"RemovePackages"_s);
        package->remove();
        QTRY_VERIFY(m_kit->holding());
        m_kit->step(waitingForLock, 101, true);
        QTRY_COMPARE(package->activity(), SoftwarePackage::Waiting);
        QSignalSpy changed(package.get(), &SoftwarePackage::changed);
        m_kit->step(loadingCache, 101, true);
        QTRY_VERIFY(!changed.isEmpty());
        installPlugin();
        package->systemChanged();
        QTRY_VERIFY(!package->busy());
        QCOMPARE(package->problem(), u"This would also remove vlc-plugin. If that is fine, choose Remove again."_s);
        QVERIFY(!m_kit->installed(u"vlc"_s).isEmpty());
    }

    // Other changes are no reason to stop, and it says "Waiting" all along.
    void goesOnAfterOtherChanges()
    {
        const auto package = vlc();
        QTRY_VERIFY(!package->looking());
        m_kit->fail(u"InstallPackages"_s, 26, lockHeld);
        package->install();
        QTRY_COMPARE(package->activity(), SoftwarePackage::Waiting);
        QSet<int> activities;
        connect(package.get(), &SoftwarePackage::changed, this, [&] { activities << package->activity(); });
        for (int i = 0; i < 3; ++i) {
            m_kit->setInstalled(u"another-%1"_s.arg(i), u"1"_s);
            package->systemChanged();
            QTest::qWait(150);
        }
        QCOMPARE(activities, QSet<int>{SoftwarePackage::Waiting});
        QVERIFY(package->canCancel());
        m_kit->fail(u"InstallPackages"_s, 0);
        QTRY_COMPARE(package->state(), SoftwarePackage::Installed);
        QCOMPARE(package->problem(), QString());
    }

    // Each change makes it ask PackageKit anew, and Cancel stays all along.
    void canBeCancelledThroughOtherChanges()
    {
        const auto package = vlc();
        QTRY_VERIFY(!package->looking());
        m_kit->fail(u"InstallPackages"_s, 26, lockHeld);
        package->install();
        QTRY_COMPARE(package->activity(), SoftwarePackage::Waiting);
        QVERIFY(package->canCancel());
        int without = 0;
        connect(package.get(), &SoftwarePackage::changed, this, [&] { without += package->canCancel() ? 0 : 1; });
        for (int i = 0; i < 3; ++i) {
            const auto asked = m_kit->actions().size();
            m_kit->setInstalled(u"another-%1"_s.arg(i), u"1"_s);
            package->systemChanged();
            QTRY_VERIFY(m_kit->actions().size() > asked + 1);
        }
        QCOMPARE(package->activity(), SoftwarePackage::Waiting);
        QCOMPARE(without, 0);
    }

    // Before the new transaction has said that it waits, too.
    void cancelledWhileItAsksAnew()
    {
        const auto package = vlc();
        QTRY_VERIFY(!package->looking());
        m_kit->fail(u"InstallPackages"_s, 26, lockHeld);
        package->install();
        QTRY_COMPARE(package->activity(), SoftwarePackage::Waiting);
        m_kit->hold(u"InstallPackages"_s);
        m_kit->setInstalled(u"another"_s, u"1"_s);
        package->systemChanged();
        QTRY_VERIFY(m_kit->holding());
        QCOMPARE(package->activity(), SoftwarePackage::Waiting);
        package->cancel();
        QTRY_VERIFY_WITH_TIMEOUT(!package->busy(), 1000);
        QCOMPARE(package->problem(), QString());
        QTRY_VERIFY(!package->looking());
        QCOMPARE(package->state(), SoftwarePackage::Available);
        QCOMPARE(m_kit->installed(u"vlc"_s), QString());
    }

    // It had its turn: getting the lists for a second try is no waiting.
    void doesNotSayThatItWaitsAfterwards()
    {
        const auto package = vlc();
        QTRY_VERIFY(!package->looking());
        m_kit->fail(u"InstallPackages"_s, 26, lockHeld);
        package->install();
        QTRY_COMPARE(package->activity(), SoftwarePackage::Waiting);
        const auto asked = m_kit->actions().size();
        m_kit->setInstalled(u"another"_s, u"1"_s);
        package->systemChanged();
        QTRY_VERIFY(m_kit->actions().size() > asked + 1);
        m_kit->hold(u"RefreshCache"_s);
        m_kit->fail(u"InstallPackages"_s, 10, u"E: Failed to fetch http://deb/vlc.deb\n"_s);
        QTRY_VERIFY(m_kit->holding());
        m_kit->step(8, 10, true, QString());
        QTest::qWait(50);
        QCOMPARE(package->activity(), SoftwarePackage::Preparing);
        m_kit->fail(u"InstallPackages"_s, 0);
        m_kit->finish();
        QTRY_COMPARE(package->state(), SoftwarePackage::Installed);
    }

    // Its own doing is no news to it.
    void doesNotStopItself()
    {
        const auto package = vlc();
        QTRY_VERIFY(!package->looking());
        m_kit->hold(u"InstallPackages"_s);
        package->install();
        QTRY_VERIFY(m_kit->holding());
        m_kit->step(9, 60, false, u"vlc"_s);
        QTRY_COMPARE(package->activity(), SoftwarePackage::Installing);
        m_kit->clearCalls();
        package->systemChanged();
        QTest::qWait(100);
        QCOMPARE(m_kit->calls(), QStringList());
        QCOMPARE(package->activity(), SoftwarePackage::Installing);
        m_kit->finish();
        QTRY_COMPARE(package->state(), SoftwarePackage::Installed);
    }

    // Install pressed before the page knew that something has to go for it.
    void asksWhenItWasPressedTooEarly()
    {
        m_kit->setInstalled(u"old-player"_s, u"1"_s);
        m_kit->addConsequence(u"InstallPackages"_s, u"vlc"_s, u"remove"_s, u"old-player"_s);
        const auto package = vlc();
        package->install();
        QTRY_VERIFY(!package->busy());
        QCOMPARE(package->problem(), u"This would also remove old-player. If that is fine, choose Install again."_s);
        QCOMPARE(m_kit->actions(), QStringList());
        package->install();
        QTRY_COMPARE(package->state(), SoftwarePackage::Installed);
        QVERIFY(m_kit->installed(u"old-player"_s).isEmpty());
    }

    // It was asked to install what someone installed meanwhile.
    void installedByAnotherWhileItWaited()
    {
        const auto package = vlc();
        QTRY_VERIFY(!package->looking());
        m_kit->hold(u"Resolve"_s);
        package->look();
        package->install();
        QTRY_VERIFY(m_kit->holding());
        m_kit->setInstalled(u"vlc"_s, u"1:3.0.24-0+deb13u1+rpt4"_s);
        m_kit->finish();
        QTRY_VERIFY(!package->busy());
        QCOMPARE(package->state(), SoftwarePackage::Installed);
        QCOMPARE(package->problem(), QString());
        QVERIFY(m_kit->actions().isEmpty());
    }

    // Another installation has PackageKit: the page's questions wait too.
    void looksWhileSomethingInstalls()
    {
        m_kit->hold(u"Resolve"_s);
        const auto package = vlc();
        QTRY_VERIFY(m_kit->holding());
        m_kit->step(1, 101, true);
        QTRY_VERIFY(package->waiting());
        QVERIFY(!package->busy());
        package->install();
        QTRY_COMPARE(package->activity(), SoftwarePackage::Waiting);
        m_kit->step(4, 101, true);
        m_kit->finish();
        QTRY_COMPARE(package->state(), SoftwarePackage::Installed);
    }

    void otherProblems_data()
    {
        QTest::addColumn<uint>("code");
        QTest::addColumn<QString>("details");
        QTest::addColumn<QString>("begins");
        QTest::newRow("space") << 46u << QString() << u"There is not enough free space for VLC."_s;
        QTest::newRow("unsigned") << 30u << QString() << u"VLC is not signed by someone this computer trusts"_s;
        QTest::newRow("offline") << 2u << QString() << u"This computer is not connected to the internet."_s;
        QTest::newRow("dependencies") << 13u << QString() << u"VLC does not fit with what is on this computer"_s;
        QTest::newRow("dpkg") << 16u << u"\nE: Sub-process /usr/bin/dpkg returned an error code (1)\n"_s
                              << u"Sub-process /usr/bin/dpkg returned an error code (1)"_s;
        QTest::newRow("no words") << 16u << QString() << u"The package system stopped with error 16."_s;
    }

    void otherProblems()
    {
        QFETCH(uint, code);
        QFETCH(QString, details);
        QFETCH(QString, begins);
        const auto package = vlc();
        QTRY_VERIFY(!package->looking());
        m_kit->fail(u"InstallPackages"_s, code, details);
        package->install();
        QTRY_VERIFY(!package->busy());
        QVERIFY2(package->problem().startsWith(begins), qPrintable(package->problem()));
        QCOMPARE(m_kit->actions().size(), 1);
    }

    // The last: the stand-in goes away.
    void withoutPackageKit()
    {
        const auto package = vlc();
        QTRY_VERIFY(!package->looking());
        m_kit->hold(u"InstallPackages"_s);
        package->install();
        QTRY_VERIFY(m_kit->holding());
        m_kit->stop();
        QTRY_VERIFY(!package->busy());
        QVERIFY2(package->problem().startsWith(u"The package system stopped before"_s), qPrintable(package->problem()));
        QTRY_VERIFY(!package->looking());
        package->install();
        QTRY_VERIFY(!package->busy());
        QCOMPARE(package->problem(), u"PackageKit, which installs apps, is not on this computer."_s);
    }
};

QTEST_GUILESS_MAIN(TestSoftwarePackage)
#include "tst_softwarepackage.moc"
