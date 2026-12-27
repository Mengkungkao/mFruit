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

    static QString section(const AppList &list, int row)
    {
        return list.data(list.index(row), AppList::SectionRole).toString();
    }

private Q_SLOTS:
    void initTestCase() { TestCatalogue::isolate(); }

    void installedFirst()
    {
        AppList list;
        const QAbstractItemModelTester tester(&list, QAbstractItemModelTester::FailureReportingMode::QtTest);
        list.setApps(AppCatalogue::read());
        QCOMPARE(list.total(), 11);
        QCOMPARE(list.rowCount(), 11);
        QCOMPARE(section(list, 0), u"More Apps"_s);
        list.setInstalled({u"vlc"_s, u"audacity"_s, u"bash"_s});
        QCOMPARE(names(list).first(3), (QStringList{u"Audacity"_s, u"VLC"_s, u"Amusical"_s}));
        QCOMPARE(section(list, 1), u"Installed"_s);
        QCOMPARE(section(list, 2), u"More Apps"_s);
        QVERIFY(list.data(list.index(1), AppList::InstalledRole).toBool());
        QVERIFY(!list.data(list.index(2), AppList::InstalledRole).toBool());
        // One more, and one gone: only their rows move.
        QSignalSpy resets(&list, &QAbstractItemModel::modelReset);
        list.setInstalled({u"vlc"_s, u"thonny"_s});
        QCOMPARE(resets.count(), 0);
        QCOMPARE(names(list),
                 (QStringList{u"Thonny"_s, u"VLC"_s, u"Amusical"_s, u"Audacity"_s, u"\u00C9clair Caf\u00E9"_s,
                              u"Music"_s, u"Music Box"_s, u"Old Music"_s, u"Pyzo"_s, u"Spyder"_s, u"Zither"_s}));
        // Two apps in one package.
        list.setInstalled({u"example-old"_s});
        QCOMPARE(names(list).first(3), (QStringList{u"Amusical"_s, u"Old Music"_s, u"Audacity"_s}));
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
        if (!found.isEmpty())
            QCOMPARE(section(list, 0), QString());
        list.setQuery(u"  "_s);
        QVERIFY(!list.searching());
        QCOMPARE(names(list).constFirst(), u"Audacity"_s);
        QCOMPARE(list.rowCount(), 11);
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
