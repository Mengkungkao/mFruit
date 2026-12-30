// The list of apps: what is first, what search finds, and what happens to it
// when something is installed.
#include "applist.h"
#include "testcatalogue.h"

#include <QAbstractItemModelTester>
#include <QSignalSpy>
#include <QTest>

using namespace Qt::StringLiterals;

class TestAppList : public QObject
{
    Q_OBJECT

    static QStringList names(const AppList &list)
    {
        QStringList names;
        for (int i = 0; i < list.rowCount(); ++i)
            names << list.data(list.index(i), AppList::NameRole).toString();
        return names;
    }

private Q_SLOTS:
    void initTestCase() { TestCatalogue::isolate(); }

    void installedOnes()
    {
        AppList list;
        const QAbstractItemModelTester tester(&list, QAbstractItemModelTester::FailureReportingMode::QtTest);
        list.setApps(AppCatalogue::read());
        QCOMPARE(list.total(), 11);
        QCOMPARE(list.rowCount(), 11);
        // In the whole list nothing moves.
        QSignalSpy resets(&list, &QAbstractItemModel::modelReset);
        list.setInstalled({u"vlc"_s, u"audacity"_s, u"bash"_s});
        QCOMPARE(resets.count(), 0);
        QCOMPARE(names(list).first(2), (QStringList{u"Amusical"_s, u"Audacity"_s}));
        QVERIFY(!list.data(list.index(0), AppList::InstalledRole).toBool());
        QVERIFY(list.data(list.index(1), AppList::InstalledRole).toBool());

        QSignalSpy counts(&list, &AppList::countChanged);
        list.setFilter(u"installed"_s);
        QCOMPARE(names(list), (QStringList{u"Audacity"_s, u"VLC"_s}));
        QCOMPARE(counts.count(), 1);
        // One more, and one gone: only their rows come and go.
        resets.clear();
        list.setInstalled({u"vlc"_s, u"thonny"_s});
        QCOMPARE(names(list), (QStringList{u"Thonny"_s, u"VLC"_s}));
        // Two apps in one package.
        list.setInstalled({u"example-old"_s});
        QCOMPARE(names(list), (QStringList{u"Amusical"_s, u"Old Music"_s}));
        list.setInstalled({});
        QCOMPARE(list.rowCount(), 0);
        QCOMPARE(resets.count(), 0);
        QCOMPARE(counts.count(), 2);
    }

    // For its page.
    void anApp()
    {
        AppList list;
        list.setApps(AppCatalogue::read());
        const QVariantMap vlc = list.app(u"org.videolan.vlc"_s);
        QCOMPARE(vlc.value(u"name"_s).toString(), u"VLC"_s);
        QCOMPARE(vlc.value(u"category"_s).toString(), u"Music & Video"_s);
        QCOMPARE(vlc.value(u"section"_s).toString(), u"main"_s);
        QCOMPARE(list.app(u"nosuch"_s), QVariantMap());
    }

    void categories()
    {
        AppList list;
        const QAbstractItemModelTester tester(&list, QAbstractItemModelTester::FailureReportingMode::QtTest);
        QVERIFY(list.categories().isEmpty());
        list.setApps(AppCatalogue::read());
        QStringList said;
        for (const QVariant &one : list.categories()) {
            const QVariantMap category = one.toMap();
            said << category.value(u"id"_s).toString() + u' ' + category.value(u"count"_s).toString();
        }
        // Only those with an app in them.
        QCOMPARE(said, (QStringList{u"media 2"_s, u"coding 2"_s, u"education 1"_s}));
        list.setFilter(u"coding"_s);
        QCOMPARE(names(list), (QStringList{u"Pyzo"_s, u"Thonny"_s}));
        // Search looks everywhere, and the category is there again after it.
        list.setQuery(u"vlc"_s);
        QCOMPARE(names(list), QStringList{u"VLC"_s});
        list.setQuery({});
        QCOMPARE(names(list), (QStringList{u"Pyzo"_s, u"Thonny"_s}));
        list.setFilter({});
        QCOMPARE(list.rowCount(), 11);
    }

    void searches_data()
    {
        QTest::addColumn<QString>("query");
        QTest::addColumn<QStringList>("found");
        // The name begins with it; a keyword does; the summary does.
        QTest::newRow("py") << u"py"_s << QStringList{u"Pyzo"_s, u"Spyder"_s, u"Thonny"_s};
        // It is the name; it begins the name; a word of the name does; it is
        // inside the name; a keyword; the summary.
        QTest::newRow("music") << u"music"_s
                               << QStringList{u"Music"_s,    u"Music Box"_s, u"Old Music"_s,
                                              u"Amusical"_s, u"Audacity"_s,  u"Zither"_s};
        QTest::newRow("no accents") << u"eclair cafe"_s << QStringList{u"\u00C9clair Caf\u00E9"_s};
        QTest::newRow("accents") << u"\u00E9CLAIR"_s << QStringList{u"\u00C9clair Caf\u00E9"_s};
        QTest::newRow("every word") << u"python ide"_s << QStringList{u"Thonny"_s};
        QTest::newRow("in any order") << u"box music"_s << QStringList{u"Music Box"_s};
        QTest::newRow("written together") << u"musicbox"_s << QStringList{u"Music Box"_s};
        QTest::newRow("inside, too short") << u"yz"_s << QStringList();
        QTest::newRow("nothing") << u"spreadsheet"_s << QStringList();
        QTest::newRow("only signs") << u"!?"_s << QStringList();
    }

    void searches()
    {
        QFETCH(QString, query);
        QFETCH(QStringList, found);
        AppList list;
        list.setApps(AppCatalogue::read());
        // What is installed changes nothing here.
        list.setInstalled({u"audacity"_s});
        list.setQuery(query);
        QVERIFY(list.searching());
        QCOMPARE(names(list), found);
        list.setQuery(u"  "_s);
        QVERIFY(!list.searching());
        QCOMPARE(names(list).constFirst(), u"Amusical"_s);
        QCOMPARE(list.rowCount(), 11);
    }

    // Typing changes the rows that are there: a list that starts afresh makes
    // every one on the screen again, which takes a Raspberry Pi most of a
    // second.
    void typing()
    {
        AppList list;
        const QAbstractItemModelTester tester(&list, QAbstractItemModelTester::FailureReportingMode::QtTest);
        list.setApps(AppCatalogue::read());
        QSignalSpy resets(&list, &QAbstractItemModel::modelReset);
        QSignalSpy changes(&list, &QAbstractItemModel::dataChanged);
        QSignalSpy counts(&list, &AppList::countChanged);
        const QStringList all = names(list);

        // Fewer: the first ones change, the others go.
        list.setQuery(u"py"_s);
        QCOMPARE(names(list), (QStringList{u"Pyzo"_s, u"Spyder"_s, u"Thonny"_s}));
        QCOMPARE(changes.count(), 1);
        QCOMPARE(changes.first().at(0).toModelIndex().row(), 0);
        QCOMPARE(changes.first().at(1).toModelIndex().row(), 2);
        // All that is known of them changed.
        QVERIFY(changes.first().at(2).value<QList<int>>().isEmpty());
        QCOMPARE(counts.count(), 1);

        // The same ones: nothing.
        list.setQuery(u"pyt"_s);
        const QStringList found = names(list);
        changes.clear();
        counts.clear();
        list.setQuery(u"pyth"_s);
        QCOMPARE(names(list), found);
        QCOMPARE(changes.count(), 0);
        QCOMPARE(counts.count(), 0);

        // More again, and as many of another kind.
        list.setQuery({});
        QCOMPARE(names(list), all);
        QCOMPARE(counts.count(), 1);
        list.setFilter(u"media"_s);
        const QStringList media = names(list);
        QCOMPARE(media.size(), 2);
        list.setFilter(u"coding"_s);
        QCOMPARE(names(list), (QStringList{u"Pyzo"_s, u"Thonny"_s}));
        QCOMPARE(counts.count(), 2);
        // None, and from none.
        list.setQuery(u"nothing like this"_s);
        QCOMPARE(list.rowCount(), 0);
        list.setQuery({});
        QCOMPARE(names(list), (QStringList{u"Pyzo"_s, u"Thonny"_s}));
        QCOMPARE(resets.count(), 0);
    }

    void installedWhileSearching()
    {
        AppList list;
        const QAbstractItemModelTester tester(&list, QAbstractItemModelTester::FailureReportingMode::QtTest);
        list.setApps(AppCatalogue::read());
        list.setInstalled({});
        list.setQuery(u"nothing like this"_s);
        list.setInstalled({u"thonny"_s});
        list.setQuery(u"thonny"_s);
        QVERIFY(list.data(list.index(0), AppList::InstalledRole).toBool());
        list.setInstalled({});
        QVERIFY(!list.data(list.index(0), AppList::InstalledRole).toBool());
        list.setQuery({});
        QCOMPARE(names(list).constFirst(), u"Amusical"_s);
    }

    // Those with a newer version come and go one by one.
    void updates()
    {
        AppList list;
        const QAbstractItemModelTester tester(&list, QAbstractItemModelTester::FailureReportingMode::QtTest);
        list.setApps(AppCatalogue::read());
        list.setInstalled({u"vlc"_s, u"thonny"_s, u"audacity"_s});
        list.setFilter(u"updates"_s);
        QCOMPARE(names(list), QStringList());
        QSignalSpy reset(&list, &QAbstractItemModel::modelReset);
        list.setUpdates({u"vlc"_s, u"thonny"_s, u"linux-image-rpi-v8"_s});
        QCOMPARE(names(list), QStringList({u"Thonny"_s, u"VLC"_s}));
        list.setUpdates({u"vlc"_s});
        QCOMPARE(names(list), QStringList{u"VLC"_s});
        // Removed, it has no update.
        list.setInstalled({u"thonny"_s});
        QCOMPARE(names(list), QStringList());
        QCOMPARE(reset.count(), 0);
        // Search looks everywhere.
        list.setQuery(u"thonny"_s);
        QCOMPARE(names(list), QStringList{u"Thonny"_s});
        QVERIFY(list.has(u"thonny"_s) && !list.has(u"linux-image-rpi-v8"_s));
    }

    void finds()
    {
        AppList list;
        list.setApps(AppCatalogue::read());
        QCOMPARE(list.find(u"org.videolan.vlc"_s), u"org.videolan.vlc"_s);
        QCOMPARE(list.find(u"vlc"_s), u"org.videolan.vlc"_s);
        QCOMPARE(list.find(u"vlc.desktop"_s), u"org.videolan.vlc"_s);
        QCOMPARE(list.find(u"org.thonny.Thonny"_s), u"org.thonny.Thonny.desktop"_s);
        QCOMPARE(list.find(u"example-zither"_s), u"org.example.Zither"_s);
        QCOMPARE(list.find(u"bash"_s), QString());
        QCOMPARE(list.find({}), QString());
        QCOMPARE(list.idAt(0), u"org.example.Amusical"_s);
        QCOMPARE(list.idAt(-1), QString());
        QCOMPARE(list.idAt(11), QString());
    }

    void oneApp()
    {
        AppList list;
        list.setApps(AppCatalogue::read());
        const QVariantMap vlc = list.app(u"org.videolan.vlc"_s);
        QCOMPARE(vlc.value(u"package"_s).toString(), u"vlc"_s);
        QCOMPARE(vlc.value(u"desktopId"_s).toString(), u"vlc.desktop"_s);
        QVERIFY(vlc.value(u"description"_s).toString().startsWith(u"VLC plays most"_s));
        QVERIFY(vlc.value(u"icon"_s).toUrl().toString().endsWith(u"vlc_vlc.png"_s));
        QCOMPARE(vlc.value(u"icon"_s).toUrl().scheme(), u"image"_s);
        QVERIFY(list.app(u"org.example.Zither"_s).value(u"icon"_s).toUrl().isEmpty());
        QVERIFY(list.app(u"nothing"_s).isEmpty());
    }
};

QTEST_MAIN(TestAppList)
#include "tst_applist.moc"
