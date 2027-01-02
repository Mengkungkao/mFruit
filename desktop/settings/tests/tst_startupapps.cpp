// The list on the Startup Apps page (StartupApps) with desktop files of the
// test's own: what is in ~/.config/autostart, adding, turning off and on, and
// taking away.
#include "startupapps.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>

using namespace Qt::StringLiterals;

class TestStartupApps : public QObject
{
    Q_OBJECT

private:
    QTemporaryDir m_root;

    QString autostart(const QString &id) const { return m_root.filePath(u"config/autostart/"_s + id); }

    void write(const QString &path, const QByteArray &contents) const
    {
        const QString file = m_root.filePath(path);
        QVERIFY(QDir().mkpath(QFileInfo(file).path()));
        QFile out(file);
        QVERIFY(out.open(QIODevice::WriteOnly));
        out.write(contents);
    }
    QString read(const QString &id) const
    {
        QFile file(autostart(id));
        return file.open(QIODevice::ReadOnly) ? QString::fromUtf8(file.readAll()) : QString();
    }
    static QStringList of(const QVariantList &list, const QString &key)
    {
        QStringList out;
        for (const QVariant &one : list)
            out << one.toMap().value(key).toString();
        return out;
    }

private Q_SLOTS:
    void initTestCase()
    {
        qputenv("XDG_CONFIG_HOME", m_root.filePath(u"config"_s).toUtf8());
        qputenv("XDG_DATA_HOME", m_root.filePath(u"home"_s).toUtf8());
        qputenv("XDG_DATA_DIRS", m_root.filePath(u"usr"_s).toUtf8());
        qputenv("MFRUIT_OS_APPLICATIONS", m_root.filePath(u"os"_s).toUtf8());
        qputenv("XDG_CURRENT_DESKTOP", "mFruit:wlroots");
        write(u"usr/applications/pen.desktop"_s,
              "[Desktop Entry]\nType=Application\nName=Pen\nIcon=pen\nExec=sh %F\n"
              "Actions=new;\n[Desktop Action new]\nName=New\nExec=sh\n");
        write(u"usr/applications/htop.desktop"_s, "[Desktop Entry]\nType=Application\nName=Htop\nIcon=htop\nExec=sh\n");
        write(u"os/htop.desktop"_s, "[Desktop Entry]\nType=Application\nName=Processes\nIcon=htop\nExec=sh\n");
        write(u"usr/applications/kde/mail.desktop"_s, "[Desktop Entry]\nType=Application\nName=\xc3\x89mail\nExec=sh\n");
        // None of these can be added.
        write(u"usr/applications/part.desktop"_s, "[Desktop Entry]\nType=Application\nName=Part\nExec=sh\nNoDisplay=true\n");
        write(u"usr/applications/kde-only.desktop"_s, "[Desktop Entry]\nType=Application\nName=K\nExec=sh\nOnlyShowIn=KDE;\n");
        write(u"usr/applications/pref.desktop"_s, "[Desktop Entry]\nType=Application\nName=Pref\nExec=sh\n");
        write(u"os/pref.desktop"_s, "[Desktop Entry]\nType=Application\nName=Pref\nExec=sh\nHidden=true\n");
        write(u"usr/applications/gone.desktop"_s, "[Desktop Entry]\nType=Application\nName=Gone\nExec=/nonexistent/gone\n");
        write(u"usr/applications/link.desktop"_s, "[Desktop Entry]\nType=Link\nName=Link\nURL=https://example.org\n");
    }
    void init() { QDir(m_root.filePath(u"config/autostart"_s)).removeRecursively(); }

    void nothingAtFirst()
    {
        StartupApps apps;
        QCOMPARE(apps.list().size(), 0);
        QCOMPARE(of(apps.matching({}), u"name"_s), (QStringList{u"\u00c9mail"_s, u"Pen"_s, u"Processes"_s}));
        QCOMPARE(of(apps.matching(u"email"_s), u"id"_s), QStringList{u"kde-mail.desktop"_s});
        QCOMPARE(apps.matching(u"zebra"_s).size(), 0);
    }

    void addAndRemove()
    {
        StartupApps apps;
        QSignalSpy changed(&apps, &StartupApps::listChanged);
        QVERIFY(apps.add(u"pen.desktop"_s));
        QCOMPARE(changed.count(), 1);
        const QVariantMap expected{{u"id"_s, u"pen.desktop"_s}, {u"name"_s, u"Pen"_s}, {u"icon"_s, u"pen"_s},
                                   {u"on"_s, true}, {u"added"_s, true}};
        QCOMPARE(apps.list().size(), 1);
        const QVariantMap row = apps.list().first().toMap();
        QCOMPARE(row.keys(), expected.keys());
        for (const QString &key : expected.keys())
            QVERIFY2(row.value(key) == expected.value(key), qPrintable(key + u": "_s + row.value(key).toString()));
        // It is the app's own file, for other desktops too, marked as ours.
        const QString text = read(u"pen.desktop"_s);
        for (const QString &line : {u"Type=Application"_s, u"Name=Pen"_s, u"Exec=sh %F"_s, u"X-mFruit-Added=true"_s,
                                    u"X-mFruit-Choice=on"_s})
            QVERIFY2(text.contains(line + u'\n'), qPrintable(text));
        // It cannot be added twice.
        QVERIFY(!of(apps.matching({}), u"id"_s).contains(u"pen.desktop"_s));
        QVERIFY(apps.remove(u"pen.desktop"_s));
        QCOMPARE(apps.list().size(), 0);
        QVERIFY(!QFile::exists(autostart(u"pen.desktop"_s)));
        QVERIFY(of(apps.matching({}), u"id"_s).contains(u"pen.desktop"_s));
    }

    void offKeepsTheRow()
    {
        write(u"config/autostart/chat.desktop"_s,
              "[Desktop Entry]\nType=Application\nName=Chat\nName[de]=Plausch\nIcon=chat\nExec=sh --hidden\n"
              "X-GNOME-Autostart-enabled=true\n");
        StartupApps apps;
        QCOMPARE(apps.list().size(), 1);
        QVERIFY(!apps.list().first().toMap().value(u"added"_s).toBool());
        QVERIFY(apps.setOn(u"chat.desktop"_s, false));
        QCOMPARE(apps.list().size(), 1);
        QVERIFY(!apps.list().first().toMap().value(u"on"_s).toBool());
        QString text = read(u"chat.desktop"_s);
        QVERIFY(text.contains(u"Hidden=true\n"_s) && text.contains(u"X-mFruit-Choice=off\n"_s));
        // The rest stays as the app wrote it.
        QVERIFY(text.contains(u"Name[de]=Plausch\n"_s) && text.contains(u"Exec=sh --hidden\n"_s));
        QVERIFY(!text.contains(u"X-mFruit-Added"_s));

        QVERIFY(apps.setOn(u"chat.desktop"_s, true));
        QVERIFY(apps.list().first().toMap().value(u"on"_s).toBool());
        text = read(u"chat.desktop"_s);
        QVERIFY(!text.contains(u"Hidden"_s) && text.contains(u"X-mFruit-Choice=on\n"_s));
    }

    // Off as GNOME's tools write it.
    void offInTheOtherWay()
    {
        write(u"config/autostart/chat.desktop"_s,
              "[Desktop Entry]\nType=Application\nName=Chat\nExec=sh\nX-GNOME-Autostart-enabled=false\n");
        StartupApps apps;
        QVERIFY(!apps.list().first().toMap().value(u"on"_s).toBool());
        QVERIFY(apps.setOn(u"chat.desktop"_s, true));
        QVERIFY(apps.list().first().toMap().value(u"on"_s).toBool());
        QVERIFY(!read(u"chat.desktop"_s).contains(u"Autostart-enabled"_s));
    }

    // What the shell would not open is not in the list.
    void whatIsNotListed()
    {
        write(u"config/autostart/gone.desktop"_s,
              "[Desktop Entry]\nType=Application\nName=Gone\nExec=sh\nX-mFruit-Added=true\n");
        write(u"config/autostart/was.desktop"_s, "[Desktop Entry]\nType=Application\nName=Was\nExec=/nonexistent/was\n");
        write(u"config/autostart/kde.desktop"_s, "[Desktop Entry]\nType=Application\nName=K\nExec=sh\nOnlyShowIn=KDE;\n");
        write(u"config/autostart/broken.desktop"_s, "no desktop file");
        write(u"config/autostart/notes.txt"_s, "notes");
        StartupApps apps;
        QCOMPARE(of(apps.list(), u"id"_s), QStringList());
    }

    // One that links to the app's own file: that file is not touched.
    void aLink()
    {
        QVERIFY(QDir().mkpath(m_root.filePath(u"config/autostart"_s)));
        QVERIFY(QFile::link(m_root.filePath(u"usr/applications/pen.desktop"_s), autostart(u"pen.desktop"_s)));
        StartupApps apps;
        QVERIFY(apps.setOn(u"pen.desktop"_s, false));
        QVERIFY(!QFileInfo(autostart(u"pen.desktop"_s)).isSymLink());
        QFile own(m_root.filePath(u"usr/applications/pen.desktop"_s));
        QVERIFY(own.open(QIODevice::ReadOnly));
        QVERIFY(!own.readAll().contains("Hidden"));
    }

    void followsTheFolder()
    {
        StartupApps apps;
        QVERIFY(apps.add(u"pen.desktop"_s));
        write(u"config/autostart/chat.desktop"_s, "[Desktop Entry]\nType=Application\nName=Chat\nExec=sh\n");
        QTRY_COMPARE(of(apps.list(), u"name"_s), (QStringList{u"Chat"_s, u"Pen"_s}));
    }

    void whatCannotBeWritten()
    {
        // A file where the folder should be.
        write(u"config/autostart"_s, "");
        StartupApps apps;
        QSignalSpy failed(&apps, &StartupApps::failed);
        QVERIFY(!apps.add(u"pen.desktop"_s));
        QCOMPARE(failed.count(), 1);
        QVERIFY(QFile::remove(m_root.filePath(u"config/autostart"_s)));
        // Not an app there is, nor a path.
        QVERIFY(!apps.add(u"nothing.desktop"_s));
        QVERIFY(!apps.remove(u"../applications/pen.desktop"_s));
        QCOMPARE(failed.count(), 3);
    }
};

QTEST_GUILESS_MAIN(TestStartupApps)
#include "tst_startupapps.moc"
