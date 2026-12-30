// What the window shows, from a computer of the test's own, with stand-ins for
// systemd, mfruitos-core and the compositor. Skipped without dbus-daemon.
#include "activity.h"
#include "mocks.h"
#include "testbus.h"
#include "testcomputer.h"

#include <QSignalSpy>
#include <QTest>

#include <csignal>

using namespace Qt::StringLiterals;

class TestActivity : public QObject
{
    Q_OBJECT

private:
    TestBus m_system{TestBus::System};
    TestBus m_session{TestBus::Session};
    MockSystemd m_systemSystemd;
    MockSystemd m_personalSystemd;
    MockCore m_core;
    FakeWindows m_windows;
    std::unique_ptr<TestComputer> m_computer;

    static QStringList names(const Activity &activity)
    {
        QStringList names;
        for (int row = 0; row < activity.list()->rowCount(); ++row)
            names << activity.list()->data(activity.list()->index(row), ActivityList::NameRole).toString();
        return names;
    }
    static QString key(const Activity &activity, const QString &name)
    {
        return activity.list()->keyAt(int(names(activity).indexOf(name)));
    }
    std::unique_ptr<Activity> open()
    {
        auto activity = std::make_unique<Activity>(m_computer->root(), 1000, &m_windows);
        activity->setWatching(true);
        return activity;
    }

private Q_SLOTS:
    void initTestCase()
    {
        TestBus::isolate();
        if (!m_system.start() || !m_session.start())
            QSKIP(qPrintable(m_system.why() + m_session.why()));
        QVERIFY(m_systemSystemd.start(m_system.address(), u"systemsystemd"_s));
        QVERIFY(m_personalSystemd.start(m_session.address(), u"personalsystemd"_s));
        QVERIFY(m_core.start(m_session.address()));
        Activity::everyMs = 60;
        Activity::firstMs = 30;
    }

    void init()
    {
        m_systemSystemd.reset();
        m_personalSystemd.reset();
        m_core.reset();
        m_windows.reset();
        m_core.addApp(u"vlc.desktop"_s, u"VLC"_s, u"vlc"_s);
        m_core.addApp(u"org.thonny.Thonny.desktop"_s, u"Thonny"_s, u"thonny"_s);
        m_systemSystemd.setUnit(u"ntpsec.service"_s, u"Network Time Service"_s);
        m_computer = std::make_unique<TestComputer>();
        m_computer->setTicks(100, 0, 900);
        m_computer->setProcess({.pid = 10, .name = u"vlc"_s, .group = Groups::personal(u"app-mfruit-vlc-1f.scope"_s),
                                .user = 50, .resident = 25600});
        m_computer->setProcess({.pid = 11, .name = u"vlc"_s, .group = Groups::personal(u"app-mfruit-vlc-1f.scope"_s),
                                .start = 200, .resident = 256});
        m_computer->setProcess({.pid = 20, .name = u"ntpd"_s, .group = Groups::service(u"ntpsec.service"_s)});
    }

    void showsWhatRuns()
    {
        const auto activity = open();
        QVERIFY(!activity->ready());
        QTRY_VERIFY(activity->ready());
        QTRY_COMPARE(names(*activity), QStringList{u"VLC"_s});
        activity->list()->setEverything(true);
        QTRY_COMPARE(names(*activity), (QStringList{u"VLC"_s, u"Network Time Service"_s}));
        QCOMPARE(activity->list()->data(activity->list()->index(0), ActivityList::MemoryTextRole).toString(), u"101 MB"_s);
        QCOMPARE(activity->list()->data(activity->list()->index(0), ActivityList::IconRole).toString(), u"vlc"_s);
    }

    void looksAgainAndAgain()
    {
        const auto activity = open();
        QTRY_COMPARE(names(*activity), QStringList{u"VLC"_s});
        m_computer->setProcess({.pid = 30, .name = u"python3"_s,
                                .group = Groups::personal(u"app-mfruit-org.thonny.Thonny@2.service"_s), .resident = 9000});
        QTRY_COMPARE(activity->list()->rowCount(), 2);
        m_computer->endProcess(10);
        m_computer->endProcess(11);
        QTRY_COMPARE(names(*activity), QStringList{u"Thonny"_s});
    }

    void showsTheFigures()
    {
        m_computer->setMemory(4000000, 3000000);
        m_computer->setTemperature(0, u"cpu-thermal"_s, 52069);
        m_computer->setNetwork(u"wlan0"_s, 1000, 1000, true);
        const auto activity = open();
        QTRY_VERIFY(activity->ready());
        QCOMPARE(activity->memory()->text(), u"977 MB"_s);
        QCOMPARE(activity->memory()->note(), u"of 3.8 GB"_s);
        QCOMPARE(activity->temperature()->text(), u"52 °C"_s);
        QCOMPARE(activity->temperature()->note(), u"Normal"_s);
        QVERIFY(!activity->temperature()->alarming());
        QCOMPARE(activity->processor()->note(), u"4 cores"_s);
        // Nothing happens on this computer until the test says so.
        QTRY_COMPARE(activity->processor()->text(), u"0%"_s);
        QCOMPARE(activity->network()->text(), u"↓ 0 KB/s"_s);

        m_computer->setTicks(200, 100, 1100);
        m_computer->setTemperature(0, u"cpu-thermal"_s, 83000);
        QTRY_VERIFY(activity->processor()->history().contains(50.0));
        QTRY_COMPARE(activity->temperature()->note(), u"Hot"_s);
        QVERIFY(activity->temperature()->alarming());
    }

    void withoutASensorThereIsNoTemperature()
    {
        const auto activity = open();
        QTRY_VERIFY(activity->ready());
        QVERIFY(!activity->temperature()->available());
        QVERIFY(activity->memory()->available());
    }

    // Closed or minimised it does not look.
    void looksOnlyWhileItCanBeSeen()
    {
        const auto activity = open();
        QTRY_VERIFY(activity->ready());
        activity->setWatching(false);
        QTest::qWait(100);
        QSignalSpy changed(activity->memory(), &Meter::changed);
        QTest::qWait(300);
        QCOMPARE(changed.size(), 0);
        activity->setWatching(true);
        QTRY_VERIFY(changed.size() > 1);

        m_windows.add(1, u"org.mfruitos.Processing"_s, u"Processing"_s, true);
        QTest::qWait(100);
        changed.clear();
        QTest::qWait(300);
        QCOMPARE(changed.size(), 0);
        m_windows.add(1, u"org.mfruitos.Processing"_s, u"Processing"_s, false);
        QTRY_VERIFY(changed.size() > 1);
        // Another app's window says nothing about ours.
        m_windows.add(2, u"vlc"_s, u"VLC"_s, true);
        changed.clear();
        QTRY_VERIFY(changed.size() > 1);
    }

    void showsTheDetails()
    {
        const auto activity = open();
        QTRY_COMPARE(names(*activity), QStringList{u"VLC"_s});
        Chosen *chosen = activity->chosen();
        QVERIFY(!chosen->there());
        activity->choose(key(*activity, u"VLC"_s));
        QVERIFY(chosen->there());
        QCOMPARE(chosen->name(), u"VLC"_s);
        QCOMPARE(chosen->who(), u"You"_s);
        QCOMPARE(chosen->memoryText(), u"101 MB"_s);
        // The computer runs for 1000 seconds, and VLC since the first.
        QCOMPARE(chosen->runningText(), u"16 minutes"_s);
        QCOMPARE(chosen->processes()->rowCount(), 2);
        QVERIFY(chosen->canQuit());
        QVERIFY(!chosen->hasWindow());
        m_windows.add(4, u"vlc"_s, u"A film - VLC"_s);
        QVERIFY(chosen->hasWindow());
        activity->unchoose();
        QVERIFY(!chosen->there());
        activity->choose(u"no such key"_s);
        QVERIFY(!chosen->there());
    }

    void saysWhenTheChosenOneEnds()
    {
        const auto activity = open();
        QTRY_COMPARE(names(*activity), QStringList{u"VLC"_s});
        activity->choose(key(*activity, u"VLC"_s));
        QSignalSpy ended(activity.get(), &Activity::ended);
        m_computer->endProcess(10);
        QTRY_COMPARE(activity->chosen()->processes()->rowCount(), 1);
        QCOMPARE(ended.size(), 0);
        m_computer->endProcess(11);
        QTRY_COMPARE(ended.size(), 1);
        QCOMPARE(ended.first().first().toString(), u"VLC"_s);
        QVERIFY(!activity->chosen()->there());
    }

    // Its windows are asked to close, and nothing is ended.
    void quitClosesTheWindows()
    {
        m_windows.add(3, u"org.mfruitos.Settings"_s, u"Settings"_s);
        m_windows.add(4, u"vlc"_s, u"A film - VLC"_s);
        m_windows.add(5, u"VLC"_s, u"Playlist"_s);
        const auto activity = open();
        QTRY_COMPARE(names(*activity), QStringList{u"VLC"_s});
        activity->choose(key(*activity, u"VLC"_s));
        QVERIFY(!activity->chosen()->asked());
        activity->quit();
        QVERIFY(activity->chosen()->asked());
        QCOMPARE(m_windows.closed(), (QList<int>{4, 5}));
        QTest::qWait(100);
        QCOMPARE(m_personalSystemd.killed(), QStringList());
    }

    void withoutAWindowQuitTellsItToEnd()
    {
        const auto activity = open();
        QTRY_COMPARE(names(*activity), QStringList{u"VLC"_s});
        activity->choose(key(*activity, u"VLC"_s));
        activity->quit();
        QTRY_COMPARE(m_personalSystemd.killed(), QStringList{u"app-mfruit-vlc-1f.scope all %1"_s.arg(SIGTERM)});
        QCOMPARE(m_windows.closed(), QList<int>());
    }

    // Every unit of the app, and no other.
    void forceQuitEndsTheUnits()
    {
        m_computer->setProcess({.pid = 12, .name = u"vlc"_s, .group = Groups::personal(u"app-mfruit-vlc@77.service"_s)});
        m_computer->setProcess({.pid = 13, .name = u"vlc"_s,
                                .group = Groups::personal(u"app-mfruit-vlc-9.scope"_s, u"app.slice"_s, 1001)});
        m_windows.add(4, u"vlc"_s, u"VLC"_s);
        const auto activity = open();
        QTRY_COMPARE(activity->list()->rowCount(), 2);
        int mine = 0;
        while (activity->list()->data(activity->list()->index(mine), ActivityList::WhoRole).toString() != u"You"_s)
            QVERIFY(++mine < 2);
        activity->choose(activity->list()->keyAt(mine));
        activity->forceQuit();
        QTRY_COMPARE(m_personalSystemd.killed().size(), 2);
        QStringList killed = m_personalSystemd.killed();
        killed.sort();
        QCOMPARE(killed, (QStringList{u"app-mfruit-vlc-1f.scope all %1"_s.arg(SIGKILL),
                                      u"app-mfruit-vlc@77.service all %1"_s.arg(SIGKILL)}));
        QCOMPARE(m_windows.closed(), QList<int>());
        QCOMPARE(m_systemSystemd.killed(), QStringList());
    }

    void servicesAndOthersAppsAreLeftAlone()
    {
        m_computer->setProcess({.pid = 13, .name = u"thonny"_s,
                                .group = Groups::personal(u"app-mfruit-org.thonny.Thonny-9.scope"_s, u"app.slice"_s, 1001)});
        m_windows.add(4, u"thonny"_s, u"Thonny"_s);
        const auto activity = open();
        activity->list()->setEverything(true);
        QTRY_VERIFY(names(*activity).contains(u"Thonny"_s) && names(*activity).contains(u"Network Time Service"_s));
        for (const QString &name : {u"Thonny"_s, u"Network Time Service"_s}) {
            activity->choose(key(*activity, name));
            QCOMPARE(activity->chosen()->name(), name);
            QVERIFY(!activity->chosen()->canQuit());
            activity->quit();
            activity->forceQuit();
            QVERIFY(!activity->chosen()->asked());
        }
        QTest::qWait(100);
        QCOMPARE(m_personalSystemd.killed() + m_systemSystemd.killed(), QStringList());
        QCOMPARE(m_windows.closed(), QList<int>());
    }

    void saysWhenItCannotBeEnded()
    {
        m_personalSystemd.refuse(u"Not today"_s);
        const auto activity = open();
        QTRY_COMPARE(names(*activity), QStringList{u"VLC"_s});
        QSignalSpy failed(activity.get(), &Activity::failed);
        activity->choose(key(*activity, u"VLC"_s));
        activity->forceQuit();
        QTRY_COMPARE(failed.size(), 1);
        QCOMPARE(failed.first(), (QList<QVariant>{u"VLC"_s, u"Not today"_s}));
    }

    // Asked for once, not every two seconds.
    void asksOnceForWhatItDoesNotKnow()
    {
        m_core.addApp(u"org.example.Hidden.desktop"_s, u"The Hidden One"_s, {}, false, true);
        m_computer->setProcess({.pid = 40, .name = u"x"_s, .group = Groups::personal(u"app-org.example.Hidden-1a.scope"_s)});
        m_computer->setProcess({.pid = 41, .name = u"y"_s, .group = Groups::personal(u"app-org.example.Nobody-1a.scope"_s)});
        m_computer->setProcess({.pid = 42, .name = u"strange"_s, .group = Groups::service(u"strange.service"_s)});
        const auto activity = open();
        QTRY_VERIFY(names(*activity).contains(u"The Hidden One"_s));
        QVERIFY(names(*activity).contains(u"Nobody"_s));
        QTest::qWait(300);
        QCOMPARE(m_core.asked().count(u"List"_s), 1);
        QCOMPARE(m_core.asked().count(u"org.example.Hidden.desktop"_s), 1);
        QCOMPARE(m_core.asked().count(u"org.example.Nobody.desktop"_s), 1);
        // At the start, and for the one that was not in the answer.
        QVERIFY(m_systemSystemd.asked() <= 2);

        // An app that was installed meanwhile.
        m_core.addApp(u"org.example.Nobody.desktop"_s, u"Somebody"_s);
        m_core.announce();
        QTRY_VERIFY(names(*activity).contains(u"Somebody"_s));
    }

    void findsAnAppsWindows()
    {
        Directory d;
        d.apps.insert(u"org.thonny.Thonny.desktop"_s, {u"org.thonny.Thonny.desktop"_s, u"Thonny"_s, u"thonny"_s, false, {}});
        d.apps.insert(u"code.desktop"_s, {u"code.desktop"_s, u"Visual Studio Code"_s, {}, false, u"Code - OSS"_s});
        d.apps.insert(u"vim.desktop"_s, {u"vim.desktop"_s, u"Vim"_s, {}, true, {}});
        d.apps.insert(u"zutty.desktop"_s, {u"zutty.desktop"_s, u"Command"_s, {}, false, u"Zutty"_s});
        const QList<OpenWindow> windows{{1, u"thonny"_s, u"x.py"_s, false},      {2, u"code - oss"_s, {}, false},
                                        {3, u"zutty"_s, u"Vim"_s, false},        {4, u"Zutty"_s, u"~"_s, false},
                                        {5, u"org.mfruitos.Store"_s, {}, false}, {6, {}, {}, false}};
        QCOMPARE(AppWindows::of(u"org.thonny.Thonny.desktop"_s, windows, d), QList<int>{1});
        QCOMPARE(AppWindows::of(u"code.desktop"_s, windows, d), QList<int>{2});
        // Vim's is the terminal's that has its name; the terminal keeps the rest.
        QCOMPARE(AppWindows::of(u"vim.desktop"_s, windows, d), QList<int>{3});
        QCOMPARE(AppWindows::of(u"zutty.desktop"_s, windows, d), QList<int>{4});
        // One that the directory does not have, by its desktop file's name.
        QCOMPARE(AppWindows::of(u"org.mfruitos.Store.desktop"_s, windows, d), QList<int>{5});
        QCOMPARE(AppWindows::of(u"nothing.desktop"_s, windows, d), QList<int>());
        QCOMPARE(AppWindows::of(QString(), windows, d), QList<int>());
    }
};

QTEST_GUILESS_MAIN(TestActivity)
#include "tst_activity.moc"
