// The home screen's layout (HomeLayout) and search for apps (AppSearch):
// the default layout and its folder rules, moving, folders, pages, saving,
// apps installed and removed, and how search matches and ranks.
#include "appsearch.h"
#include "apps.h"
#include "homelayout.h"
#include "pinned.h"

#include <QAbstractItemModelTester>
#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QSettings>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>

using namespace Qt::StringLiterals;

class TestHome : public QObject
{
    Q_OBJECT

private:
    static constexpr char alpha[] = "Name=Alpha\nGenericName=Code Editor\nKeywords=python;\nExec=alpha %F\n"
                                    "Categories=Development;IDE;\n";
    QTemporaryDir m_root;
    QString m_apps;
    HomeLayout *m_layout = nullptr;

    static void write(const QString &path, const QByteArray &contents)
    {
        QDir().mkpath(QFileInfo(path).absolutePath());
        QFile file(path);
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.write(contents);
    }

    void app(const QString &id, const QByteArray &rest)
    {
        write(m_apps + id, "[Desktop Entry]\nType=Application\n" + rest);
    }

    // Waits for Apps to read the .desktop files again.
    static bool rescanned()
    {
        QSignalSpy spy(Apps::instance(), &Apps::changed);
        return spy.wait(5000);
    }

    QString saved() const { return HomeLayout::savedPath(); }

    // Back to the default layout, with the person's file gone.
    void fresh(int capacity = 24)
    {
        QFile::remove(saved());
        m_layout->setCapacity(capacity);
        m_layout->reload();
    }

    int row(const QString &key) const
    {
        for (int r = 0; r < m_layout->rowCount(); ++r)
            if (m_layout->data(m_layout->index(r), HomeLayout::KeyRole).toString() == key)
                return r;
        return -1;
    }

    QVariant role(const QString &key, int role) const
    {
        return m_layout->data(m_layout->index(row(key)), role);
    }

    QStringList results(AppSearch &search, const QString &query) const
    {
        search.setQuery(query);
        QStringList names;
        for (int r = 0; r < search.rowCount(); ++r)
            names << search.data(search.index(r), AppSearch::NameRole).toString();
        return names;
    }

private Q_SLOTS:
    void initTestCase()
    {
        const QString root = m_root.path();
        qputenv("XDG_DATA_HOME", (root + u"/home/share"_s).toUtf8());
        qputenv("XDG_DATA_DIRS", (root + u"/usr/share"_s).toUtf8());
        qputenv("XDG_CONFIG_HOME", (root + u"/home/config"_s).toUtf8());
        qputenv("XDG_CONFIG_DIRS", (root + u"/etc/xdg"_s).toUtf8());
        qputenv("XDG_CURRENT_DESKTOP", "mFruit:wlroots");
        qputenv("LC_ALL", "C.UTF-8");
        m_apps = root + u"/usr/share/applications/"_s;
        app(u"alpha.desktop"_s, alpha);
        app(u"beta.desktop"_s, "Name=Beta\nGenericName=Image Viewer\nExec=beta-viewer\nCategories=Graphics;Viewer;\n");
        app(u"gamma.desktop"_s, "Name=Gamma\nComment=Change how the desktop looks\nExec=gamma\n"
                                "Categories=Settings;DesktopSettings;\n");
        app(u"delta.desktop"_s, "Name=Delta\nExec=delta\nCategories=Settings;System;\n");
        app(u"eclair.desktop"_s, "Name=\xc3\x89" "clair\nExec=eclair\nCategories=Utility;\n");
        app(u"zeta.desktop"_s, "Name=Zeta\nExec=zeta\nCategories=Game;LogicGame;\n");
        app(u"pinned.desktop"_s, "Name=Pinned\nGenericName=Web Browser\nExec=pinned\nCategories=Network;\n");
        app(u"nodisplay.desktop"_s, "Name=Helper\nExec=helper\nNoDisplay=true\n");
        app(u"kde.desktop"_s, "Name=Konsole\nExec=konsole\nOnlyShowIn=KDE;\n");
        write(root + u"/home/config/mfruitos/shell.conf"_s, "[Dock]\npinned=pinned.desktop\n");
        write(root + u"/etc/xdg/mfruitos/home.json"_s,
              R"({"version": 1, "folders": [
                    {"name": "Settings", "categories": ["Settings"]},
                    {"name": "Utilities", "categories": ["System", "Utility"]},
                    {"name": "Empty", "categories": ["Office"]}]})");
        m_layout = HomeLayout::instance();
        new QAbstractItemModelTester(m_layout, QAbstractItemModelTester::FailureReportingMode::QtTest, this);
    }

    // Two screens, each with a home screen: a page holds what fits both.
    void pagesFitEveryScreen()
    {
        fresh(24);
        QObject large;
        {
            QObject small;
            m_layout->fit(&large, 56);
            QCOMPARE(m_layout->capacity(), 56);
            m_layout->fit(&small, 30);
            QCOMPARE(m_layout->capacity(), 30);
            m_layout->fit(&large, 20);
            QCOMPARE(m_layout->capacity(), 20);
            // No size yet: it does not count.
            m_layout->fit(&large, 0);
            QCOMPARE(m_layout->capacity(), 30);
            m_layout->fit(&large, 56);
        }
        // The small screen has been unplugged.
        QCOMPARE(m_layout->capacity(), 56);
    }

    // A small screen moves icons to another page only while it is there.
    void aSmallScreenLeavesTheLayout()
    {
        fresh(24);
        m_layout->move(m_layout->keyAt(0, 1), 0, 0);
        m_layout->commit();
        const QString arranged = m_layout->describe();
        QCOMPARE(m_layout->pageCount(), 1);
        QObject large;
        m_layout->fit(&large, 24);
        {
            QObject small;
            m_layout->fit(&small, 2);
            QCOMPARE(m_layout->pageCount(), 3);
        }
        QCOMPARE(m_layout->describe(), arranged);
    }

    void folderNames()
    {
        QCOMPARE(HomeLayout::folderName({u"Development"_s, u"Education"_s}, {u"Education"_s}), u"Education"_s);
        QCOMPARE(HomeLayout::folderName({u"Game"_s, u"LogicGame"_s}, {u"Office"_s}), u"Games"_s);
        QCOMPARE(HomeLayout::folderName({u"AudioVideo"_s}, {u"Audio"_s, u"AudioVideo"_s}), u"Sound & Video"_s);
        QCOMPARE(HomeLayout::folderName({u"X-Custom"_s}, {}), u"Folder"_s);
    }

    void defaultLayout()
    {
        fresh();
        // By name, then the folders of the rules; not the pinned app, not
        // the hidden one, not the one for another desktop, no empty folder.
        QCOMPARE(m_layout->describe(), u"[Alpha, Beta, Zeta, Settings{Delta, Gamma}, Utilities{\u00c9clair}]"_s);
        QVERIFY(!m_layout->customised());
        QCOMPARE(m_layout->pageCount(), 1);
        QCOMPARE(m_layout->rowCount(), 5);
        QCOMPARE(m_layout->itemCount(0), 5);
        QCOMPARE(m_layout->keyAt(0, 1), u"app:beta.desktop"_s);
        const QString settings = m_layout->keyAt(0, 3);
        QVERIFY(m_layout->isFolder(settings));
        QCOMPARE(role(settings, HomeLayout::NameRole).toString(), u"Settings"_s);
        const QVariantList apps = role(settings, HomeLayout::AppsRole).toList();
        QCOMPARE(apps.size(), 2);
        QCOMPARE(apps.at(0).toMap().value(u"desktopId"_s).toString(), u"delta.desktop"_s);
        QCOMPARE(role(u"app:alpha.desktop"_s, HomeLayout::IconRole).toString(), QString());
        QVERIFY(!QFile::exists(saved())); // nothing changed: nothing saved
    }

    void pagesHoldWhatFits()
    {
        fresh(2);
        QCOMPARE(m_layout->describe(), u"[Alpha, Beta] [Zeta, Settings{Delta, Gamma}] [Utilities{\u00c9clair}]"_s);
        QCOMPARE(m_layout->pageCount(), 3);
        QCOMPARE(role(u"app:zeta.desktop"_s, HomeLayout::PageRole).toInt(), 1);
        QCOMPARE(role(u"app:zeta.desktop"_s, HomeLayout::SlotRole).toInt(), 0);
        // The default layout fills bigger pages again.
        m_layout->setCapacity(24);
        QCOMPARE(m_layout->pageCount(), 1);
    }

    void moveKeepsRows()
    {
        fresh();
        const int alpha = row(u"app:alpha.desktop"_s);
        QSignalSpy removed(m_layout, &QAbstractItemModel::rowsRemoved);
        QSignalSpy inserted(m_layout, &QAbstractItemModel::rowsInserted);
        m_layout->move(u"app:beta.desktop"_s, 0, 0);
        QCOMPARE(m_layout->describe(), u"[Beta, Alpha, Zeta, Settings{Delta, Gamma}, Utilities{\u00c9clair}]"_s);
        // The rows stay; only where they are changes.
        QCOMPARE(removed.size(), 0);
        QCOMPARE(inserted.size(), 0);
        QCOMPARE(row(u"app:alpha.desktop"_s), alpha);
        QCOMPARE(role(u"app:alpha.desktop"_s, HomeLayout::SlotRole).toInt(), 1);
        QVERIFY(m_layout->customised());
        QVERIFY(!QFile::exists(saved())); // saved when the drag ends
        m_layout->move(u"app:beta.desktop"_s, 0, 3);
        QCOMPARE(m_layout->describe(), u"[Alpha, Zeta, Settings{Delta, Gamma}, Beta, Utilities{\u00c9clair}]"_s);
        m_layout->commit();
        QVERIFY(QFile::exists(saved()));
    }

    void savedLayoutComesBack()
    {
        fresh();
        m_layout->move(u"app:zeta.desktop"_s, 0, 0);
        m_layout->commit();
        QFile file(saved());
        QVERIFY(file.open(QIODevice::ReadOnly));
        const QJsonObject json = QJsonDocument::fromJson(file.readAll()).object();
        QCOMPARE(json.value(u"version"_s).toInt(), 1);
        const QJsonArray page = json.value(u"pages"_s).toArray().at(0).toArray();
        QCOMPARE(page.at(0).toString(), u"zeta.desktop"_s);
        QCOMPARE(page.at(3).toObject().value(u"folder"_s).toString(), u"Settings"_s);
        QCOMPARE(page.at(3).toObject().value(u"apps"_s).toArray().at(1).toString(), u"gamma.desktop"_s);
        m_layout->reload();
        QVERIFY(m_layout->customised());
        QCOMPARE(m_layout->describe(), u"[Zeta, Alpha, Beta, Settings{Delta, Gamma}, Utilities{\u00c9clair}]"_s);
    }

    void brokenFileIsLeftAlone()
    {
        fresh();
        write(saved(), "{ not json");
        m_layout->reload();
        QVERIFY(!m_layout->customised());
        QCOMPARE(m_layout->describe(), u"[Alpha, Beta, Zeta, Settings{Delta, Gamma}, Utilities{\u00c9clair}]"_s);
        QFile file(saved());
        QVERIFY(file.open(QIODevice::ReadOnly));
        QCOMPARE(file.readAll(), QByteArray("{ not json"));
    }

    void newPageAndEmptyPages()
    {
        fresh(3);
        QCOMPARE(m_layout->describe(), u"[Alpha, Beta, Zeta] [Settings{Delta, Gamma}, Utilities{\u00c9clair}]"_s);
        // Onto a new page; the page it leaves stays while the drag goes on.
        const QString utilities = m_layout->keyAt(1, 1);
        m_layout->move(utilities, 2, 0);
        m_layout->move(m_layout->keyAt(1, 0), 2, 0);
        QCOMPARE(m_layout->describe(), u"[Alpha, Beta, Zeta] [] [Settings{Delta, Gamma}, Utilities{\u00c9clair}]"_s);
        QCOMPARE(m_layout->pageCount(), 3);
        m_layout->commit();
        QCOMPARE(m_layout->describe(), u"[Alpha, Beta, Zeta] [Settings{Delta, Gamma}, Utilities{\u00c9clair}]"_s);
        QCOMPARE(m_layout->pageCount(), 2);
        QCOMPARE(role(utilities, HomeLayout::PageRole).toInt(), 1);
    }

    void fullPagePushesOn()
    {
        fresh(3);
        // Onto the full first page: its last app goes to the next page.
        m_layout->move(m_layout->keyAt(1, 1), 0, 0);
        QCOMPARE(m_layout->describe(), u"[Utilities{\u00c9clair}, Alpha, Beta] [Zeta, Settings{Delta, Gamma}]"_s);
        // To the end of a page.
        m_layout->move(u"app:alpha.desktop"_s, 1, -1);
        QCOMPARE(m_layout->describe(), u"[Utilities{\u00c9clair}, Beta] [Zeta, Settings{Delta, Gamma}, Alpha]"_s);
        m_layout->commit();
    }

    void folders()
    {
        fresh();
        // An app dropped on another: a folder in the other's place, named
        // after the other's main category when they share none.
        const QString games = m_layout->makeFolder(u"app:alpha.desktop"_s, u"app:zeta.desktop"_s);
        QVERIFY(games.startsWith(u"folder:"_s));
        QCOMPARE(m_layout->describe(), u"[Beta, Games{Zeta, Alpha}, Settings{Delta, Gamma}, Utilities{\u00c9clair}]"_s);
        QCOMPARE(row(u"app:alpha.desktop"_s), -1);
        QVERIFY(m_layout->addToFolder(u"app:beta.desktop"_s, games));
        QCOMPARE(m_layout->describe(), u"[Games{Zeta, Alpha, Beta}, Settings{Delta, Gamma}, Utilities{\u00c9clair}]"_s);
        // No folder in a folder, and no folder of one app with itself.
        QVERIFY(!m_layout->addToFolder(games, m_layout->keyAt(0, 1)));
        QVERIFY(m_layout->makeFolder(games, m_layout->keyAt(0, 1)).isEmpty());
        m_layout->moveInFolder(games, 2, 0);
        m_layout->renameFolder(games, u"  My   Apps "_s);
        QCOMPARE(m_layout->describe(), u"[My Apps{Beta, Zeta, Alpha}, Settings{Delta, Gamma}, Utilities{\u00c9clair}]"_s);
        m_layout->renameFolder(games, u"   "_s); // an empty name is not taken
        QCOMPARE(role(games, HomeLayout::NameRole).toString(), u"My Apps"_s);
        // Out of the folder, onto the page; the last one out takes the
        // folder away.
        QCOMPARE(m_layout->takeOutOfFolder(games, u"zeta.desktop"_s, 0, 0), u"app:zeta.desktop"_s);
        m_layout->takeOutOfFolder(games, u"beta.desktop"_s, 0, -1);
        QCOMPARE(m_layout->describe(), u"[Zeta, My Apps{Alpha}, Settings{Delta, Gamma}, Utilities{\u00c9clair}, Beta]"_s);
        m_layout->takeOutOfFolder(games, u"alpha.desktop"_s, 0, 1);
        QCOMPARE(m_layout->describe(), u"[Zeta, Alpha, Settings{Delta, Gamma}, Utilities{\u00c9clair}, Beta]"_s);
        QVERIFY(!m_layout->isFolder(games));
        m_layout->commit();
        m_layout->reload();
        QCOMPARE(m_layout->describe(), u"[Zeta, Alpha, Settings{Delta, Gamma}, Utilities{\u00c9clair}, Beta]"_s);
    }

    void appsComeAndGo()
    {
        fresh();
        m_layout->move(u"app:zeta.desktop"_s, 0, 0);
        m_layout->commit();
        // Installed after the layout was saved: at the end.
        app(u"omega.desktop"_s, "Name=Omega\nExec=omega\n");
        QVERIFY(rescanned());
        QCOMPARE(m_layout->describe(), u"[Zeta, Alpha, Beta, Settings{Delta, Gamma}, Utilities{\u00c9clair}, Omega]"_s);
        // Removed: gone from the page, but its place is kept.
        QVERIFY(QFile::remove(m_apps + u"alpha.desktop"_s));
        QVERIFY(rescanned());
        QCOMPARE(m_layout->describe(), u"[Zeta, Beta, Settings{Delta, Gamma}, Utilities{\u00c9clair}, Omega]"_s);
        m_layout->move(u"app:beta.desktop"_s, 0, 0);
        m_layout->commit();
        app(u"alpha.desktop"_s, alpha);
        QVERIFY(rescanned());
        QCOMPARE(m_layout->describe(), u"[Beta, Zeta, Alpha, Settings{Delta, Gamma}, Utilities{\u00c9clair}, Omega]"_s);
        QVERIFY(QFile::remove(m_apps + u"omega.desktop"_s));
        QVERIFY(rescanned());
    }

    // Added to the dock, an app leaves the home screen; taken out, it is
    // there again. The choice is kept, also that there are none.
    void pinsChange()
    {
        fresh();
        Pinned *pinned = Pinned::instance();
        QSignalSpy changed(pinned, &Pinned::changed);
        const auto kept = [] {
            return QSettings(u"mfruitos"_s, u"shell"_s).value(u"Dock/pinned"_s).toStringList();
        };
        QCOMPARE(pinned->apps(), QStringList{u"pinned.desktop"_s});
        QVERIFY(row(u"app:alpha.desktop"_s) >= 0 && row(u"app:pinned.desktop"_s) < 0);
        pinned->add(u"alpha.desktop"_s);
        QCOMPARE(changed.count(), 1);
        QCOMPARE(pinned->apps(), QStringList({u"pinned.desktop"_s, u"alpha.desktop"_s}));
        QCOMPARE(kept(), pinned->apps());
        QCOMPARE(row(u"app:alpha.desktop"_s), -1);
        pinned->add(u"alpha.desktop"_s);
        pinned->add(QString());
        pinned->remove(u"beta.desktop"_s);
        QCOMPARE(changed.count(), 1);

        pinned->remove(u"pinned.desktop"_s);
        QVERIFY(row(u"app:pinned.desktop"_s) >= 0);
        pinned->remove(u"alpha.desktop"_s);
        QVERIFY(row(u"app:alpha.desktop"_s) >= 0);
        // None, and not the defaults, after a restart too.
        QCOMPARE(pinned->apps(), QStringList());
        pinned->add(u"pinned.desktop"_s);
        pinned->remove(u"pinned.desktop"_s);
        pinned->reload();
        QCOMPARE(pinned->apps(), QStringList());
        // Settings' Put the Dock Back: what the shell came with, and nothing
        // of the person's left.
        pinned->reset();
        QCOMPARE(pinned->apps(), Pinned::defaults());
        QVERIFY(!QSettings(u"mfruitos"_s, u"shell"_s).contains(u"Dock/pinned"_s));
        const QStringList first = pinned->apps();
        for (const QString &id : first)
            pinned->remove(id);
        QCOMPARE(pinned->apps(), QStringList());

        // In a layout of the person's own it goes back to its place.
        m_layout->move(u"app:alpha.desktop"_s, 0, 0);
        m_layout->commit();
        const QString before = m_layout->describe();
        pinned->add(u"alpha.desktop"_s);
        QVERIFY(m_layout->describe() != before);
        pinned->remove(u"alpha.desktop"_s);
        QCOMPARE(m_layout->describe(), before);
        pinned->add(u"pinned.desktop"_s);
        fresh();
    }

    void searchFolds()
    {
        QCOMPARE(AppSearch::fold(u"\u00c9clair"_s), u"eclair"_s);
        QCOMPARE(AppSearch::words(u"TextEditor Pro-2"_s), (QStringList{u"text"_s, u"editor"_s, u"pro"_s, u"2"_s}));
    }

    void searchMatchesAndRanks()
    {
        AppSearch search;
        new QAbstractItemModelTester(&search, QAbstractItemModelTester::FailureReportingMode::QtTest, &search);
        QCOMPARE(results(search, QString()), QStringList());
        QCOMPARE(results(search, u"al"_s), QStringList{u"Alpha"_s});
        QCOMPARE(results(search, u"ECL"_s), QStringList{u"\u00c9clair"_s});        // case and accents
        QCOMPARE(results(search, u"viewer"_s), QStringList{u"Beta"_s});          // generic name, program
        QCOMPARE(results(search, u"python"_s), QStringList{u"Alpha"_s});         // keyword
        QCOMPARE(results(search, u"desktop looks"_s), QStringList{u"Gamma"_s});  // comment, every word
        QCOMPARE(results(search, u"logic"_s), QStringList{u"Zeta"_s});           // a category's word
        // The settings by category, the pinned app (search has every app),
        // never the hidden one or the one for another desktop.
        QCOMPARE(results(search, u"settings"_s), (QStringList{u"Delta"_s, u"Gamma"_s}));
        QCOMPARE(results(search, u"web"_s), QStringList{u"Pinned"_s});
        QCOMPARE(results(search, u"helper"_s), QStringList());
        QCOMPARE(results(search, u"konsole"_s), QStringList());
        QCOMPARE(results(search, u"alpha nothing"_s), QStringList());
        // The name first: "e" begins Éclair's name and is in Beta's, Delta's
        // and Zeta's, and begins words of Alpha's generic name.
        const QStringList e = results(search, u"e"_s);
        QCOMPARE(e.first(), u"\u00c9clair"_s);
        QCOMPARE(e.mid(1, 3), (QStringList{u"Beta"_s, u"Zeta"_s, u"Delta"_s}));
        search.setLimit(2);
        QCOMPARE(search.rowCount(), 2);
        QCOMPARE(search.desktopIdAt(0), u"eclair.desktop"_s);
        QCOMPARE(search.desktopIdAt(5), QString());
    }
};

QTEST_GUILESS_MAIN(TestHome)
#include "tst_home.moc"
