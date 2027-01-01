// The apps in mFruit OS's own format: which there are, the category "mFruit",
// and installing, updating and removing one through mfruit-app, here a stand-in.
#include "mfruitapps.h"
#include "mfruitappsoftware.h"
#include "store.h"
#include "testbus.h"
#include "testcatalogue.h"
#include "testmfruitapps.h"

#include <QSignalSpy>
#include <QTest>

using namespace Qt::StringLiterals;

class TestMFruitAppsSource : public QObject
{
    Q_OBJECT

    const QString maker = u"org.mfruitos.Maker"_s;
    const QString guest = u"org.example.Guest"_s;

private Q_SLOTS:
    void initTestCase()
    {
        Store::updatesMs = -1;
        TestBus::isolate();
        TestCatalogue::isolate();
    }
    void init() { TestMFruitApps::add(); }

    void nothingWithoutTheProgram()
    {
        TestMFruitApps::takeAway();
        MFruitApps source;
        source.refresh(true);
        QVERIFY(source.apps().isEmpty() && source.installed().isEmpty());
        Store store;
        QTRY_COMPARE(store.apps()->total(), 11);
        QVERIFY(store.apps()->categories().first().toMap().value(u"id"_s) != u"mfruit"_s);
    }

    void whatItSaysOfThem()
    {
        MFruitApps source;
        QSignalSpy refreshed(&source, &MFruitApps::refreshed);
        source.refresh(false);
        QVERIFY(refreshed.wait());
        // Not the one for another computer.
        QCOMPARE(source.apps().size(), 2);
        const StoreApp app = source.apps().constFirst();
        QCOMPARE(app.id, maker);
        QCOMPARE(app.package, u"mfruit:"_s + maker);
        QCOMPARE(app.origin, MFruitApps::origin);
        QCOMPARE(app.summary, u"Maker for you"_s);
        QCOMPARE(app.desktopId, maker + u".desktop"_s);
        QVERIFY(app.iconFile.endsWith(u"/maker.svg"_s));
        QCOMPARE(app.nameWords, QStringList{u"maker"_s});
        QCOMPARE(app.categories, (QStringList{u"mfruit"_s, u"coding"_s}));
        QCOMPARE(app.uses, (QStringList{u"Boards connected by USB"_s, u"Your files"_s, u"2 network ports"_s}));
        // Made by someone else: in a category like any app.
        QCOMPARE(source.apps().constLast().categories, QStringList{u"tools"_s});
    }

    void aCategoryOfTheirOwn()
    {
        Store store;
        QTRY_COMPARE(store.apps()->total(), 13);
        const QVariantMap first = store.apps()->categories().constFirst().toMap();
        QCOMPARE(first.value(u"id"_s).toString(), u"mfruit"_s);
        QCOMPARE(first.value(u"name"_s).toString(), u"mFruit"_s);
        QCOMPARE(first.value(u"count"_s).toInt(), 1);
        store.apps()->setFilter(u"mfruit"_s);
        QCOMPARE(store.apps()->rowCount(), 1);
        QCOMPARE(store.apps()->idAt(0), maker);
        // Its page says what it is for.
        QCOMPARE(store.apps()->app(maker).value(u"category"_s).toString(), u"Coding"_s);
        store.apps()->setFilter(u"coding"_s);
        QVERIFY(store.apps()->rowCount() > 1);
    }

    void fetchedAfterAStart()
    {
        TestMFruitApps::add(false);
        Store store;
        QTRY_COMPARE(store.apps()->total(), 13);
    }

    void whatIsKnownDoesNotWaitForTheWeb()
    {
        TestMFruitApps::setSlow(true);
        Store store;
        QVERIFY(!store.complete());
        QTRY_COMPARE(store.apps()->total(), 13);
        QTRY_VERIFY(store.complete());
        TestMFruitApps::setVersion(u"1.1"_s);
        TestMFruitApps::setSlow(false);
        QTRY_COMPARE(store.package(maker)->version(), u"1.1"_s);
    }

    void installsOpensAndRemoves()
    {
        Store store;
        QTRY_COMPARE(store.apps()->total(), 13);
        Software *app = store.package(maker);
        QVERIFY(app != nullptr);
        QCOMPARE(app->state(), Software::Available);
        QCOMPARE(app->version(), u"1.0"_s);
        QCOMPARE(app->downloadSize(), packagelogic::sizeText(300000));
        QVERIFY(!app->removable());
        app->install();
        QCOMPARE(app->activity(), Software::Installing);
        QVERIFY(store.busy() && app->canCancel());
        // Never installed and not busy at once: the button would flicker.
        bool flickered = false;
        connect(app, &Software::changed, this, [&] { flickered |= !app->busy() && app->state() != Software::Installed; });
        TestMFruitApps::release();
        QTRY_VERIFY(!app->busy());
        QVERIFY(!flickered);
        QCOMPARE(app->state(), Software::Installed);
        QCOMPARE(app->problem(), QString());
        QCOMPARE(app->opens(), maker + u".desktop"_s);
        QVERIFY(app->removable() && !store.busy());
        store.apps()->setFilter(u"installed"_s);
        QTRY_COMPARE(store.apps()->rowCount(), 1);

        app->remove();
        QCOMPARE(app->activity(), Software::Removing);
        QVERIFY(!app->canCancel());
        QTRY_VERIFY(!app->busy());
        QCOMPARE(app->state(), Software::Available);
        QTRY_COMPARE(store.apps()->rowCount(), 0);
    }

    void canBeCancelled()
    {
        Store store;
        QTRY_COMPARE(store.apps()->total(), 13);
        Software *app = store.package(maker);
        app->install();
        app->cancel();
        QTRY_VERIFY(!app->busy());
        QCOMPARE(app->state(), Software::Available);
        QCOMPARE(app->problem(), QString());
    }

    void saysWhatWentWrong()
    {
        TestMFruitApps::setInstalled(guest, u"2.0"_s);
        Store store;
        QTRY_COMPARE(store.apps()->total(), 13);
        Software *app = store.package(guest);
        QCOMPARE(app->state(), Software::Installed);
        app->remove();
        QTRY_VERIFY(!app->busy());
        QCOMPARE(app->problem(), u"Guest could not be removed: Guest is open: close it first."_s);
        QCOMPARE(app->state(), Software::Installed);
    }

    void updates()
    {
        TestMFruitApps::setInstalled(maker, u"1.0"_s);
        TestMFruitApps::setVersion(u"1.1"_s);
        Store store;
        QTRY_COMPARE(store.appUpdateCount(), 1);
        QCOMPARE(store.updateCount(), 1);
        store.apps()->setFilter(u"updates"_s);
        QTRY_COMPARE(store.apps()->rowCount(), 1);
        Software *app = store.package(maker);
        QCOMPARE(app->version(), u"1.0"_s);
        QCOMPARE(app->newVersion(), u"1.1"_s);
        store.updateApps();
        QVERIFY(app->busy());
        TestMFruitApps::release();
        QTRY_COMPARE(store.appUpdateCount(), 0);
        QCOMPARE(store.updateCount(), 0);
        QCOMPARE(app->version(), u"1.1"_s);
        QCOMPARE(app->newVersion(), QString());
    }

    void goesBackToTheVersionBefore()
    {
        TestMFruitApps::setVersion(u"1.1"_s);
        TestMFruitApps::setInstalled(maker, u"1.1"_s);
        Store store;
        QTRY_COMPARE(store.apps()->total(), 13);
        Software *app = store.package(maker);
        QCOMPARE(app->versionBefore(), QString());
        TestMFruitApps::setBefore(u"1.0"_s);
        app->look();
        QTRY_COMPARE(app->versionBefore(), u"1.0"_s);
        app->goBack();
        QVERIFY(app->busy());
        QTRY_VERIFY(!app->busy());
        QCOMPARE(app->problem(), QString());
        QCOMPARE(app->version(), u"1.0"_s);
        QCOMPARE(app->versionBefore(), QString());
        // The newer one is an update again.
        QCOMPARE(app->newVersion(), u"1.1"_s);
    }

    void saysWhyItCannotGoBack()
    {
        TestMFruitApps::setVersion(u"1.1"_s);
        TestMFruitApps::setInstalled(maker, u"1.1"_s);
        TestMFruitApps::setBefore(u"1.0"_s);
        TestMFruitApps::setBroken();
        Store store;
        QTRY_COMPARE(store.apps()->total(), 13);
        Software *app = store.package(maker);
        app->goBack();
        QTRY_VERIFY(!app->busy());
        QCOMPARE(app->problem(), u"Maker could not go back to version 1.0: Maker is open: close it first."_s);
        QCOMPARE(app->version(), u"1.1"_s);
    }

    void anAppOfSomeoneElsesIsSeenFirst()
    {
        // From a list, without the page that says what it uses.
        Store store;
        QTRY_COMPARE(store.apps()->total(), 13);
        QSignalSpy failed(&store, &Store::getFailed);
        store.get(guest);
        QCOMPARE(failed.count(), 1);
        QVERIFY(failed.at(0).at(2).toString().contains(u"Open its page"_s));
        QVERIFY(!store.busy());
        TestMFruitApps::release();
        store.get(maker);
        QVERIFY(store.busy());
        QTRY_VERIFY(!store.busy());
        QCOMPARE(failed.count(), 1);
    }
};

QTEST_MAIN(TestMFruitAppsSource)

#include "tst_mfruitapps.moc"
