// What Discover shows: the apps of the list that comes with mFruit Store, those
// of them that there are.
#include "applist.h"
#include "discover.h"
#include "software.h"
#include "testcatalogue.h"

#include <QAbstractItemModelTester>
#include <QElapsedTimer>
#include <QFile>
#include <QSignalSpy>
#include <QTest>

using namespace Qt::StringLiterals;

class TestDiscover : public QObject
{
    Q_OBJECT

    static QStringList ids(const AppPicks &picks)
    {
        QStringList ids;
        for (int i = 0; i < picks.rowCount(); ++i)
            ids << picks.idAt(i);
        return ids;
    }

    static QStringList titles(const Discover &discover)
    {
        QStringList titles;
        for (const QVariant &row : discover.rows())
            titles << row.toMap().value(u"title"_s).toString() + u'/' + row.toMap().value(u"category"_s).toString();
        return titles;
    }

    static AppPicks *apps(const Discover &discover, int row)
    {
        return discover.rows().at(row).toMap().value(u"apps"_s).value<AppPicks *>();
    }

    static void write(const QByteArray &text)
    {
        QFile file(TestCatalogue::path() + u"/discover.json"_s);
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.write(text);
    }

private Q_SLOTS:
    void initTestCase() { TestCatalogue::isolate(); }
    void init() { TestCatalogue::setDiscover(true); }

    void picksHaveTheAppsRoles()
    {
        AppList list;
        list.setApps(AppCatalogue::read());
        AppPicks picks(&list);
        const QAbstractItemModelTester tester(&picks, QAbstractItemModelTester::FailureReportingMode::QtTest);
        QSignalSpy counts(&picks, &AppPicks::countChanged);
        picks.setIds({u"org.videolan.vlc"_s, u"org.pyzo.pyzo"_s});
        QCOMPARE(counts.count(), 1);
        QCOMPARE(picks.rowCount(), 2);
        QCOMPARE(picks.roleNames(), list.roleNames());
        QCOMPARE(picks.idAt(1), u"org.pyzo.pyzo"_s);
        QCOMPARE(picks.idAt(2), QString());
        QCOMPARE(picks.idAt(-1), QString());
        const auto vlc = [&picks](int role) { return picks.data(picks.index(0), role); };
        QCOMPARE(vlc(AppList::NameRole).toString(), u"VLC"_s);
        QVERIFY(!vlc(AppList::InstalledRole).toBool());

        // Whatever the list itself shows, they follow.
        list.setFilter(u"coding"_s);
        QSignalSpy changes(&picks, &QAbstractItemModel::dataChanged);
        list.setInstalled({u"vlc"_s});
        QVERIFY(vlc(AppList::InstalledRole).toBool());
        QCOMPARE(changes.count(), 1);
        list.setUpdates({u"vlc"_s});
        QVERIFY(vlc(AppList::UpdateRole).toBool());
        QCOMPARE(changes.count(), 2);
        list.setDoing(u"vlc"_s, {Software::Downloading, 0.25, true});
        QCOMPARE(vlc(AppList::ProgressRole).toDouble(), 0.25);
        QCOMPARE(changes.count(), 3);
        QCOMPARE(changes.last().at(0).toModelIndex().row(), 0);
        QCOMPARE(changes.last().at(1).toModelIndex().row(), 0);
        // Another app's is not theirs.
        list.setDoing(u"thonny"_s, {Software::Downloading, 0.25, true});
        QCOMPARE(changes.count(), 3);
    }

    void showsWhatThereIs()
    {
        AppList list;
        const Discover discover(&list);
        QVERIFY(!discover.empty());
        QVERIFY(discover.rows().isEmpty());
        QSignalSpy changes(&discover, &Discover::changed);
        list.setApps(AppCatalogue::read());
        QCOMPARE(changes.count(), 1);

        // By package, desktop file or ID; without what is in no archive.
        QCOMPARE(ids(*discover.cardApps()), (QStringList{u"org.thonny.Thonny.desktop"_s, u"org.videolan.vlc"_s,
                                                         u"org.audacityteam.Audacity"_s}));
        QCOMPARE(discover.cards().size(), 3);
        QCOMPARE(discover.cards().at(1).toMap(), (QVariantMap{{u"heading"_s, u"Watch"_s},
                                                              {u"text"_s, u"It plays nearly everything."_s},
                                                              {u"color"_s, u"red"_s}}));
        // A row with no apps is left out, and See All where nothing is.
        QCOMPARE(titles(discover), (QStringList{u"Music and Sound/media"_s, u"Learn to Code/coding"_s, u"Games/"_s}));
        QCOMPARE(apps(discover, 0)->rowCount(), 9);
        // Each once.
        QCOMPARE(ids(*apps(discover, 1)), (QStringList{u"org.thonny.Thonny.desktop"_s, u"org.pyzo.pyzo"_s}));
    }

    // The same apps, read again: the page stays as it is.
    void readAgain()
    {
        AppList list;
        const Discover discover(&list);
        QList<StoreApp> all = AppCatalogue::read();
        list.setApps(all);
        AppPicks *const music = apps(discover, 0);
        QSignalSpy changes(&discover, &Discover::changed);
        QSignalSpy rows(music, &QAbstractItemModel::dataChanged);
        list.setApps(all);
        QCOMPARE(changes.count(), 0);
        QCOMPARE(apps(discover, 0), music);
        // An icon may be another now.
        QCOMPARE(rows.count(), 1);
        // One went.
        all.removeIf([](const StoreApp &app) { return app.package == "vlc"_L1; });
        list.setApps(all);
        QCOMPARE(changes.count(), 1);
        QCOMPARE(apps(discover, 0)->rowCount(), 8);
        QCOMPARE(discover.cards().size(), 2);
    }

    void withoutAList_data()
    {
        QTest::addColumn<QByteArray>("text");
        QTest::addColumn<QString>("said");
        QTest::newRow("nothing in it") << QByteArray("{}") << QString();
        QTest::newRow("not JSON") << QByteArray("{ \"rows\": [ }") << u"discover: .*discover.json.*"_s;
        QTest::newRow("other JSON") << QByteArray("[1, 2]") << QString();
        QTest::newRow("odd values") << QByteArray(R"({"cards": 3, "rows": ["x", {"title": 4, "apps": "vlc"}]})")
                                    << QString();
    }
    void withoutAList()
    {
        QFETCH(QByteArray, text);
        QFETCH(QString, said);
        write(text);
        if (!said.isEmpty())
            QTest::ignoreMessage(QtWarningMsg, QRegularExpression(said));
        AppList list;
        const Discover discover(&list);
        list.setApps(AppCatalogue::read());
        QVERIFY(discover.empty());
        QVERIFY(discover.rows().isEmpty());
        QVERIFY(discover.cards().isEmpty());
    }

    void withoutAFile()
    {
        TestCatalogue::setDiscover(false);
        const AppList list;
        const Discover discover(const_cast<AppList *>(&list));
        QVERIFY(discover.empty());
    }

    // The one that comes with mFruit Store can be read. That its apps are in
    // Debian's catalogue only the session test can tell.
    void theRealOne()
    {
        QFile real(QStringLiteral(SOURCE_DIR "/discover.json"));
        QVERIFY(real.open(QIODevice::ReadOnly));
        write(real.readAll());
        AppList list;
        const Discover discover(&list);
        QVERIFY(!discover.empty());
    }
};

QTEST_GUILESS_MAIN(TestDiscover)
#include "tst_discover.moc"
