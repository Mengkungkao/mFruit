// The apps of the Default Apps page (DefaultApps) with desktop files and lists
// of the test's own: what opens what at first, what can be chosen, and what
// choosing writes, which every app goes by (GIO).
#include "defaultapps.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QRegularExpression>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>

#undef signals
#include <gio/gio.h>

using namespace Qt::StringLiterals;

class TestDefaultApps : public QObject
{
    Q_OBJECT

private:
    QTemporaryDir m_root;

    void write(const QString &path, const QByteArray &contents) const
    {
        const QString file = m_root.filePath(path);
        QVERIFY(QDir().mkpath(QFileInfo(file).path()));
        QFile out(file);
        QVERIFY(out.open(QIODevice::WriteOnly));
        out.write(contents);
    }
    void app(const QString &id, const QByteArray &name, const QByteArray &more = {}) const
    {
        write(u"usr/applications/"_s + id, "[Desktop Entry]\nType=Application\nName=" + name + "\nIcon=" + name.toLower()
                                               + "\nExec=sh %U\n" + more);
    }
    static QString now(const DefaultApps &apps, const QString &kind)
    {
        return apps.apps().value(kind).toMap().value(u"id"_s).toString();
    }
    static QStringList ids(const DefaultApps &apps, const QString &kind)
    {
        QStringList out;
        for (const QVariant &one : apps.choices(kind))
            out << one.toMap().value(u"id"_s).toString();
        return out;
    }
    // As any other app would be told.
    static QString forType(const char *type)
    {
        GAppInfo *app = g_app_info_get_default_for_type(type, FALSE);
        const QString id = app ? QString::fromUtf8(g_app_info_get_id(app)) : QString();
        g_clear_object(&app);
        return id;
    }

private Q_SLOTS:
    void initTestCase()
    {
        // Before GIO looks: it looks once.
        qputenv("XDG_CONFIG_HOME", m_root.filePath(u"config"_s).toUtf8());
        qputenv("XDG_CONFIG_DIRS", m_root.filePath(u"etc"_s).toUtf8());
        qputenv("XDG_DATA_HOME", m_root.filePath(u"home"_s).toUtf8());
        qputenv("XDG_DATA_DIRS", m_root.filePath(u"usr"_s).toUtf8());
        qputenv("MFRUIT_OS_APPLICATIONS", m_root.filePath(u"os"_s).toUtf8());
        qputenv("XDG_CURRENT_DESKTOP", "mFruit:wlroots");
        QDir().mkpath(m_root.filePath(u"config"_s));
        app(u"web.desktop"_s, "Web");
        app(u"surf.desktop"_s, "Surf");
        app(u"photos.desktop"_s, "Photos");
        // Not for choosing: one in a terminal, one for other desktops, one
        // that the menus do not show, and one that mFruit OS hides.
        app(u"vi.desktop"_s, "Vi", "Terminal=true\n");
        app(u"k.desktop"_s, "K", "OnlyShowIn=KDE;\n");
        app(u"magick.desktop"_s, "Magick", "NoDisplay=true\n");
        app(u"pref.desktop"_s, "Pref");
        write(u"os/pref.desktop"_s, "[Desktop Entry]\nType=Application\nName=Pref\nExec=sh\nHidden=true\n");
        // One that mFruit OS has another name for.
        app(u"fm.desktop"_s, "PCMan");
        write(u"os/fm.desktop"_s, "[Desktop Entry]\nType=Application\nName=Files\nIcon=folder\nExec=sh\n");
        // What update-desktop-database makes of the files' MimeType lines.
        write(u"usr/applications/mimeinfo.cache"_s,
              "[MIME Cache]\n"
              "x-scheme-handler/http=surf.desktop;web.desktop;\n"
              "x-scheme-handler/https=surf.desktop;web.desktop;\n"
              "text/html=surf.desktop;web.desktop;\n"
              "image/png=k.desktop;magick.desktop;photos.desktop;pref.desktop;\n"
              "image/jpeg=magick.desktop;photos.desktop;\n"
              "image/gif=magick.desktop;\n"
              "text/plain=vi.desktop;\n"
              "video/mp4=magick.desktop;\n"
              "inode/directory=fm.desktop;\n");
        // What mFruit OS comes with (mfruitos-desktop), in a folder of
        // XDG_CONFIG_DIRS: a list there may add apps for a type, and a
        // "mfruit-mimeapps.list" may not.
        write(u"etc/mimeapps.list"_s,
              "[Default Applications]\n"
              "x-scheme-handler/http=web.desktop\nx-scheme-handler/https=web.desktop\ntext/html=web.desktop\n"
              "image/png=web.desktop\nimage/jpeg=web.desktop\nimage/gif=web.desktop\n"
              "[Added Associations]\n"
              "image/png=web.desktop\nimage/jpeg=web.desktop\nimage/gif=web.desktop\n");
    }

    void whatOpensAtFirst()
    {
        DefaultApps apps;
        QCOMPARE(now(apps, u"browser"_s), u"web.desktop"_s);
        QCOMPARE(now(apps, u"pictures"_s), u"web.desktop"_s);
        const QVariantMap files = apps.apps().value(u"folders"_s).toMap();
        QCOMPARE(files.value(u"id"_s).toString(), u"fm.desktop"_s);
        QCOMPARE(files.value(u"name"_s).toString(), u"Files"_s);
        QCOMPARE(files.value(u"icon"_s).toString(), u"folder"_s);
        // Nothing, or nothing that a person would choose.
        for (const QString &kind : {u"email"_s, u"pdf"_s, u"music"_s, u"videos"_s, u"text"_s}) {
            QCOMPARE(now(apps, kind), QString());
            QCOMPARE(ids(apps, kind), QStringList());
        }
        QCOMPARE(apps.apps().size(), 8);
    }

    void whatCanBeChosen()
    {
        DefaultApps apps;
        QCOMPARE(ids(apps, u"browser"_s), (QStringList{u"surf.desktop"_s, u"web.desktop"_s}));
        QCOMPARE(ids(apps, u"pictures"_s), (QStringList{u"photos.desktop"_s, u"web.desktop"_s}));
        QCOMPARE(apps.choices(u"pictures"_s).last().toMap().value(u"current"_s).toBool(), true);
        QCOMPARE(apps.choices(u"pictures"_s).first().toMap().value(u"current"_s).toBool(), false);
        QCOMPARE(ids(apps, u"nothing"_s), QStringList());
    }

    void choosing()
    {
        DefaultApps apps;
        QSignalSpy changed(&apps, &DefaultApps::appsChanged);
        QSignalSpy failed(&apps, &DefaultApps::failed);
        QVERIFY(apps.choose(u"browser"_s, u"surf.desktop"_s));
        QCOMPARE(changed.count(), 1);
        QCOMPARE(now(apps, u"browser"_s), u"surf.desktop"_s);
        // Every kind of link, for every app.
        QCOMPARE(forType("x-scheme-handler/http"), u"surf.desktop"_s);
        QCOMPARE(forType("x-scheme-handler/https"), u"surf.desktop"_s);
        QCOMPARE(forType("text/html"), u"surf.desktop"_s);

        // The pictures it does not open stay with the app before it.
        QVERIFY(apps.choose(u"pictures"_s, u"photos.desktop"_s));
        QCOMPARE(forType("image/png"), u"photos.desktop"_s);
        QCOMPARE(forType("image/jpeg"), u"photos.desktop"_s);
        QCOMPARE(forType("image/gif"), u"web.desktop"_s);

        // In the person's own file, and there is a way back.
        QFile file(m_root.filePath(u"config/mimeapps.list"_s));
        QVERIFY(file.open(QIODevice::ReadOnly));
        QVERIFY(file.readAll().contains("image/png=photos.desktop"));
        // The one before is still there to choose, though its own desktop
        // file says nothing of pictures.
        QCOMPARE(ids(apps, u"pictures"_s), (QStringList{u"photos.desktop"_s, u"web.desktop"_s}));
        QVERIFY(apps.choose(u"pictures"_s, u"web.desktop"_s));
        QCOMPARE(forType("image/png"), u"web.desktop"_s);
        DefaultApps again;
        QCOMPARE(now(again, u"browser"_s), u"surf.desktop"_s);
        QCOMPARE(now(again, u"pictures"_s), u"web.desktop"_s);
        QCOMPARE(failed.count(), 0);
    }

    void whatCannotBeChosen()
    {
        DefaultApps apps;
        QSignalSpy failed(&apps, &DefaultApps::failed);
        const QVariantMap before = apps.apps();
        QTest::ignoreMessage(QtWarningMsg, QRegularExpression(u"default apps: text"_s));
        QVERIFY(!apps.choose(u"text"_s, u"vi.desktop"_s));
        QTest::ignoreMessage(QtWarningMsg, QRegularExpression(u"default apps: music"_s));
        QVERIFY(!apps.choose(u"music"_s, u"web.desktop"_s));
        QCOMPARE(failed.count(), 2);
        QCOMPARE(apps.apps(), before);
    }
};

QTEST_GUILESS_MAIN(TestDefaultApps)
#include "tst_defaultapps.moc"
