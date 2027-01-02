// StartupApps: what ~/.config/autostart opens once the desktop is there, once
// a login, one after another; and telling of an app that added itself. The
// apps are scripts of the test's own.
#include "apps.h"
#include "notifications.h"
#include "startupapps.h"

#include <QDir>
#include <QFile>
#include <QSettings>
#include <QSignalSpy>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QTest>

using namespace Qt::StringLiterals;

class TestStartupApps : public QObject
{
    Q_OBJECT

private:
    QTemporaryDir m_root;
    std::unique_ptr<Notifications> m_notifications;
    std::unique_ptr<StartupApps> m_startup;

    QString autostart(const QString &name) const { return m_root.filePath(u"config/autostart/"_s + name); }
    // The service's runtime folder, which systemd empties at log out.
    QString session() const { return m_root.filePath(u"session"_s); }

    static void write(const QString &path, const QByteArray &contents)
    {
        QDir().mkpath(QFileInfo(path).absolutePath());
        QFile file(path);
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.write(contents);
    }
    // An app that leaves its name and its arguments in a file.
    QByteArray app(const QByteArray &name, const QByteArray &more = {}) const
    {
        return "[Desktop Entry]\nType=Application\nName=" + name + "\nIcon=" + name.toLower() + "\nExec="
               + m_root.filePath(u"app"_s).toUtf8() + ' ' + name.toLower() + '\n' + more;
    }
    QStringList opened() const
    {
        QFile file(m_root.filePath(u"opened"_s));
        return file.open(QIODevice::ReadOnly) ? QString::fromUtf8(file.readAll()).split(u'\n', Qt::SkipEmptyParts)
                                              : QStringList();
    }
    void make(const QString &runtime)
    {
        m_startup = std::make_unique<StartupApps>(Apps::instance(), m_notifications.get(), runtime);
        m_startup->setPause(20);
    }
    QVariant at(int row, int role) const { return m_notifications->data(m_notifications->index(row), role); }

private Q_SLOTS:
    void initTestCase()
    {
        qputenv("XDG_CONFIG_HOME", m_root.filePath(u"config"_s).toUtf8());
        qputenv("XDG_DATA_HOME", m_root.filePath(u"data"_s).toUtf8());
        qputenv("XDG_DATA_DIRS", m_root.filePath(u"usr"_s).toUtf8());
        qputenv("MFRUIT_OS_APPLICATIONS", m_root.filePath(u"os"_s).toUtf8());
        qputenv("XDG_CURRENT_DESKTOP", "mFruit:wlroots");
        // No systemd: the apps start as they are.
        qputenv("XDG_RUNTIME_DIR", m_root.filePath(u"runtime"_s).toUtf8());
        write(m_root.filePath(u"app"_s), "#!/bin/sh\necho \"$@\" >> \"" + m_root.filePath(u"opened"_s).toUtf8() + "\"\n");
        QVERIFY(QFile::setPermissions(m_root.filePath(u"app"_s), QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner));
        write(m_root.filePath(u"usr/applications/pen.desktop"_s), app("Pen"));
        write(m_root.filePath(u"usr/applications/org.mfruitos.Settings.desktop"_s), app("Settings"));
        QVERIFY(Apps::instance()->find(u"pen.desktop"_s));
    }
    void init()
    {
        m_startup.reset();
        QDir(m_root.filePath(u"config"_s)).removeRecursively();
        QDir(session()).removeRecursively();
        QDir().mkpath(session());
        QFile::remove(m_root.filePath(u"opened"_s));
        m_notifications = std::make_unique<Notifications>(false);
    }

    void opensThemOnce()
    {
        write(autostart(u"b.desktop"_s), app("Bee", "X-mFruit-Choice=on\n"));
        write(autostart(u"a.desktop"_s), app("Ant", "X-mFruit-Choice=on\n"));
        // Turned off, in both ways.
        write(autostart(u"c.desktop"_s), app("Cat", "Hidden=true\n"));
        write(autostart(u"d.desktop"_s), app("Dog", "X-GNOME-Autostart-enabled=false\n"));
        // Another desktop's, one that is not installed any more, and no app.
        write(autostart(u"e.desktop"_s), app("Eel", "OnlyShowIn=KDE;\n"));
        write(autostart(u"f.desktop"_s), "[Desktop Entry]\nType=Application\nName=Fox\nExec=/nonexistent/fox\n");
        write(autostart(u"g.desktop"_s), "no desktop file");
        make(session());
        QTest::qWait(60);
        QCOMPARE(opened(), QStringList());
        QSignalSpy finished(m_startup.get(), &StartupApps::finished);
        m_startup->begin();
        m_startup->begin();
        QTRY_COMPARE(finished.count(), 1);
        QTRY_COMPARE(opened(), (QStringList{u"ant"_s, u"bee"_s}));

        // The shell came back after a crash: they are open already.
        make(session());
        m_startup->begin();
        QTest::qWait(100);
        QCOMPARE(opened().size(), 2);

        // The next login.
        QDir(session()).removeRecursively();
        QDir().mkpath(session());
        make(session());
        m_startup->begin();
        QTRY_COMPARE(opened().size(), 4);
    }

    // Run by hand, beside the real one or for a test: nothing opens.
    void notWithoutItsService()
    {
        write(autostart(u"a.desktop"_s), app("Ant", "X-mFruit-Choice=on\n"));
        make({});
        m_startup->begin();
        QTest::qWait(100);
        QCOMPARE(opened(), QStringList());
    }

    // One that Settings added opens as the app is installed now, whatever
    // the copy says; once the app is gone nothing opens.
    void addedOnesFollowTheApp()
    {
        write(autostart(u"pen.desktop"_s),
              "[Desktop Entry]\nType=Application\nName=Pen\nExec=/old/pen\nX-mFruit-Added=true\nX-mFruit-Choice=on\n");
        write(autostart(u"gone.desktop"_s), app("Gone", "X-mFruit-Added=true\nX-mFruit-Choice=on\n"));
        make(session());
        QSignalSpy finished(m_startup.get(), &StartupApps::finished);
        m_startup->begin();
        QTRY_COMPARE(finished.count(), 1);
        QTRY_COMPARE(opened(), QStringList{u"pen"_s});
    }

    void tellsOfOneThatAddedItself()
    {
        make(session());
        m_startup->begin();
        QCOMPARE(m_notifications->rowCount(), 0);
        // The person's own choice is no news, nor one that does not open.
        write(autostart(u"b.desktop"_s), app("Bee", "X-mFruit-Choice=on\n"));
        write(autostart(u"c.desktop"_s), app("Cat", "Hidden=true\n"));
        write(autostart(u"a.desktop"_s), app("Ant"));
        QTRY_COMPARE(m_notifications->rowCount(), 1);
        QCOMPARE(at(0, Notifications::SummaryRole).toString(), u"Ant Opens at Login"_s);
        QVERIFY(at(0, Notifications::HasDefaultRole).toBool());
        // It opens with the next login, not now.
        QTest::qWait(60);
        QCOMPARE(opened(), QStringList());

        // A tap opens its page in Settings.
        m_notifications->invoke(at(0, Notifications::IdRole).toUInt(), u"default"_s);
        QTRY_COMPARE(opened(), QStringList{u"settings startup-apps"_s});
        QCOMPARE(m_notifications->rowCount(), 0);

        // Told once, also after the next login.
        make(session());
        m_startup->begin();
        QTest::qWait(60);
        QCOMPARE(m_notifications->rowCount(), 0);
    }

    // Turned off by the person, and on again by the app, which is news again.
    void tellsWhenAnAppTurnsItselfOnAgain()
    {
        write(autostart(u"a.desktop"_s), app("Ant", "Hidden=true\nX-mFruit-Choice=off\n"));
        make(session());
        m_startup->begin();
        QCOMPARE(m_notifications->rowCount(), 0);
        QVERIFY(QFile::remove(autostart(u"a.desktop"_s)));
        write(autostart(u"a.desktop"_s), app("Ant"));
        QTRY_COMPARE(m_notifications->rowCount(), 1);
    }

    void severalAtOnceAreOneNotification()
    {
        write(autostart(u"a.desktop"_s), app("Ant"));
        write(autostart(u"b.desktop"_s), app("Bee"));
        make(session());
        m_startup->begin();
        QCOMPARE(m_notifications->rowCount(), 1);
        QCOMPARE(at(0, Notifications::SummaryRole).toString(), u"2 Apps Open at Login"_s);
        QVERIFY(at(0, Notifications::BodyRole).toString().startsWith(u"Ant, Bee"_s));
    }
};

QTEST_GUILESS_MAIN(TestStartupApps)
#include "tst_startupapps.moc"
