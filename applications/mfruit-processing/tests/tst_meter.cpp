// The figures at the top.
#include "meter.h"

#include <QSignalSpy>
#include <QTest>

using namespace Qt::StringLiterals;

class TestMeter : public QObject
{
    Q_OBJECT

private:
    static QString words(double value) { return QString::number(value) + u'%'; }

private Q_SLOTS:
    void keepsTwoMinutes()
    {
        Meter meter(0, 100, false, words);
        QSignalSpy changed(&meter, &Meter::changed);
        for (int i = 1; i <= 70; ++i)
            meter.add(i, u"4 cores"_s);
        QCOMPARE(changed.size(), 70);
        QCOMPARE(meter.text(), u"70%"_s);
        QCOMPARE(meter.note(), u"4 cores"_s);
        QCOMPARE(meter.history().size(), 60);
        QCOMPARE(meter.history().first(), 11.0);
        QCOMPARE(meter.wordsAt(0), u"70%"_s);
        QCOMPARE(meter.wordsAt(59), u"11%"_s);
        QCOMPARE(meter.wordsAt(60), QString());
        QCOMPARE(meter.wordsAt(-1), QString());
        meter.clear();
        QVERIFY(meter.history().isEmpty());
    }

    void theTopGrowsWhenItMay()
    {
        Meter fixed(0, 100, false, words);
        fixed.add(150, {});
        QCOMPARE(fixed.top(), 100.0);
        Meter growing(0, 100, true, words);
        growing.add(40, {});
        QCOMPARE(growing.top(), 100.0);
        growing.add(150, {});
        QVERIFY(growing.top() >= 150.0 && growing.top() < 200.0);
        for (int i = 0; i < 60; ++i)
            growing.add(1, {});
        QCOMPARE(growing.top(), 100.0);
    }

    void canSayMoreThanTheValue()
    {
        Meter meter(0, 1, true, words);
        meter.add(3, u"down 2"_s, u"up 1"_s);
        QCOMPARE(meter.text(), u"down 2"_s);
        QCOMPARE(meter.note(), u"up 1"_s);
        QCOMPARE(meter.wordsAt(0), u"3%"_s);
    }

    void alarms()
    {
        Meter meter(30, 90, false, words);
        meter.add(85, u"Hot"_s, true);
        QVERIFY(meter.alarming());
        meter.add(60, u"Normal"_s);
        QVERIFY(!meter.alarming());
    }

    void aComputerCanBeWithoutIt()
    {
        Meter meter(30, 90, false, words);
        QVERIFY(meter.available());
        meter.setUnavailable();
        QVERIFY(!meter.available());
        meter.add(50, {});
        QVERIFY(meter.available());
    }
};

QTEST_GUILESS_MAIN(TestMeter)
#include "tst_meter.moc"
