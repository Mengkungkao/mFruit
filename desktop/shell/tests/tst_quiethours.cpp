// Do Not Disturb by the clock (QuietHours), at times of the test's own and
// against GNOME's settings in memory.
#include "notificationchoices.h"
#include "quiethours.h"

#include <QFile>
#include <QTemporaryDir>
#include <QTest>

#include <memory>

using namespace Qt::StringLiterals;

class TestQuietHours : public QObject
{
    Q_OBJECT

private:
    QTemporaryDir m_root;
    NotificationChoices m_choices;
    std::unique_ptr<QuietHours> m_hours;
    QDateTime m_now;

    QString state() const { return m_root.filePath(u"shell.ini"_s); }

    static QDateTime at(const char *text) { return QDateTime::fromString(QString::fromLatin1(text), u"yyyy-MM-dd HH:mm"_s); }

    // As when the shell starts.
    void start(const char *time)
    {
        // One at a time, as there is one shell.
        m_hours.reset();
        m_now = at(time);
        m_hours = std::make_unique<QuietHours>(&m_choices, state(), nullptr, [this] { return m_now; });
    }

    void goTo(const char *time)
    {
        m_now = at(time);
        m_hours->look();
    }

private Q_SLOTS:
    void init()
    {
        m_hours.reset();
        QFile::remove(state());
        m_choices.setDoNotDisturb(false);
        m_choices.setQuietFrom(22 * 60);
        m_choices.setQuietTo(7 * 60);
        m_choices.setQuietHours(true);
    }

    void cleanup()
    {
        m_hours.reset();
        m_choices.setQuietHours(false);
        m_choices.setDoNotDisturb(false);
    }

    void lastOne_data()
    {
        QTest::addColumn<QString>("now");
        QTest::addColumn<int>("from");
        QTest::addColumn<int>("to");
        QTest::addColumn<bool>("starts");
        QTest::addColumn<QString>("text");
        const int ten = 22 * 60, seven = 7 * 60;
        QTest::newRow("evening") << u"2027-01-02 22:30"_s << ten << seven << true << u"2027-01-02T22:00"_s;
        QTest::newRow("past midnight") << u"2027-01-03 03:00"_s << ten << seven << true << u"2027-01-02T22:00"_s;
        QTest::newRow("the first minute") << u"2027-01-02 22:00"_s << ten << seven << true << u"2027-01-02T22:00"_s;
        QTest::newRow("the last minute") << u"2027-01-03 06:59"_s << ten << seven << true << u"2027-01-02T22:00"_s;
        QTest::newRow("the end") << u"2027-01-03 07:00"_s << ten << seven << false << u"2027-01-03T07:00"_s;
        QTest::newRow("by day") << u"2027-01-03 15:00"_s << ten << seven << false << u"2027-01-03T07:00"_s;
        QTest::newRow("within a day") << u"2027-01-03 13:30"_s << 13 * 60 << 14 * 60 << true << u"2027-01-03T13:00"_s;
        QTest::newRow("before them") << u"2027-01-03 09:00"_s << 13 * 60 << 14 * 60 << false << u"2027-01-02T14:00"_s;
        QTest::newRow("at midnight") << u"2027-01-03 00:00"_s << 0 << seven << true << u"2027-01-03T00:00"_s;
    }

    void lastOne()
    {
        QFETCH(QString, now);
        QFETCH(int, from);
        QFETCH(int, to);
        const QuietHours::Edge edge = QuietHours::last(at(now.toLatin1()), from, to);
        QTEST(edge.starts, "starts");
        QTEST(edge.text, "text");
    }

    void aNight()
    {
        start("2027-01-02 21:59");
        QCOMPARE(m_choices.doNotDisturb(), false);
        goTo("2027-01-02 22:00");
        QCOMPARE(m_choices.doNotDisturb(), true);
        goTo("2027-01-03 06:59");
        QCOMPARE(m_choices.doNotDisturb(), true);
        goTo("2027-01-03 07:00");
        QCOMPARE(m_choices.doNotDisturb(), false);
        goTo("2027-01-03 22:00");
        QCOMPARE(m_choices.doNotDisturb(), true);
    }

    void switchedOffDuringThem()
    {
        start("2027-01-02 22:00");
        m_choices.setDoNotDisturb(false);
        goTo("2027-01-02 23:00");
        QCOMPARE(m_choices.doNotDisturb(), false);
        // After a restart too.
        start("2027-01-02 23:30");
        QCOMPARE(m_choices.doNotDisturb(), false);
        // And on again the next evening.
        goTo("2027-01-03 07:00");
        QCOMPARE(m_choices.doNotDisturb(), false);
        goTo("2027-01-03 22:00");
        QCOMPARE(m_choices.doNotDisturb(), true);
    }

    void onBeforeThem()
    {
        // Who turned it on for longer keeps it on.
        start("2027-01-02 20:00");
        m_choices.setDoNotDisturb(true);
        goTo("2027-01-02 22:00");
        goTo("2027-01-03 07:00");
        QCOMPARE(m_choices.doNotDisturb(), true);
    }

    void onAgainDuringThem()
    {
        start("2027-01-02 22:00");
        m_choices.setDoNotDisturb(false);
        m_choices.setDoNotDisturb(true);
        goTo("2027-01-03 07:00");
        QCOMPARE(m_choices.doNotDisturb(), false);
    }

    void onByDay()
    {
        start("2027-01-03 12:00");
        m_choices.setDoNotDisturb(true);
        goTo("2027-01-03 12:01");
        QCOMPARE(m_choices.doNotDisturb(), true);
    }

    void wasOff()
    {
        // Off at the start, on during the hours.
        start("2027-01-02 21:00");
        start("2027-01-02 23:00");
        QCOMPARE(m_choices.doNotDisturb(), true);
        // Off at the end.
        start("2027-01-03 09:00");
        QCOMPARE(m_choices.doNotDisturb(), false);
        // Off for whole nights.
        start("2027-01-06 12:00");
        QCOMPARE(m_choices.doNotDisturb(), false);
    }

    void theClockWasWrong()
    {
        // It starts where it was left, in the evening, until the network
        // sets it.
        start("2027-01-02 21:00");
        goTo("2027-01-03 10:00");
        QCOMPARE(m_choices.doNotDisturb(), false);
        start("2027-01-03 10:01");
        goTo("2027-01-03 23:00");
        QCOMPARE(m_choices.doNotDisturb(), true);
        // And back.
        goTo("2027-01-03 21:00");
        QCOMPARE(m_choices.doNotDisturb(), false);
    }

    void switchedOnDuringThem()
    {
        m_choices.setQuietHours(false);
        start("2027-01-02 23:00");
        QCOMPARE(m_choices.doNotDisturb(), false);
        m_choices.setQuietHours(true);
        QTRY_COMPARE(m_choices.doNotDisturb(), true);
        // What they turned on goes with them.
        m_choices.setQuietHours(false);
        QTRY_COMPARE(m_choices.doNotDisturb(), false);
    }

    void switchedOffWithItOn()
    {
        // What the person turned on stays.
        start("2027-01-02 20:00");
        m_choices.setDoNotDisturb(true);
        goTo("2027-01-02 23:00");
        m_choices.setQuietHours(false);
        m_hours->look();
        QCOMPARE(m_choices.doNotDisturb(), true);
    }

    void otherTimes()
    {
        start("2027-01-02 21:30");
        m_choices.setQuietFrom(21 * 60);
        QTRY_COMPARE(m_choices.doNotDisturb(), true);
        // A later end: still on. An earlier start of the same night too.
        m_choices.setQuietTo(8 * 60);
        m_choices.setQuietFrom(20 * 60);
        m_hours->look();
        QCOMPARE(m_choices.doNotDisturb(), true);
        // They have not begun yet.
        m_choices.setQuietFrom(23 * 60);
        QTRY_COMPARE(m_choices.doNotDisturb(), false);
    }

    void theSameTimes()
    {
        m_choices.setQuietTo(22 * 60);
        start("2027-01-02 21:00");
        goTo("2027-01-02 22:00");
        goTo("2027-01-02 23:00");
        QCOMPARE(m_choices.doNotDisturb(), false);
    }
};

int main(int argc, char **argv)
{
    // GNOME's settings as the tests have them, in memory: nobody's own.
    qputenv("GSETTINGS_SCHEMA_DIR", TEST_SCHEMAS);
    qputenv("GSETTINGS_BACKEND", "memory");
    QCoreApplication app(argc, argv);
    TestQuietHours test;
    return QTest::qExec(&test, argc, argv);
}

#include "tst_quiethours.moc"
