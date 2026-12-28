// The catalogue as mFruit Store reads it, and what dpkg says is installed.
#include "appcatalogue.h"
#include "installedpackages.h"
#include "testcatalogue.h"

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
        // Not everything says all of it.
        const StoreApp zither = app(apps, u"org.example.Zither"_s);
        QCOMPARE(zither.desktopId, QString());
        QCOMPARE(zither.developer, QString());
        QCOMPARE(zither.iconFile, QString());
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
        QVERIFY(InstalledPackages::read(u"/nonexistent/status"_s).isEmpty());
    }
};

QTEST_GUILESS_MAIN(TestCatalogueReading)
#include "tst_catalogue.moc"
