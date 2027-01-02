// The windows as far as they need no compositor: which is in front on a
// screen (frontOf), what shows there (showingOn), the apps left in full screen
// (LeftFull), and the windows that come to a built-in screen (FillScreen).
#include "fillscreen.h"
#include "frontwindow.h"
#include "leftfull.h"

#include <QSettings>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QTest>

using namespace Qt::StringLiterals;

class TestWindows : public QObject
{
    Q_OBJECT

    QTemporaryDir m_home;

private Q_SLOTS:
    void initTestCase()
    {
        QVERIFY(m_home.isValid());
        QSettings::setPath(QSettings::NativeFormat, QSettings::UserScope, m_home.path());
    }

    void frontOnEachScreen()
    {
        const QString one = u"HDMI-A-1"_s, two = u"DSI-1"_s;
        QCOMPARE(frontOf({}, one), 0);
        const QList<OnScreen> windows{
            {{1, 4}, false, {one}},
            {{2, 9}, true, {one}}, // active last, but put away
            {{3, 7}, false, {two}},
            {{4, 0}, false, {two}},
        };
        QCOMPARE(frontOf(windows, one), 1);
        QCOMPARE(frontOf(windows, two), 3);
        QCOMPARE(frontOf(windows, u"HDMI-A-2"_s), 0);
        // Across both, it is in front on both.
        QCOMPARE(frontOf({{{1, 4}, false, {one}}, {{5, 6}, false, {one, two}}}, one), 5);
        // None seen active since the shell started: the newest.
        QCOMPARE(frontOf({{{1, 0}, false, {one}}, {{2, 0}, false, {one}}}, one), 2);
    }

    void comingToABuiltInScreen()
    {
        const QString monitor = u"HDMI-A-1"_s, small = u"DSI-1"_s;
        const auto builtIn = [&](const QString &screen) { return screen == small; };
        // Opened there: the compositor has seen to it, and a person who made
        // it smaller keeps it so.
        FillScreen here;
        QVERIFY(!here.cameTo({}, false, builtIn));
        QVERIFY(!here.cameTo({small}, false, builtIn));
        QVERIFY(!here.cameTo({small}, false, builtIn));

        // From the monitor, by way of nowhere, or over the edge.
        FillScreen moves;
        QVERIFY(!moves.cameTo({monitor}, false, builtIn));
        QVERIFY(!moves.cameTo({monitor, small}, false, builtIn));
        QVERIFY(!moves.cameTo({}, false, builtIn));
        QVERIFY(moves.cameTo({small}, false, builtIn));
        QVERIFY(!moves.cameTo({small}, false, builtIn));
        // And the next time again.
        QVERIFY(!moves.cameTo({monitor}, false, builtIn));
        QVERIFY(moves.cameTo({small}, false, builtIn));

        // Put away: once it is back.
        FillScreen away;
        QVERIFY(!away.cameTo({monitor}, true, builtIn));
        QVERIFY(!away.cameTo({small}, true, builtIn));
        QVERIFY(away.elsewhere);
        QVERIFY(away.cameTo({small}, false, builtIn));
    }

    // The dock on one screen does not go by what is on the other.
    void showingOnEachScreen()
    {
        const QString one = u"HDMI-A-1"_s, two = u"DSI-1"_s;
        QCOMPARE(showingOn({}, one), ShowsNothing);
        const OnScreen full{{1, 4}, false, {two}, true};
        const OnScreen window{{2, 5}, false, {one}};
        const OnScreen away{{3, 6}, true, {one}, true};
        QCOMPARE(showingOn({full}, one), ShowsNothing);
        QCOMPARE(showingOn({full}, two), ShowsFull);
        QCOMPARE(showingOn({full, window, away}, one), ShowsWindows);
        QCOMPARE(showingOn({window, full}, two), ShowsFull);
        QCOMPARE(showingOn({away}, one), ShowsNothing);
        // A window partly on each.
        const OnScreen across{{4, 7}, false, {one, two}};
        QCOMPARE(showingOn({across}, one), ShowsWindows);
        QCOMPARE(showingOn({across}, two), ShowsWindows);
        // Of which the screen is not known yet: it may be on any.
        const OnScreen fresh{{5, 8}, false, {}, true};
        QCOMPARE(showingOn({fresh}, one), ShowsFull);
        QCOMPARE(showingOn({fresh}, two), ShowsFull);
    }

    void leftInFullScreen()
    {
        {
            LeftFull left;
            QVERIFY(!left.has(u"thonny"_s));
            left.note(u"thonny"_s, true);
            left.note(u"chromium"_s, true);
            left.note(QString(), true);
            QVERIFY(left.has(u"thonny"_s) && left.has(u"chromium"_s) && !left.has(QString()));
            left.note(u"thonny"_s, false);
            QVERIFY(!left.has(u"thonny"_s));
        }
        // Kept, and there is an end to them: the oldest go.
        LeftFull left;
        QVERIFY(left.has(u"chromium"_s) && !left.has(u"thonny"_s));
        for (int i = 0; i < 100; ++i)
            left.note(u"app%1"_s.arg(i), true);
        QVERIFY(left.has(u"app99"_s) && left.has(u"app0"_s) && !left.has(u"chromium"_s));
        QCOMPARE(LeftFull().has(u"app0"_s), true);
    }

    // A file that cannot be written: it still knows, until it ends.
    void cannotBeKept()
    {
        QSettings::setPath(QSettings::NativeFormat, QSettings::UserScope, u"/proc/none"_s);
        LeftFull left;
        left.note(u"thonny"_s, true);
        QVERIFY(left.has(u"thonny"_s));
        QSettings::setPath(QSettings::NativeFormat, QSettings::UserScope, m_home.path());
    }
};

QTEST_GUILESS_MAIN(TestWindows)
#include "tst_windows.moc"
