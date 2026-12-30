// The list: its order, what is in it, and that a row stays a row.
#include "activitylist.h"

#include <QAbstractItemModelTester>
#include <QSignalSpy>
#include <QTest>

using namespace Qt::StringLiterals;

namespace {

Entry entry(const QString &name, double cpu, quint64 megabytes, Entry::Kind kind = Entry::App, const QString &who = u"You"_s)
{
    Entry e;
    e.key = u"key-"_s + name;
    e.name = name;
    e.cpu = cpu;
    e.memory = megabytes * 1024 * 1024;
    e.kind = kind;
    e.who = who;
    e.processes = {{e.key, 7, name.toLower() + u"-program"_s, cpu, e.memory}};
    return e;
}

QList<Entry> some()
{
    return {entry(u"Thonny"_s, 2, 80), entry(u"Chromium"_s, 12, 640), entry(u"Settings"_s, 0, 120),
            entry(u"Sound"_s, 30, 9, Entry::Background), entry(u"Wi-Fi"_s, 0.5, 6, Entry::Background, u"System"_s)};
}

QStringList names(const ActivityList &list)
{
    QStringList names;
    for (int row = 0; row < list.rowCount(); ++row)
        names << list.data(list.index(row), ActivityList::NameRole).toString();
    return names;
}

} // namespace

class TestActivityList : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void theBusiestAppsFirst()
    {
        ActivityList list;
        QAbstractItemModelTester tester(&list, QAbstractItemModelTester::FailureReportingMode::QtTest);
        list.update(some());
        QCOMPARE(names(list), (QStringList{u"Chromium"_s, u"Thonny"_s, u"Settings"_s}));
        QCOMPARE(list.data(list.index(0), ActivityList::CpuTextRole).toString(), u"12%"_s);
        QCOMPARE(list.data(list.index(0), ActivityList::MemoryTextRole).toString(), u"640 MB"_s);
        QCOMPARE(list.data(list.index(0), ActivityList::WhoRole).toString(), u"You"_s);
        QVERIFY(list.data(list.index(0), ActivityList::BusyRole).toBool());
        QVERIFY(!list.data(list.index(2), ActivityList::BusyRole).toBool());
    }

    void everythingHasTheServicesToo()
    {
        ActivityList list;
        QAbstractItemModelTester tester(&list, QAbstractItemModelTester::FailureReportingMode::QtTest);
        list.update(some());
        QCOMPARE(list.others(), 0);
        list.setEverything(true);
        QCOMPARE(names(list), (QStringList{u"Sound"_s, u"Chromium"_s, u"Thonny"_s, u"Wi-Fi"_s, u"Settings"_s}));
        list.setEverything(false);
        QCOMPARE(list.rowCount(), 3);
    }

    void aHeadingOrdersByIt()
    {
        ActivityList list;
        QAbstractItemModelTester tester(&list, QAbstractItemModelTester::FailureReportingMode::QtTest);
        list.update(some());
        list.setEverything(true);
        list.orderBy(ActivityList::Memory);
        QCOMPARE(names(list), (QStringList{u"Chromium"_s, u"Settings"_s, u"Thonny"_s, u"Sound"_s, u"Wi-Fi"_s}));
        QVERIFY(list.descending());
        list.orderBy(ActivityList::Memory);
        QVERIFY(!list.descending());
        QCOMPARE(names(list).first(), u"Wi-Fi"_s);
        list.orderBy(ActivityList::Name);
        QVERIFY(!list.descending());
        QCOMPARE(names(list), (QStringList{u"Chromium"_s, u"Settings"_s, u"Sound"_s, u"Thonny"_s, u"Wi-Fi"_s}));
        list.orderBy(ActivityList::Who);
        // The same person's by name.
        QCOMPARE(names(list), (QStringList{u"Wi-Fi"_s, u"Chromium"_s, u"Settings"_s, u"Sound"_s, u"Thonny"_s}));
    }

    // What differs by less than what is shown does not change the order.
    void whatLooksTheSameIsInOrderOfMemory()
    {
        ActivityList list;
        list.update({entry(u"A"_s, 0.4, 10), entry(u"B"_s, 0.1, 30), entry(u"C"_s, 0.3, 20)});
        QCOMPARE(names(list), (QStringList{u"B"_s, u"C"_s, u"A"_s}));
    }

    void searches_data()
    {
        QTest::addColumn<QString>("text");
        QTest::addColumn<QStringList>("found");
        QTest::addColumn<int>("others");
        QTest::newRow("name") << u"chrom"_s << QStringList{u"Chromium"_s} << 0;
        QTest::newRow("case and signs") << u"WIFI"_s << QStringList{} << 1;
        QTest::newRow("a program in it") << u"thonny-program"_s << QStringList{u"Thonny"_s} << 0;
        QTest::newRow("who") << u"you"_s << QStringList{u"Chromium"_s, u"Thonny"_s, u"Settings"_s} << 1;
        QTest::newRow("two words") << u"you set"_s << QStringList{u"Settings"_s} << 0;
        QTest::newRow("nothing") << u"zzz"_s << QStringList{} << 0;
        QTest::newRow("spaces") << u"  "_s << QStringList{u"Chromium"_s, u"Thonny"_s, u"Settings"_s} << 0;
    }
    void searches()
    {
        QFETCH(QString, text);
        ActivityList list;
        QAbstractItemModelTester tester(&list, QAbstractItemModelTester::FailureReportingMode::QtTest);
        list.update(some());
        list.setSearch(text);
        QTEST(names(list), "found");
        QTEST(list.others(), "others");
    }

    // A row that moves is moved, not taken away and made again.
    void aRowStaysARow()
    {
        ActivityList list;
        QAbstractItemModelTester tester(&list, QAbstractItemModelTester::FailureReportingMode::QtTest);
        list.update(some());
        QSignalSpy inserted(&list, &QAbstractItemModel::rowsInserted);
        QSignalSpy removed(&list, &QAbstractItemModel::rowsRemoved);
        QSignalSpy moved(&list, &QAbstractItemModel::rowsMoved);
        QSignalSpy reset(&list, &QAbstractItemModel::modelReset);
        const QPersistentModelIndex thonny = list.index(1);

        QList<Entry> next = some();
        next[0].cpu = 50;
        list.update(next);
        QCOMPARE(names(list), (QStringList{u"Thonny"_s, u"Chromium"_s, u"Settings"_s}));
        QCOMPARE(thonny.row(), 0);
        QCOMPARE(moved.size(), 1);
        QCOMPARE(inserted.size() + removed.size() + reset.size(), 0);

        // One comes and one goes.
        next.removeAt(1);
        next.append(entry(u"Maps"_s, 1, 10));
        list.update(next);
        QCOMPARE(names(list), (QStringList{u"Thonny"_s, u"Maps"_s, u"Settings"_s}));
        QCOMPARE(inserted.size(), 1);
        QCOMPARE(removed.size(), 1);
        QCOMPARE(list.rowOf(u"key-Maps"_s), 1);
        QCOMPARE(list.keyAt(1), u"key-Maps"_s);
        QCOMPARE(list.rowOf(u"key-Chromium"_s), -1);
        QCOMPARE(list.keyAt(9), QString());
    }

    // Nothing is announced when nothing that shows has changed.
    void saysOnlyWhatChanged()
    {
        ActivityList list;
        list.update(some());
        QSignalSpy changed(&list, &QAbstractItemModel::dataChanged);
        list.update(some());
        QCOMPARE(changed.size(), 0);
        QList<Entry> next = some();
        next[1].cpu = 14;
        list.update(next);
        QCOMPARE(changed.size(), 1);
        QCOMPARE(changed.first().first().toModelIndex().row(), 0);
        // Another number, the same words.
        next[1].cpu = 14.2;
        list.update(next);
        QCOMPARE(changed.size(), 1);
    }

    void steadyRowsStayWhereTheyAre()
    {
        ActivityList list;
        QAbstractItemModelTester tester(&list, QAbstractItemModelTester::FailureReportingMode::QtTest);
        list.update(some());
        list.setSteady(true);
        QList<Entry> next = some();
        next[2].cpu = 90;
        next.append(entry(u"Maps"_s, 99, 10));
        next.removeAt(0);
        list.update(next);
        // The numbers are new; a new app comes last.
        QCOMPARE(names(list), (QStringList{u"Chromium"_s, u"Settings"_s, u"Maps"_s}));
        QCOMPARE(list.data(list.index(1), ActivityList::CpuTextRole).toString(), u"90%"_s);
        list.setSteady(false);
        QCOMPARE(names(list), (QStringList{u"Maps"_s, u"Settings"_s, u"Chromium"_s}));

        // A click on a heading, and a search, count at once.
        list.setSteady(true);
        list.orderBy(ActivityList::Name);
        QCOMPARE(names(list), (QStringList{u"Chromium"_s, u"Maps"_s, u"Settings"_s}));
    }

    // What three apps used on a Raspberry Pi 4 with nobody at it, at each look.
    // RustDesk is about the half that rounds to 0% or to 1%: its line moved
    // every few seconds.
    void idleAppsKeepTheirPlaces()
    {
        const QList<double> rustdesk = {0.62, 0.56, 0.34, 0.48, 0.37, 0.37, 0.5,  0.37, 0.37, 0.62, 0.62, 0.68,
                                        0.59, 0.48, 0.55, 0.46, 0.35, 0.43, 0.52, 0.38, 0.38, 0.5,  0.37, 0.31};
        const QList<double> processing = {1.12, 0.75, 0.56, 0.84, 0.54, 0.83, 1.42, 0.83, 0.54, 0.83, 1.41, 1.01,
                                          1.0,  1.06, 0.72, 1.28, 1.26, 0.82, 1.03, 0.57, 0.47, 0.85, 0.55, 0.77};
        ActivityList list;
        QSignalSpy moved(&list, &QAbstractItemModel::rowsMoved);
        for (qsizetype look = 0; look < rustdesk.size(); ++look) {
            list.update({entry(u"RustDesk"_s, rustdesk.at(look), 27), entry(u"Processing"_s, processing.at(look), 39),
                         entry(u"Settings"_s, 0, 38)});
        }
        QCOMPARE(moved.count(), 0);
        QCOMPARE(names(list), (QStringList{u"Processing"_s, u"RustDesk"_s, u"Settings"_s}));
    }

    void aLittleMemoryMovesNoIdleApp()
    {
        ActivityList list;
        list.update({entry(u"Files"_s, 0, 40), entry(u"Settings"_s, 0, 39)});
        QSignalSpy moved(&list, &QAbstractItemModel::rowsMoved);
        for (const int megabytes : {41, 40, 42, 39})
            list.update({entry(u"Files"_s, 0, 40), entry(u"Settings"_s, 0, quint64(megabytes))});
        QCOMPARE(moved.count(), 0);
        list.update({entry(u"Files"_s, 0, 40), entry(u"Settings"_s, 0, 60)});
        QCOMPARE(names(list), (QStringList{u"Settings"_s, u"Files"_s}));
    }

    // Keeping its place is for what does next to nothing.
    void anAppThatStartsToWorkGoesUpAtOnceAndComesBack()
    {
        ActivityList list;
        list.update({entry(u"Chromium"_s, 0, 640), entry(u"Files"_s, 1, 23), entry(u"Thonny"_s, 0, 80)});
        QCOMPARE(names(list), (QStringList{u"Files"_s, u"Chromium"_s, u"Thonny"_s}));
        list.update({entry(u"Chromium"_s, 0, 640), entry(u"Files"_s, 1, 23), entry(u"Thonny"_s, 2, 80)});
        QCOMPARE(names(list), (QStringList{u"Thonny"_s, u"Files"_s, u"Chromium"_s}));
        // As the smoothed value goes down.
        for (const double cpu : {1.0, 0.5, 0.25, 0.12})
            list.update({entry(u"Chromium"_s, 0, 640), entry(u"Files"_s, 1, 23), entry(u"Thonny"_s, cpu, 80)});
        QCOMPARE(names(list), (QStringList{u"Files"_s, u"Chromium"_s, u"Thonny"_s}));
    }

    // Asked for, the order is that of the figures on the screen.
    void aNewOrderCountsTheFiguresAsTheyAre()
    {
        ActivityList list;
        list.update({entry(u"Files"_s, 0, 40), entry(u"Settings"_s, 0, 39)});
        list.update({entry(u"Files"_s, 0, 40), entry(u"Settings"_s, 0, 42)});
        QCOMPARE(names(list), (QStringList{u"Files"_s, u"Settings"_s}));
        list.orderBy(ActivityList::Memory);
        QCOMPARE(names(list), (QStringList{u"Settings"_s, u"Files"_s}));
        list.orderBy(ActivityList::Processor);
        QCOMPARE(names(list), (QStringList{u"Settings"_s, u"Files"_s}));
    }
};

QTEST_GUILESS_MAIN(TestActivityList)
#include "tst_activitylist.moc"
