// The catalog of pages, search and the navigator, without a window.
#include "catalog.h"
#include "navigator.h"
#include "search.h"

#include <QAbstractItemModelTester>
#include <QSignalSpy>
#include <QTemporaryFile>
#include <QtTest>

using namespace Qt::StringLiterals;

class TestSettings : public QObject
{
    Q_OBJECT

private:
    static QStringList found(const Catalog &catalog, const QString &query)
    {
        QStringList list;
        for (const SearchResult &r : searchCatalog(catalog.pages(), query))
            list.append(r.item.isEmpty() ? r.page : r.page + u'/' + r.item);
        return list;
    }

private Q_SLOTS:
    void builtInCatalogHasThePagesInOrder()
    {
        Catalog catalog;
        QVERIFY2(catalog.error().isEmpty(), qPrintable(catalog.error()));
        // Those inside a page come after it.
        QCOMPARE(catalog.pageIds(), (QStringList{u"wifi"_s, u"bluetooth"_s, u"general"_s, u"about"_s,
                                                 u"software-update"_s, u"storage"_s, u"startup-apps"_s, u"default-apps"_s, u"datetime"_s, u"accessibility"_s, u"appearance"_s,
                                                 u"desktop-dock"_s, u"display"_s, u"keyboard"_s, u"lock-screen"_s, u"notifications"_s, u"sound"_s, u"users"_s, u"raspberry-pi"_s}));
        // The list has only the others, in three groups, and not the one that
        // the account at the top opens.
        QStringList list;
        for (const QVariant &section : catalog.sections()) {
            for (const QVariant &page : section.toMap().value(u"pages"_s).toList())
                list.append(page.toMap().value(u"id"_s).toString());
            list.append(u"|"_s);
        }
        QCOMPARE(list.join(u' '), u"wifi bluetooth | general accessibility appearance desktop-dock display keyboard lock-screen notifications sound | raspberry-pi |"_s);
        // A page says which one it is inside, and which are inside it.
        QCOMPARE(catalog.page(u"storage"_s).value(u"parent"_s).toString(), u"general"_s);
        QCOMPARE(catalog.page(u"general"_s).value(u"parent"_s).toString(), QString());
        QStringList inside;
        for (const QVariant &page : catalog.pagesIn(u"general"_s))
            inside.append(page.toMap().value(u"id"_s).toString());
        QCOMPARE(inside, (QStringList{u"about"_s, u"software-update"_s, u"storage"_s, u"startup-apps"_s, u"default-apps"_s, u"datetime"_s}));
        QVERIFY(catalog.pagesIn(u"wifi"_s).isEmpty());
        const QVariantMap pi = catalog.page(u"raspberry-pi"_s);
        QCOMPARE(pi.value(u"title"_s).toString(), u"Raspberry Pi"_s);
        QCOMPARE(pi.value(u"glyph"_s).toString(), u"chip"_s);
        QStringList items;
        for (const QVariant &item : pi.value(u"items"_s).toList())
            items.append(item.toMap().value(u"id"_s).toString());
        QCOMPARE(items, (QStringList{u"i2c"_s, u"spi"_s, u"serial"_s, u"camera"_s, u"ssh"_s, u"vnc"_s, u"boot"_s,
                                       u"autologin"_s}));
        QVERIFY(catalog.hasItem(u"about"_s, u"temperature"_s));
        QVERIFY(!catalog.hasItem(u"about"_s, u"i2c"_s));
        QVERIFY(catalog.page(u"nowhere"_s).isEmpty());
    }

    void badCatalogsAreRefused_data()
    {
        QTest::addColumn<QByteArray>("json");
        QTest::addColumn<QString>("error");
        const QByteArray page = R"({"id":"a","title":"A","glyph":"wifi","tint":"blue","summary":"S")";
        QTest::newRow("not JSON") << QByteArray("{") << u""_s;
        QTest::newRow("no pages") << QByteArray(R"({"sections":[]})") << u"there are no pages"_s;
        QTest::newRow("empty group") << QByteArray(R"({"sections":[{"pages":[]}]})") << u"group 1 has no pages"_s;
        QTest::newRow("bad ID") << QByteArray(R"({"sections":[{"pages":[{"id":"Wi Fi","title":"x"}]}]})")
                                << u"is not a page ID"_s;
        QTest::newRow("two the same") << QByteArray(R"({"sections":[{"pages":[)" + page + "}," + page + "}]}]}")
                                      << u"two pages are called 'a'"_s;
        QTest::newRow("no glyph")
            << QByteArray(R"({"sections":[{"pages":[{"id":"a","title":"A","tint":"blue","summary":"S"}]}]})")
            << u"needs a title, a glyph and a summary"_s;
        QTest::newRow("bad tint")
            << QByteArray(R"({"sections":[{"pages":[{"id":"a","title":"A","glyph":"x","tint":"mauve","summary":"S"}]}]})")
            << u"'mauve' is not a hue"_s;
        QTest::newRow("two settings the same")
            << QByteArray(R"({"sections":[{"pages":[)" + page
                          + R"(,"items":[{"id":"x","title":"X"},{"id":"x","title":"Y"}]}]}]})")
            << u"two settings called 'x'"_s;
        QTest::newRow("inside a page, the same name")
            << QByteArray(R"({"sections":[{"pages":[)" + page + R"(,"pages":[)" + page + "}]}]}]}")
            << u"two pages are called 'a'"_s;
        QTest::newRow("a page inside a page inside a page")
            << QByteArray(R"({"sections":[{"pages":[)" + page
                          + R"(,"pages":[{"id":"b","title":"B","glyph":"x","tint":"blue","summary":"S","pages":[)"
                          + R"({"id":"c","title":"C","glyph":"x","tint":"blue","summary":"S"}]}]}]}]})")
            << u"page 'b' is inside another: it cannot have pages of its own"_s;
    }

    void badCatalogsAreRefused()
    {
        QFETCH(QByteArray, json);
        QFETCH(QString, error);
        QList<CatalogPage> pages;
        QString why;
        QVERIFY(!Catalog::parse(json, pages, why));
        QVERIFY2(why.contains(error), qPrintable(why));
    }

    void catalogFromAnotherFile()
    {
        QTemporaryFile file;
        QVERIFY(file.open());
        file.write(R"({"sections":[{"pages":[{"id":"only","title":"Only","glyph":"wifi","tint":"green","summary":"S",)"
                   R"("items":[{"id":"one","title":"One"}]}]}]})");
        file.close();
        Catalog catalog;
        QSignalSpy loaded(&catalog, &Catalog::loaded);
        catalog.setSource(file.fileName());
        QCOMPARE(loaded.count(), 1);
        QCOMPARE(catalog.pageIds(), QStringList{u"only"_s});
        QTest::ignoreMessage(QtWarningMsg, QRegularExpression(u"cannot read /nowhere"_s));
        catalog.setSource(u"/nowhere/pages.json"_s);
        QVERIFY(catalog.pageIds().isEmpty());
        QVERIFY(catalog.error().contains(u"cannot read"_s));
    }

    void textIsFolded()
    {
        QCOMPARE(SearchText::fold(u"Café À"_s), u"cafe a"_s);
        QCOMPARE(SearchText::words(u"Wi-Fi Country"_s), (QStringList{u"wi"_s, u"fi"_s, u"country"_s}));
        QCOMPARE(SearchText::compact(u"Wi-Fi"_s), u"wifi"_s);
        QCOMPARE(SearchText::words(u"  "_s), QStringList());
    }

    void searchFindsPagesAndSettings_data()
    {
        QTest::addColumn<QString>("query");
        QTest::addColumn<QStringList>("first");  // what comes first, in order
        QTest::newRow("a setting by its name") << u"i2c"_s << QStringList{u"raspberry-pi/i2c"_s};
        QTest::newRow("case and spaces") << u"  I2C "_s << QStringList{u"raspberry-pi/i2c"_s};
        QTest::newRow("a page by its name") << u"bluetooth"_s << QStringList{u"bluetooth"_s, u"bluetooth/bluetooth"_s};
        QTest::newRow("Wi-Fi written together") << u"wifi"_s << QStringList{u"wifi"_s, u"wifi/wifi"_s};
        QTest::newRow("Wi-Fi in two words") << u"wi fi"_s << QStringList{u"wifi"_s, u"wifi/wifi"_s};
        QTest::newRow("the start of a word") << u"tempe"_s << QStringList{u"about/temperature"_s};
        QTest::newRow("a keyword") << u"hostname"_s << QStringList{u"about/name"_s};
        QTest::newRow("a keyword of a page") << u"raspi-config"_s << QStringList{u"raspberry-pi"_s};
        QTest::newRow("a title beginning comes first") << u"time"_s
                                                       << QStringList{u"datetime/timezone"_s, u"datetime"_s};
        QTest::newRow("a setting with its page") << u"pi ssh"_s << QStringList{u"raspberry-pi/ssh"_s};
        QTest::newRow("accents ignored") << u"Ćamera"_s << QStringList{u"raspberry-pi/camera"_s};
        QTest::newRow("inside a word, from three letters") << u"fresh"_s << QStringList{u"display/refresh"_s};
    }

    void searchFindsPagesAndSettings()
    {
        QFETCH(QString, query);
        QFETCH(QStringList, first);
        Catalog catalog;
        const QStringList results = found(catalog, query);
        QVERIFY2(results.size() >= first.size(), qPrintable(results.join(u' ')));
        QCOMPARE(results.mid(0, first.size()), first);
    }

    // A page inside another says which; its settings say the page they are on.
    void searchSaysWhereAPageIs()
    {
        Catalog catalog;
        QStringList seen;
        for (const SearchResult &r : searchCatalog(catalog.pages(), u"storage"_s))
            seen.append(r.page + u'/' + r.item + u" in "_s + r.subtitle);
        QVERIFY2(seen.contains(u"storage/ in General"_s), qPrintable(seen.join(u", "_s)));
        seen.clear();
        for (const SearchResult &r : searchCatalog(catalog.pages(), u"kernel"_s))
            seen.append(r.page + u'/' + r.item + u" in "_s + r.subtitle);
        QCOMPARE(seen, QStringList{u"about/kernel in About"_s});
    }

    void searchLeavesOutWhatDoesNotMatch()
    {
        Catalog catalog;
        QCOMPARE(found(catalog, u""_s), QStringList());
        QCOMPARE(found(catalog, u"   "_s), QStringList());
        QCOMPARE(found(catalog, u"zebra"_s), QStringList());
        // Every word must match.
        QCOMPARE(found(catalog, u"i2c zebra"_s), QStringList());
        // One or two letters only begin words; three are found inside one.
        QVERIFY(!found(catalog, u"ue"_s).contains(u"bluetooth"_s));
        QVERIFY(found(catalog, u"uet"_s).contains(u"bluetooth"_s));
        // A page's name alone does not bring every setting on it.
        const QStringList pi = found(catalog, u"raspberry"_s);
        QCOMPARE(pi, QStringList{u"raspberry-pi"_s});
        // Nothing twice.
        const QStringList all = found(catalog, u"s"_s);
        QCOMPARE(QSet<QString>(all.cbegin(), all.cend()).size(), all.size());
    }

    void searchModel()
    {
        Catalog catalog;
        SettingsSearch search;
        QAbstractItemModelTester tester(&search, QAbstractItemModelTester::FailureReportingMode::QtTest);
        QSignalSpy counted(&search, &SettingsSearch::countChanged);
        search.setCatalog(&catalog);
        QVERIFY(!search.active());
        QCOMPARE(search.rowCount(), 0);
        search.setQuery(u"ssh"_s);
        QVERIFY(search.active());
        QCOMPARE(search.rowCount(), 1);
        QCOMPARE(counted.count(), 1);
        const QVariantMap first = search.get(0);
        QCOMPARE(first.value(u"page"_s).toString(), u"raspberry-pi"_s);
        QCOMPARE(first.value(u"item"_s).toString(), u"ssh"_s);
        QCOMPARE(first.value(u"title"_s).toString(), u"SSH"_s);
        QCOMPARE(first.value(u"subtitle"_s).toString(), u"Raspberry Pi"_s);
        QCOMPARE(first.value(u"glyph"_s).toString(), u"chip"_s);
        QCOMPARE(first.value(u"tint"_s).toString(), u"red"_s);
        QVERIFY(search.get(1).isEmpty());
        search.setQuery(u"  "_s);
        QVERIFY(!search.active());
        QCOMPARE(search.rowCount(), 0);
    }

    void navigatorOpensAndLeavesPages()
    {
        Catalog catalog;
        Navigator navigator;
        navigator.setCatalog(&catalog);
        QSignalSpy pushed(&navigator, &Navigator::pushed);
        QSignalSpy popped(&navigator, &Navigator::popped);
        QSignalSpy highlighted(&navigator, &Navigator::highlighted);
        QCOMPARE(navigator.depth(), 1);
        QVERIFY(!navigator.back());

        QVERIFY(navigator.open(u"display"_s));
        QCOMPARE(navigator.depth(), 2);
        QCOMPARE(navigator.currentPage(), u"display"_s);
        QCOMPARE(pushed.takeFirst(), (QVariantList{u"display"_s, QString()}));

        // The page on top again, at a setting: no new page, a highlight.
        QVERIFY(navigator.open(u"display"_s, u"scale"_s));
        QCOMPARE(navigator.depth(), 2);
        QCOMPARE(navigator.currentItem(), u"scale"_s);
        QCOMPARE(pushed.count(), 0);
        QCOMPARE(highlighted.takeFirst(), QVariantList{u"scale"_s});

        QVERIFY(navigator.open(u"about"_s, u"kernel"_s));
        QCOMPARE(navigator.path(), (QStringList{u"display/scale"_s, u"about/kernel"_s}));

        QVERIFY(navigator.back());
        QCOMPARE(popped.takeFirst(), QVariantList{1});
        QCOMPARE(navigator.currentPage(), u"display"_s);
        navigator.home();
        QCOMPARE(navigator.depth(), 1);
        QCOMPARE(popped.takeFirst(), QVariantList{1});
        QCOMPARE(navigator.currentPage(), QString());
    }

    void navigatorRefusesWhatDoesNotExist()
    {
        Catalog catalog;
        Navigator navigator;
        navigator.setCatalog(&catalog);
        QSignalSpy changed(&navigator, &Navigator::changed);
        QTest::ignoreMessage(QtWarningMsg, "there is no page called \"nowhere\"");
        QVERIFY(!navigator.open(u"nowhere"_s));
        QTest::ignoreMessage(QtWarningMsg, "the page \"about\" has no setting called \"i2c\"");
        QVERIFY(!navigator.open(u"about"_s, u"i2c"_s));
        QCOMPARE(changed.count(), 0);
        QCOMPARE(navigator.depth(), 1);
    }

    void navigatorOpensAPath()
    {
        Catalog catalog;
        Navigator navigator;
        navigator.setCatalog(&catalog);
        QVERIFY(navigator.open(u"sound"_s));
        QSignalSpy popped(&navigator, &Navigator::popped);
        // From the list, whatever was open.
        QVERIFY(navigator.openPath(u"raspberry-pi/i2c"_s));
        QCOMPARE(popped.count(), 1);
        QCOMPARE(navigator.path(), QStringList{u"raspberry-pi/i2c"_s});
        QVERIFY(navigator.openPath(u"about"_s));
        QCOMPARE(navigator.path(), QStringList{u"about"_s});
        QVERIFY(!navigator.openPath(u""_s));
    }

    // Beside the list: a page takes the place of the one there, and the way
    // back is to choose another.
    void navigatorShowsOnePageAtATime()
    {
        Catalog catalog;
        Navigator navigator;
        navigator.setCatalog(&catalog);
        navigator.setSingle(true);
        QStringList seen;
        connect(&navigator, &Navigator::pushed, this,
                [&](const QString &page, const QString &item) { seen.append(u"+"_s + page + u'/' + item); });
        connect(&navigator, &Navigator::popped, this, [&](int count) { seen.append(u"-"_s + QString::number(count)); });
        connect(&navigator, &Navigator::highlighted, this, [&](const QString &item) { seen.append(u"!"_s + item); });
        QVERIFY(navigator.open(u"sound"_s));
        QVERIFY(navigator.open(u"display"_s, u"scale"_s));
        QCOMPARE(seen, (QStringList{u"+sound/"_s, u"-1"_s, u"+display/scale"_s}));
        QCOMPARE(navigator.path(), QStringList{u"display/scale"_s});
        QCOMPARE(navigator.depth(), 2);
        // The one that is there stays, by its path too.
        seen.clear();
        QVERIFY(navigator.open(u"display"_s, u"rotation"_s));
        QVERIFY(navigator.openPath(u"display/scale"_s));
        QCOMPARE(seen, (QStringList{u"!rotation"_s, u"!scale"_s}));
        // What does not exist takes nothing away.
        seen.clear();
        QTest::ignoreMessage(QtWarningMsg, "there is no page called \"nowhere\"");
        QVERIFY(!navigator.openPath(u"nowhere"_s));
        QVERIFY(!navigator.back());
        QCOMPARE(seen, QStringList());
        QCOMPARE(navigator.currentPage(), u"display"_s);
        // In one column again, there is a way back.
        navigator.setSingle(false);
        QVERIFY(navigator.back());
        QCOMPARE(navigator.depth(), 1);
    }

    // Beside the list, a page inside another is over that one: the way back
    // is to it, and the list shows it as the page that is open.
    void navigatorGoesBackToThePageAround()
    {
        Catalog catalog;
        Navigator navigator;
        navigator.setCatalog(&catalog);
        navigator.setSingle(true);
        QStringList seen;
        connect(&navigator, &Navigator::pushed, this, [&](const QString &page) { seen.append(u"+"_s + page); });
        connect(&navigator, &Navigator::popped, this, [&](int count) { seen.append(u"-"_s + QString::number(count)); });
        connect(&navigator, &Navigator::highlighted, this, [&](const QString &item) { seen.append(u"!"_s + item); });
        const auto took = [&] { return std::exchange(seen, QStringList()); };

        QVERIFY(navigator.open(u"general"_s));
        QCOMPARE(navigator.currentRoot(), u"general"_s);
        QVERIFY(navigator.open(u"storage"_s));
        QCOMPARE(took(), (QStringList{u"+general"_s, u"+storage"_s}));
        QCOMPARE(navigator.path(), (QStringList{u"general"_s, u"storage"_s}));
        QCOMPARE(navigator.currentRoot(), u"general"_s);
        QVERIFY(navigator.back());
        QCOMPARE(took(), QStringList{u"-1"_s});
        QCOMPARE(navigator.currentPage(), u"general"_s);
        QVERIFY(!navigator.back());

        // General chosen in the list while one of its pages is open.
        QVERIFY(navigator.open(u"about"_s));
        QVERIFY(navigator.open(u"general"_s));
        QCOMPARE(took(), (QStringList{u"+about"_s, u"-1"_s, u"!"_s}));
        // From one inside to another, as from search: straight there.
        QVERIFY(navigator.open(u"about"_s));
        QVERIFY(navigator.open(u"datetime"_s, u"timezone"_s));
        QCOMPARE(navigator.path(), (QStringList{u"general"_s, u"datetime/timezone"_s}));
        QCOMPARE(took(), (QStringList{u"+about"_s, u"-1"_s, u"+datetime"_s}));
        // Another page takes the place of both.
        QVERIFY(navigator.open(u"sound"_s));
        QCOMPARE(took(), (QStringList{u"-2"_s, u"+sound"_s}));
        QCOMPARE(navigator.currentRoot(), u"sound"_s);
        // Straight to one inside: the one around it is made when it is asked for.
        QVERIFY(navigator.openPath(u"storage"_s));
        QCOMPARE(navigator.path(), QStringList{u"storage"_s});
        QCOMPARE(navigator.currentRoot(), u"general"_s);
        took();
        QVERIFY(navigator.back());
        QCOMPARE(took(), (QStringList{u"-1"_s, u"+general"_s}));
        QCOMPARE(navigator.path(), QStringList{u"general"_s});
    }

    // In one column, back is where one came from.
    void navigatorGoesBackToWhereOneCameFrom()
    {
        Catalog catalog;
        Navigator navigator;
        navigator.setCatalog(&catalog);
        QVERIFY(navigator.open(u"general"_s));
        QVERIFY(navigator.open(u"storage"_s));
        QVERIFY(navigator.back());
        QCOMPARE(navigator.currentPage(), u"general"_s);
        QVERIFY(navigator.back());
        QCOMPARE(navigator.depth(), 1);
        // From search or the command line: from the list.
        QVERIFY(navigator.open(u"storage"_s));
        QVERIFY(navigator.back());
        QCOMPARE(navigator.depth(), 1);
        QCOMPARE(navigator.currentRoot(), QString());
    }
};

QTEST_GUILESS_MAIN(TestSettings)
#include "tst_settings.moc"
