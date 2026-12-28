// The catalogue as mFruit Store reads it, and what dpkg says is installed.
#include "appcatalogue.h"
#include "installedpackages.h"
#include "testcatalogue.h"

#include <QDir>
#include <QFile>
#include <QLocale>
#include <QScopeGuard>
#include <QSignalSpy>
#include <QTest>

#include <algorithm>

using namespace Qt::StringLiterals;

class TestCatalogueReading : public QObject
{
    Q_OBJECT

    static StoreApp app(const QList<StoreApp> &apps, const QString &id)
    {
        const auto it = std::find_if(apps.cbegin(), apps.cend(), [&id](const StoreApp &a) { return a.id == id; });
        return it == apps.cend() ? StoreApp() : *it;
    }

private Q_SLOTS:
    void initTestCase() { TestCatalogue::isolate(); }

    void init()
    {
        TestCatalogue::setEmpty(false);
        TestCatalogue::setIcons(true);
    }

    void reads()
    {
        const QList<StoreApp> apps = AppCatalogue::read();
        QStringList names;
        for (const StoreApp &one : apps)
            names << one.name;
        // Desktop apps only, by name, without a care for accents.
        QCOMPARE(names, (QStringList{u"Amusical"_s, u"Audacity"_s, u"\u00C9clair Caf\u00E9"_s, u"Music"_s,
                                     u"Music Box"_s, u"Old Music"_s, u"Pyzo"_s, u"Spyder"_s, u"Thonny"_s, u"VLC"_s,
                                     u"Zither"_s}));
        const StoreApp vlc = app(apps, u"org.videolan.vlc"_s);
        QCOMPARE(vlc.package, u"vlc"_s);
        QCOMPARE(vlc.summary, u"VLC media player, the open-source multimedia player"_s);
        QCOMPARE(vlc.developer, u"VideoLAN et al."_s);
        QCOMPARE(vlc.desktopId, u"vlc.desktop"_s);
        QCOMPARE(vlc.iconName, u"vlc"_s);
        QVERIFY2(vlc.iconFile.endsWith(u"/icons/test-main/64x64/vlc_vlc.png"_s), qPrintable(vlc.iconFile));
        QCOMPARE(vlc.keywords, (QStringList{u"Player"_s, u"Audio"_s}));
        // The main categories, as ours, each once.
        QCOMPARE(vlc.categories, QStringList{u"media"_s});
        QCOMPARE(app(apps, u"org.thonny.Thonny.desktop"_s).categories, (QStringList{u"coding"_s, u"education"_s}));
        // Where its pictures are, and what is on them.
        QCOMPARE(vlc.media, u"https://example.org/media/test"_s);
        QCOMPARE(vlc.section, u"main"_s);
        QCOMPARE(vlc.captions, (QStringList{u"A film"_s, QString()}));
        // Not everything says all of it.
        const StoreApp zither = app(apps, u"org.example.Zither"_s);
        QCOMPARE(zither.desktopId, QString());
        QCOMPARE(zither.developer, QString());
        QCOMPARE(zither.iconFile, QString());
        QCOMPARE(zither.categories, QStringList());
        QCOMPARE(zither.media, QString());
        QCOMPARE(zither.captions, QStringList());
    }

    // The plain "C" language, as on a computer where none was chosen, has no
    // order of its own for accents: an accented E would come after Z.
    void inOrderWithoutALanguage()
    {
        const QLocale before;
        const auto restore = qScopeGuard([&before] { QLocale::setDefault(before); });
        QLocale::setDefault(QLocale::c());
        QStringList names;
        const QList<StoreApp> apps = AppCatalogue::read();
        for (const StoreApp &one : apps)
            names << one.name;
        QCOMPARE(names.value(2), u"\u00C9clair Caf\u00E9"_s);
        QCOMPARE(names.last(), u"Zither"_s);
    }

    // The list that was made is kept, and read again while the catalogue is
    // the one it was made from.
    void keepsTheList()
    {
        const QList<StoreApp> made = AppCatalogue::read();
        QVERIFY(!AppCatalogue::wasKept());
        const QList<StoreApp> kept = AppCatalogue::read();
        QVERIFY(AppCatalogue::wasKept());
        QCOMPARE(kept.size(), made.size());
        for (qsizetype i = 0; i < made.size(); ++i)
            QVERIFY2(kept.at(i) == made.at(i), qPrintable(made.at(i).id));
    }

    void makesItAnewForAnotherCatalogue()
    {
        AppCatalogue::read();
        // libappstream's own copy would hide that the file is another.
        QFile file(TestCatalogue::path() + u"/catalogue/yaml/test.yml"_s);
        QVERIFY(file.setPermissions(QFile::ReadOwner | QFile::WriteOwner));
        QVERIFY(file.open(QIODevice::Append));
        file.write("---\nType: desktop-application\nID: org.example.New\nPackage: new\nName:\n  C: New App\n"
                   "Summary:\n  C: It came later\n");
        file.close();
        QDir(TestCatalogue::path() + u"/cache/appstream"_s).removeRecursively();
        const QList<StoreApp> apps = AppCatalogue::read();
        QVERIFY(!AppCatalogue::wasKept());
        QCOMPARE(app(apps, u"org.example.New"_s).name, u"New App"_s);
    }

    void makesItAnewForOtherIcons()
    {
        AppCatalogue::read();
        QDir(TestCatalogue::path() + u"/catalogue/icons/test-main"_s).removeRecursively();
        QCOMPARE(app(AppCatalogue::read(), u"org.videolan.vlc"_s).iconFile, QString());
        QVERIFY(!AppCatalogue::wasKept());
    }

    void makesItAnewForAnotherLanguage()
    {
        AppCatalogue::read();
        qputenv("LANGUAGE", "de");
        const auto restore = qScopeGuard([] { qunsetenv("LANGUAGE"); });
        AppCatalogue::read();
        QVERIFY(!AppCatalogue::wasKept());
    }

    // As a power cut can leave it.
    void makesItAnewWhenTheFileIsBroken_data()
    {
        QTest::addColumn<int>("left");
        QTest::newRow("empty") << 0;
        QTest::newRow("half") << 50;
        QTest::newRow("nearly all") << 99;
    }
    void makesItAnewWhenTheFileIsBroken()
    {
        QFETCH(int, left);
        const qsizetype count = AppCatalogue::read().size();
        QFile file(AppCatalogue::keptFile());
        QVERIFY(file.size() > 0);
        QVERIFY(file.resize(file.size() * left / 100));
        QCOMPARE(AppCatalogue::read().size(), count);
        QVERIFY(!AppCatalogue::wasKept());
    }

    // Nothing is not worth keeping: the lists may come any moment.
    void keepsNoEmptyList()
    {
        TestCatalogue::setEmpty(true);
        QVERIFY(AppCatalogue::read().isEmpty());
        QVERIFY(!QFile::exists(AppCatalogue::keptFile()));
    }

    void withoutIcons()
    {
        QVERIFY(AppCatalogue::hasIcons());
        TestCatalogue::setIcons(false);
        QVERIFY(!AppCatalogue::hasIcons());
        QCOMPARE(app(AppCatalogue::read(), u"org.videolan.vlc"_s).iconFile, QString());
    }

    void withoutACatalogue()
    {
        TestCatalogue::setEmpty(true);
        QVERIFY(AppCatalogue::read().isEmpty());
        TestCatalogue::setEmpty(false);
        QCOMPARE(AppCatalogue::read().size(), 11);
    }

    void descriptions_data()
    {
        QTest::addColumn<QString>("markup");
        QTest::addColumn<QString>("text");
        QTest::newRow("a list") << app(AppCatalogue::read(), u"org.videolan.vlc"_s).description
                                << u"VLC plays most multimedia files as well as DVDs & streams.\n\nIt also:\n\n"
                                   "\u2022 converts files\n\u2022 records the screen\n\nHave fun."_s;
        QTest::newRow("only a list") << u"<ul><li>one</li><li>two</li></ul>"_s << u"\u2022 one\n\u2022 two"_s;
        QTest::newRow("two lists") << u"<ol><li>one</li></ol><ul><li>two</li></ul>"_s
                                   << u"\u2022 one\n\n\u2022 two"_s;
        QTest::newRow("no markup") << u"Only words"_s << u"Only words"_s;
        QTest::newRow("broken") << u"<p>One</p><p>Two <b>three</p>"_s << u"One\n\nTwo three"_s;
        QTest::newRow("nothing") << QString() << QString();
    }

    void descriptions()
    {
        QFETCH(QString, markup);
        QFETCH(QString, text);
        QCOMPARE(AppCatalogue::text(markup), text);
    }

    void whatIsInstalled()
    {
        TestCatalogue::setInstalled({{u"vlc"_s, u"1:3.0.24-1"_s}, {u"zlib"_s, u"2"_s}});
        InstalledPackages installed;
        QSignalSpy changed(&installed, &InstalledPackages::changed);
        QVERIFY(!installed.ready());
        installed.refresh();
        QTRY_VERIFY(installed.ready());
        QCOMPARE(changed.count(), 1);
        // Not one that was removed, nor words in a description.
        QCOMPARE(installed.versions(), (QHash<QString, QString>{{u"vlc"_s, u"1:3.0.24-1"_s}, {u"zlib"_s, u"2"_s}}));
        QCOMPARE(installed.size(u"vlc"_s), 372'000'768ull);
        QCOMPARE(installed.size(u"gone"_s), 0ull);
        // apt in a terminal.
        TestCatalogue::setInstalled({{u"vlc"_s, u"1:3.0.25-1"_s}});
        QTRY_COMPARE(changed.count(), 2);
        QCOMPARE(installed.versions(), (QHash<QString, QString>{{u"vlc"_s, u"1:3.0.25-1"_s}}));
        // Written again, with nothing new in it.
        TestCatalogue::setInstalled({{u"vlc"_s, u"1:3.0.25-1"_s}});
        QTest::qWait(200);
        QCOMPARE(changed.count(), 2);
    }

    void withoutDpkg()
    {
        QVERIFY(InstalledPackages::read(u"/nonexistent/status"_s).versions.isEmpty());
    }
};

QTEST_GUILESS_MAIN(TestCatalogueReading)
#include "tst_catalogue.moc"
