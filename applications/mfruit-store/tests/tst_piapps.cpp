// The apps of Pi-Apps: which there are, what is known of them, and installing
// and removing one through the plugin's script, here a stand-in.
#include "piapps.h"
#include "piappssoftware.h"
#include "store.h"
#include "testbus.h"
#include "testcatalogue.h"
#include "testpiapps.h"

#include <QSignalSpy>
#include <QTest>

using namespace Qt::StringLiterals;

class TestPiAppsSource : public QObject
{
    Q_OBJECT

    static QStringList names(const QList<StoreApp> &apps)
    {
        QStringList names;
        for (const StoreApp &app : apps)
            names << app.name;
        return names;
    }

private Q_SLOTS:
    void initTestCase()
    {
        Store::updatesMs = -1;
        TestBus::isolate();
        TestCatalogue::isolate();
    }
    void init() { TestPiApps::add(); }

    void nothingWithoutThePlugin()
    {
        TestPiApps::takeAway();
        QVERIFY(!PiApps::there());
        QCOMPARE(PiApps::read(AppCatalogue::read()), QList<StoreApp>());
        QCOMPARE(PiApps::installed(), QSet<QString>());
    }

    void thoseThatFit()
    {
        QVERIFY(PiApps::there());
        QCOMPARE(names(PiApps::read(AppCatalogue::read())),
                 (QStringList{u"Asks"_s, u"Broken"_s, u"Obsidian"_s, u"Waits"_s, u"Zoo"_s}));
    }

    void whatItSaysOfOne()
    {
        const StoreApp app = PiApps::read({}).at(names(PiApps::read({})).indexOf(u"Obsidian"_s));
        QCOMPARE(app.id, u"pi-apps:Obsidian"_s);
        QCOMPARE(app.package, app.id);
        QCOMPARE(app.origin, PiApps::origin);
        QCOMPARE(app.summary, u"Powerful knowledge base"_s);
        // The menu it speaks of is another desktop's.
        QCOMPARE(app.description, u"Notes & <links>.\n\nTo run from Terminal: obsidian"_s);
        QVERIFY(app.iconFile.endsWith(u"/apps/Obsidian/icon-64.png"_s));
        QCOMPARE(app.nameWords, QStringList{u"obsidian"_s});
        QCOMPARE(app.categories, QStringList{u"office"_s});
        // It is text already, not AppStream's markup.
        AppList list;
        list.setApps({app});
        QCOMPARE(list.app(app.id).value(u"description"_s).toString(), app.description);
        QCOMPARE(list.data(list.index(0), AppList::OriginRole).toString(), QString(PiApps::origin));
    }

    void installsAndRemoves()
    {
        PiAppsSoftware app(u"Obsidian"_s);
        QCOMPARE(app.state(), Software::Available);
        QVERIFY(!app.removable() && !app.busy());
        app.install();
        QCOMPARE(app.activity(), Software::Preparing);
        QVERIFY(app.canCancel());
        QTRY_COMPARE(app.activity(), Software::Installing);
        QVERIFY(!app.canCancel());
        // Colours are gone, and a line that was written over is its last.
        QTRY_COMPARE(app.output(), u"Installing Obsidian\n100%"_s);
        QCOMPARE(app.lastLine(), u"100%"_s);
        TestPiApps::release();
        QTRY_VERIFY(!app.busy());
        QCOMPARE(app.state(), Software::Installed);
        QCOMPARE(app.problem(), QString());
        QCOMPARE(app.opens(), u"obsidian.desktop"_s);
        QCOMPARE(PiApps::installed(), QSet<QString>{u"pi-apps:Obsidian"_s});
        QVERIFY(app.removable());
        // It may be over before one looks.
        QSet<int> activities;
        connect(&app, &Software::changed, this, [&] { activities << app.activity(); });
        app.remove();
        QTRY_COMPARE(app.state(), Software::Available);
        QVERIFY(activities.contains(Software::Removing) && !activities.contains(Software::Installing));
        QVERIFY(!app.removable() && app.opens().isEmpty());
    }

    void saysWhatWentWrong()
    {
        PiAppsSoftware app(u"Broken"_s);
        app.install();
        QTRY_VERIFY(!app.busy());
        QCOMPARE(app.state(), Software::Available);
        QVERIFY(app.problem().contains(u"Broken could not be installed"_s));
        QCOMPARE(app.lastLine(), u"E: it went wrong"_s);
        // Until it is tried again.
        app.install();
        QCOMPARE(app.problem(), QString());
        QCOMPARE(app.output(), QString());
        QTRY_VERIFY(!app.busy());
    }

    void aPasswordPutAwayIsNoFailure()
    {
        PiAppsSoftware app(u"Asks"_s);
        app.install();
        QTRY_VERIFY(!app.busy());
        QCOMPARE(app.problem(), QString());
        QCOMPARE(app.state(), Software::Available);
    }

    void waitsAndCanBeCancelled()
    {
        PiAppsSoftware app(u"Waits"_s);
        app.install();
        QTRY_COMPARE(app.activity(), Software::Waiting);
        QVERIFY(app.canCancel() && app.waiting());
        app.cancel();
        QTRY_VERIFY(!app.busy());
        QCOMPARE(app.problem(), QString());
        QCOMPARE(app.state(), Software::Available);
    }

    void oneThatFailedHalfwayCanBeRemoved()
    {
        TestPiApps::setStatus(u"Broken"_s, u"corrupted"_s);
        PiAppsSoftware app(u"Broken"_s);
        QCOMPARE(app.state(), Software::Available);
        QVERIFY(app.removable());
    }

    void aPowerCutIsSaid()
    {
        TestPiApps::setUnfinished(u"Obsidian"_s);
        PiAppsSoftware app(u"Obsidian"_s);
        QVERIFY(app.problem().contains(u"interrupted"_s));
        QVERIFY(app.removable());
    }

    void withTheOthersInTheStore()
    {
        TestPiApps::setStatus(u"Zoo"_s, u"installed"_s);
        Store store;
        QTRY_COMPARE(store.apps()->total(), 16);
        const QString zoo = store.apps()->find(u"pi-apps:Zoo"_s);
        store.apps()->setFilter(u"installed"_s);
        QTRY_COMPARE(store.apps()->rowCount(), 1);
        QCOMPARE(store.apps()->idAt(0), zoo);
        Software *obsidian = store.package(u"pi-apps:Obsidian"_s);
        QVERIFY(obsidian != nullptr);
        obsidian->install();
        QVERIFY(store.busy());
        TestPiApps::release();
        QTRY_VERIFY(!store.busy());
        // It is there too, in its place by name.
        QTRY_COMPARE(store.apps()->idAt(0), u"pi-apps:Obsidian"_s);
    }

    void fetchedWhenThePluginComes()
    {
        TestPiApps::takeAway();
        PiApps::setOffered(true);
        Store store;
        QTRY_COMPARE(store.apps()->total(), 12);
        const QVariantMap itself = store.apps()->app(store.apps()->find(u"mfruitos-store-pi-apps"_s));
        QCOMPARE(itself.value(u"name"_s).toString(), u"Pi-Apps"_s);
        QVERIFY(itself.value(u"description"_s).toString().contains(u"full control of this computer"_s));
        TestPiApps::add(false);
        PiApps::setOffered(true);
        TestCatalogue::setInstalled({{u"mfruitos-store-pi-apps"_s, u"0.4"_s}});
        QTRY_COMPARE(store.apps()->total(), 17);
        // And they go with it.
        TestPiApps::takeAway();
        PiApps::setOffered(true);
        TestCatalogue::setInstalled({});
        QTRY_COMPARE(store.apps()->total(), 12);
    }
};

QTEST_MAIN(TestPiAppsSource)

#include "tst_piapps.moc"
