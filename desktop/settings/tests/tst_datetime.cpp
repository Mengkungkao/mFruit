// The Date & Time page's own decisions, the time zones to choose from, the
// state of the clock, and mfruitos-system's clock against a stand-in on a
// private bus (python3-dbusmock; skipped without it).
#include "clockstate.h"
#include "mockbus.h"
#include "systemsettings.h"
#include "timezones.h"

#include <QFile>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>
#include <QTimeZone>

using namespace Qt::StringLiterals;

class TestDateTime : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void initTestCase()
    {
        MockBus::isolate();
        write(u"iso3166.tab"_s, "# ISO 3166\nAR\tArgentina\nAU\tAustralia\nIN\tIndia\nSE\tSweden\nUS\tUnited States\n"
                                "AX\t\xc3\x85land Islands\n");
        write(u"zone.tab"_s, "# comment\n"
                             "AR\t-3436-05827\tAmerica/Argentina/Buenos_Aires\tBuenos Aires (BA, CF)\n"
                             "AU\t-3352+15113\tAustralia/Sydney\tNew South Wales (most areas)\n"
                             "IN\t+2232+08822\tAsia/Kolkata\n"
                             "SE\t+5920+01803\tEurope/Stockholm\n"
                             "US\t+411745-0863730\tAmerica/Indiana/Knox\tCentral (IN: Starke)\n"
                             "US\t+340308-1181434\tAmerica/Los_Angeles\tPacific\n"
                             "broken line\n");
        m_zones.setFolder(m_dir.path());
    }

    // By city, a zone's own name ahead of a state's or a country's.
    void places()
    {
        QStringList cities;
        for (const QVariant &place : m_zones.matching({}))
            cities.append(place.toMap()[u"city"_s].toString());
        QCOMPARE(cities, QStringList({u"Buenos Aires"_s, u"Knox"_s, u"Kolkata"_s, u"Los Angeles"_s, u"Stockholm"_s,
                                      u"Sydney"_s, u"UTC"_s}));

        const QVariantMap knox = m_zones.place(u"America/Indiana/Knox"_s);
        QCOMPARE(knox[u"id"_s], u"America/Indiana/Knox"_s);
        QCOMPARE(knox[u"city"_s], u"Knox"_s);
        QCOMPARE(knox[u"country"_s], u"Indiana, United States"_s);
        // Not "Argentina, Argentina".
        QCOMPARE(m_zones.place(u"America/Argentina/Buenos_Aires"_s)[u"country"_s], u"Argentina"_s);
        QCOMPARE(m_zones.place(u"Etc/UTC"_s)[u"city"_s], u"UTC"_s);
        QCOMPARE(m_zones.place(u"Etc/UTC"_s)[u"country"_s], u"Coordinated Universal Time"_s);
        // One the list does not have still has a name.
        QCOMPARE(m_zones.place(u"Asia/Ho_Chi_Minh"_s)[u"city"_s], u"Ho Chi Minh"_s);
        QCOMPARE(m_zones.place(u"Asia/Ho_Chi_Minh"_s)[u"country"_s], QString());
        QVERIFY(m_zones.place({}).isEmpty());
    }

    void search_data()
    {
        QTest::addColumn<QString>("query");
        QTest::addColumn<QStringList>("cities");
        QTest::newRow("a city") << u"syd"_s << QStringList(u"Sydney"_s);
        QTest::newRow("two words") << u"los an"_s << QStringList(u"Los Angeles"_s);
        // The country itself before a state that starts with its name: Enter
        // takes the first.
        QTest::newRow("a country") << u"India"_s << QStringList({u"Kolkata"_s, u"Knox"_s});
        QTest::newRow("a country's other name") << u"united states of"_s << QStringList({u"Knox"_s, u"Los Angeles"_s});
        QTest::newRow("a state") << u"indiana"_s << QStringList(u"Knox"_s);
        QTest::newRow("a city and its country") << u"stockholm sweden"_s << QStringList(u"Stockholm"_s);
        QTest::newRow("the tz database's name") << u"Europe/Stockholm"_s << QStringList(u"Stockholm"_s);
        QTest::newRow("utc") << u"utc"_s << QStringList(u"UTC"_s);
        QTest::newRow("gmt") << u"gmt"_s << QStringList(u"UTC"_s);
        QTest::newRow("nothing") << u"atlantis"_s << QStringList();
    }

    void search()
    {
        QFETCH(QString, query);
        QStringList cities;
        for (const QVariant &place : m_zones.matching(query))
            cities.append(place.toMap()[u"city"_s].toString());
        QTEST(cities, "cities");
    }

    void offsetText_data()
    {
        QTest::addColumn<int>("seconds");
        QTest::addColumn<QString>("text");
        QTest::newRow("none") << 0 << u"GMT"_s;
        QTest::newRow("east") << 11 * 3600 << u"GMT+11"_s;
        QTest::newRow("half") << 5 * 3600 + 1800 << u"GMT+5:30"_s;
        QTest::newRow("quarter") << 5 * 3600 + 2700 << u"GMT+5:45"_s;
        QTest::newRow("west") << -(3 * 3600 + 1800) << u"GMT\u22123:30"_s;
    }

    void offsetText()
    {
        QFETCH(int, seconds);
        QTEST(TimeZones::offsetText(seconds), "text");
    }

    // Summer and winter: by the day it is.
    void timeThere()
    {
        const QDateTime winter(QDate(2026, 6, 26), QTime(0, 0), QTimeZone::utc());
        const QDateTime summer(QDate(2026, 12, 26), QTime(0, 0), QTimeZone::utc());
        QCOMPARE(m_zones.offset(u"Australia/Sydney"_s, winter), u"GMT+10"_s);
        QCOMPARE(m_zones.offset(u"Australia/Sydney"_s, summer), u"GMT+11"_s);
        QCOMPARE(m_zones.offset(u"Etc/UTC"_s, summer), u"GMT"_s);
        QCOMPARE(m_zones.time(u"Australia/Sydney"_s, summer, u"HH:mm"_s), u"11:00"_s);
        QCOMPARE(m_zones.time(u"Asia/Kolkata"_s, summer, u"HH:mm"_s), u"05:30"_s);
        QCOMPARE(m_zones.offset(u"No/Such"_s, summer), QString());
        QCOMPARE(m_zones.time(u"No/Such"_s, summer, u"HH:mm"_s), QString());
    }

    // Every zone the computer's own tz database lists has a time.
    void systemZones()
    {
        TimeZones zones;
        const QVariantList places = zones.matching({});
        if (places.size() < 2)
            QSKIP("no tz database here");
        QVERIFY(places.size() > 300);
        const QDateTime now = QDateTime::currentDateTime();
        for (const QVariant &place : places) {
            const QVariantMap map = place.toMap();
            QVERIFY2(!zones.offset(map[u"id"_s].toString(), now).isEmpty(), qPrintable(map[u"id"_s].toString()));
            QVERIFY(!map[u"city"_s].toString().isEmpty() && !map[u"country"_s].toString().isEmpty());
        }
    }

    // The clock is right when the kernel's error is small enough, as
    // timedatectl reads it.
    void synchronised()
    {
        QVERIFY(ClockState::isSynchronised(500'000));
        QVERIFY(!ClockState::isSynchronised(16'000'000));
    }

    // Looked at every second while the page shows it, and not otherwise.
    void follows()
    {
        long error = 16'000'000;
        ClockState state([&error] { return error; }, m_dir.path());
        QVERIFY(!state.synchronised());
        QSignalSpy changed(&state, &ClockState::synchronisedChanged);
        error = 2'000;
        QTest::qWait(1200);
        QCOMPARE(changed.count(), 0);
        state.setActive(true);
        QCOMPARE(changed.count(), 1);
        QVERIFY(state.synchronised());
        error = 16'000'000;
        QTRY_VERIFY(!state.synchronised());
        QCOMPARE(changed.count(), 2);
    }

    // A clock with a battery is a device in /sys/class/rtc.
    void keepsTime()
    {
        const auto right = [] { return 0L; };
        QVERIFY(!ClockState(right, m_dir.filePath(u"none"_s)).keepsTime());
        QTemporaryDir devices;
        QVERIFY(!ClockState(right, devices.path()).keepsTime());
        QVERIFY(QDir(devices.path()).mkdir(u"rtc0"_s));
        QVERIFY(ClockState(right, devices.path()).keepsTime());
    }

    void setTime()
    {
        if (!MockBus::available())
            QSKIP("needs dbus-daemon and python3-dbusmock");
        MockBus mock;
        QVERIFY2(mock.start(), qPrintable(mock.why()));
        mock.configureSystem({{u"timezone"_s, u"Europe/London"_s}, {u"networkTime"_s, false}});
        SystemSettings system;
        QTRY_VERIFY(system.available());
        QCOMPARE(system.values()[u"networkTime"_s], QVariant(false));
        QSignalSpy done(&system, &SystemSettings::done);
        QSignalSpy failed(&system, &SystemSettings::failed);

        const QDateTime time(QDate(2026, 12, 26), QTime(9, 30), QTimeZone::utc());
        system.setTime(time);
        QCOMPARE(system.busy(), QStringList(u"time"_s));
        QTRY_COMPARE(done.count(), 1);
        QVERIFY(system.busy().isEmpty());
        QCOMPARE(done[0][0], u"time"_s);
        const QVariantList calls = mock.systemCalls(u"SetTime"_s);
        QCOMPARE(calls.size(), 1);
        QCOMPARE(calls[0].toList()[0].toLongLong(), time.toMSecsSinceEpoch() * 1000);

        // Whether it sets itself is a setting like the others.
        system.set(u"networkTime"_s, true);
        QTRY_COMPARE(done.count(), 2);
        QCOMPARE(system.values()[u"networkTime"_s], QVariant(true));

        mock.configureSystem({{u"networkTime"_s, false}}, true);
        system.setTime(time);
        QTRY_COMPARE(failed.count(), 1);
        QCOMPARE(failed[0][0], u"time"_s);
        QCOMPARE(failed[0][1], u"Only an administrator can change this."_s);
        QCOMPARE(failed[0][2], QVariant(true));
    }

private:
    void write(const QString &name, const QByteArray &text)
    {
        QFile file(m_dir.filePath(name));
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.write(text);
    }

    QTemporaryDir m_dir;
    TimeZones m_zones;
};

QTEST_GUILESS_MAIN(TestDateTime)
#include "tst_datetime.moc"
