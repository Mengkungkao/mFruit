// What a sensor said in the last minute, and the lines it makes.
#include "history.h"

#include <QTest>

#include <cmath>

using Lines = QList<QPolygonF>;

class TestHistory : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void nothingYet()
    {
        History history;
        QVERIFY(history.lines(0, 600, 100, 0, 1).isEmpty());
        history.add(5000, {1});
        QVERIFY(history.lines(0, 600, 100, 0, 1).isEmpty());
        QVERIFY(history.lines(3, 600, 100, 0, 1).isEmpty());
        QCOMPARE(history.range({3}, 2), QPointF(-1, 1));
    }

    void newestAtTheRight()
    {
        History history;
        history.add(0, {0, 5});
        history.add(1000, {10, 5});
        const Lines lines = history.lines(0, 600, 102, 0, 10);
        QCOMPARE(lines.size(), 1);
        // Half of the line's width stays inside.
        QCOMPARE(lines.first(), QPolygonF({{590, 101}, {600, 1}}));
        QCOMPARE(history.lines(1, 600, 102, 0, 10).first().last().y(), 51.0);
    }

    void aMinute()
    {
        History history;
        for (int second = 0; second <= 100; ++second)
            history.add(second * 1000, {double(second)});
        QCOMPARE(history.size(), 61);
        QCOMPARE(history.lines(0, 600, 100, 0, 100).first().first().x(), 0.0);
        history.clear();
        QCOMPARE(history.size(), 0);
    }

    // While it was stopped or away, nothing was measured.
    void aGap()
    {
        History history;
        for (int ms : {0, 1000, 2000, 20000, 21000})
            history.add(ms, {1});
        const Lines lines = history.lines(0, 600, 100, 0, 2);
        QCOMPARE(lines.size(), 2);
        QCOMPARE(lines.first().size(), 3);
        QCOMPARE(lines.last().size(), 2);
    }

    void extent()
    {
        History history;
        QVERIFY(std::isnan(history.extent(0).x()));
        for (double value : {3.0, -1.0, 2.0})
            history.add(0, {value});
        QCOMPARE(history.extent(0), QPointF(-1, 3));
        QVERIFY(std::isnan(history.extent(1).y()));
    }

    // Up is up, and a pause does not draw a line across.
    void trace()
    {
        History history;
        QVERIFY(history.trace(0, 1, 100, 50, {0, 10}, {0, 10}).isEmpty());
        history.add(0, {0, 0});
        history.add(1000, {5, 10});
        history.add(9000, {20, 5});
        const QVariantList lines = history.trace(0, 1, 100, 50, {0, 10}, {0, 10});
        QCOMPARE(lines.size(), 2);
        QCOMPARE(lines.first().toList(), (QVariantList{QPointF(0, 50), QPointF(50, 0)}));
        // What is outside stays at the edge.
        QCOMPARE(lines.last().toList(), (QVariantList{QPointF(100, 25)}));
        QVERIFY(history.trace(0, 2, 100, 50, {0, 10}, {0, 10}).isEmpty());
    }

    // Noise in the last digit is not a mountain.
    void range()
    {
        History history;
        history.add(0, {21.0, -5});
        history.add(1000, {21.1, 5});
        QPointF range = history.range({0}, 2);
        QCOMPARE(range.x(), 20.05);
        QCOMPARE(range.y(), 22.05);
        range = history.range({0, 1}, 2);
        QVERIFY(range.x() < -5 && range.x() > -9);
        QVERIFY(range.y() > 21.1 && range.y() < 25);
    }
};

QTEST_APPLESS_MAIN(TestHistory)

#include "tst_history.moc"
