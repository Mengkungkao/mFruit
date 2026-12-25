// The clock the shell and Settings show (desktop/common/wallclock): the time
// to the minute, following a change of the clock or the time zone at once,
// and the 12- or 24-hour format. A folder of the test's own stands for /etc,
// an eventfd for the kernel's timer, and GNOME's settings are in memory.
#include "wallclock.h"

#include <QFile>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>

#include <sys/eventfd.h>
#include <unistd.h>

using namespace Qt::StringLiterals;

class TestClock : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void initTestCase()
    {
        qputenv("GSETTINGS_BACKEND", "memory");
        qputenv("GSETTINGS_SCHEMA_DIR", TEST_SCHEMAS);
    }

    void format_data()
    {
        QTest::addColumn<QString>("regional");
        QTest::addColumn<QString>("asIs");
        QTest::addColumn<QString>("twelve");
        QTest::addColumn<QString>("twentyFour");
        QTest::newRow("Britain") << u"HH:mm"_s << u"HH:mm"_s << u"h:mm AP"_s << u"HH:mm"_s;
        QTest::newRow("Australia") << u"h:mm ap"_s << u"h:mm ap"_s << u"h:mm ap"_s << u"HH:mm"_s;
        QTest::newRow("America, a narrow space") << u"h:mm\u202fAP"_s << u"h:mm\u202fAP"_s << u"h:mm\u202fAP"_s
                                                 << u"HH:mm"_s;
        QTest::newRow("Japan") << u"H:mm"_s << u"H:mm"_s << u"h:mm AP"_s << u"H:mm"_s;
        QTest::newRow("Taiwan, in front") << u"APh:mm"_s << u"APh:mm"_s << u"APh:mm"_s << u"HH:mm"_s;
        QTest::newRow("Canada, words in it") << u"HH 'h' mm"_s << u"HH 'h' mm"_s << u"h 'h' mm AP"_s
                                             << u"HH 'h' mm"_s;
        QTest::newRow("Finland, dots") << u"H.mm"_s << u"H.mm"_s << u"h.mm AP"_s << u"H.mm"_s;
        QTest::newRow("seconds") << u"HH:mm:ss"_s << u"HH:mm"_s << u"h:mm AP"_s << u"HH:mm"_s;
        QTest::newRow("Bulgaria, a word after") << u"H:mm 'ч'."_s << u"H:mm 'ч'."_s << u"h:mm 'ч'. AP"_s
                                                << u"H:mm 'ч'."_s;
    }

    void format()
    {
        QFETCH(QString, regional);
        QTEST(WallClock::format(regional, std::nullopt), "asIs");
        QTEST(WallClock::format(regional, false), "twelve");
        QTEST(WallClock::format(regional, true), "twentyFour");
    }

    void nextMinute()
    {
        QCOMPARE(WallClock::nextMinute(0), 60'000);
        QCOMPARE(WallClock::nextMinute(59'999), 60'000);
        QCOMPARE(WallClock::nextMinute(60'000), 120'000);
        // Before 1970, as a computer with no battery for its clock may start.
        QCOMPARE(WallClock::nextMinute(-1), 0);
    }

    // Until it is chosen, the region's format; then the choice, however it
    // was made, at once.
    void twentyFourHour()
    {
        QLocale::setDefault(QLocale(QLocale::English, QLocale::UnitedStates));
        WallClock clock;
        QVERIFY(clock.canChooseFormat());
        QVERIFY(!clock.twentyFourHour());
        QVERIFY2(clock.timeFormat().contains(u"ap"_s, Qt::CaseInsensitive), qPrintable(clock.timeFormat()));

        QSignalSpy changed(&clock, &WallClock::timeFormatChanged);
        clock.setTwentyFourHour(true);
        QTRY_VERIFY(clock.twentyFourHour());
        QCOMPARE(clock.timeFormat(), u"HH:mm"_s);
        QVERIFY(changed.count() >= 1);

        // Another program's clock, such as the shell's, follows.
        WallClock other;
        QVERIFY(other.twentyFourHour());
        other.setTwentyFourHour(false);
        QTRY_VERIFY(!clock.twentyFourHour());
        QVERIFY(clock.timeFormat().contains(u"ap"_s, Qt::CaseInsensitive));
    }

    // The region's own 24-hour format counts as one.
    void regionWithTwentyFour()
    {
        QLocale::setDefault(QLocale(QLocale::German, QLocale::Germany));
        WallClock clock;
        clock.setTwentyFourHour(true);
        QTRY_VERIFY(clock.twentyFourHour());
        QCOMPARE(clock.timeFormat(), u"HH:mm"_s);
    }

    // The kernel wakes it each minute and when the clock is set: it reads the
    // time again.
    void timerWakes()
    {
        const int timer = eventfd(0, EFD_CLOEXEC | EFD_NONBLOCK);
        QVERIFY(timer >= 0);
        WallClock clock(m_dir.filePath(u"none"_s), timer);
        QSignalSpy changed(&clock, &WallClock::nowChanged);
        const QDateTime before = clock.now();
        QTest::qWait(20);
        QCOMPARE(changed.count(), 0);
        const quint64 one = 1;
        QCOMPARE(write(timer, &one, sizeof one), ssize_t(sizeof one));
        QTRY_COMPARE(changed.count(), 1);
        QVERIFY(clock.now() > before);
        QVERIFY(qAbs(clock.now().msecsTo(QDateTime::currentDateTime())) < 1000);
        // Once for each: it has taken the wake.
        QTest::qWait(50);
        QCOMPARE(changed.count(), 1);
    }

    // The kernel's own timer takes what the clock asks of it.
    void realTimer()
    {
        QTest::failOnWarning();
        WallClock clock;
        QVERIFY(clock.ticking());
    }

    // timedatectl puts a new link in place of the old; raspi-config takes the
    // old one away first.
    void zone()
    {
        const QString link = m_dir.filePath(u"localtime"_s);
        QVERIFY(QFile::link(u"/usr/share/zoneinfo/Europe/London"_s, link));
        WallClock clock(link, -1);
        QCOMPARE(clock.zone(), u"Europe/London"_s);
        QSignalSpy changed(&clock, &WallClock::zoneChanged);
        QSignalSpy now(&clock, &WallClock::nowChanged);

        const QString next = m_dir.filePath(u".localtime.new"_s);
        QVERIFY(QFile::link(u"../usr/share/zoneinfo/Asia/Kolkata"_s, next));
        QCOMPARE(::rename(QFile::encodeName(next).constData(), QFile::encodeName(link).constData()), 0);
        QTRY_COMPARE(clock.zone(), u"Asia/Kolkata"_s);
        QCOMPARE(changed.count(), 1);
        // The same moment, another time to show: what shows it must look again.
        QVERIFY(now.count() >= 1);

        QVERIFY(QFile::remove(link));
        QTest::qWait(50);
        QCOMPARE(clock.zone(), u"Asia/Kolkata"_s);
        QVERIFY(QFile::link(u"/usr/share/zoneinfo/America/Argentina/Buenos_Aires"_s, link));
        QTRY_COMPARE(clock.zone(), u"America/Argentina/Buenos_Aires"_s);

        // Other files there are no matter.
        changed.clear();
        QFile file(m_dir.filePath(u"hosts"_s));
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.close();
        QTest::qWait(50);
        QCOMPARE(changed.count(), 0);
    }

private:
    QTemporaryDir m_dir;
};

QTEST_GUILESS_MAIN(TestClock)
#include "tst_clock.moc"
