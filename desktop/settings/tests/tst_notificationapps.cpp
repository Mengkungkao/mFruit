// The list of apps on the Notifications page (NotificationApps) with desktop
// files of the test's own, and the notification to try, against a stand-in
// for the shell on a private session bus.
#include "notificationapps.h"
#include "testbus.h"

#include <QDBusConnection>
#include <QDir>
#include <QFile>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>

using namespace Qt::StringLiterals;

class Server : public QObject
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.freedesktop.Notifications")

public:
    QList<uint> replaced;
    QString app;
    QString summary;
    QVariantMap hints;
    int timeout = 0;

public Q_SLOTS:
    Q_SCRIPTABLE uint Notify(const QString &name, uint replaces, const QString &, const QString &title,
                             const QString &, const QStringList &, const QVariantMap &given, int expire)
    {
        app = name;
        replaced << replaces;
        summary = title;
        hints = given;
        timeout = expire;
        return 41 + uint(replaced.size());
    }
};

class TestNotificationApps : public QObject
{
    Q_OBJECT

private:
    TestBus m_bus{TestBus::Session};
    QTemporaryDir m_root;
    Server m_server;

    void write(const QString &path, const QByteArray &contents) const
    {
        const QString file = m_root.filePath(path);
        QVERIFY(QDir().mkpath(QFileInfo(file).path()));
        QFile out(file);
        QVERIFY(out.open(QIODevice::WriteOnly));
        out.write(contents);
    }

    static QStringList of(const NotificationApps &apps, const QString &key)
    {
        QStringList out;
        for (const QVariant &one : apps.list())
            out << one.toMap().value(key).toString();
        return out;
    }

private Q_SLOTS:
    void initTestCase()
    {
        qputenv("XDG_DATA_HOME", m_root.filePath(u"home"_s).toUtf8());
        qputenv("XDG_DATA_DIRS", m_root.filePath(u"usr"_s).toUtf8());
        qputenv("MFRUIT_OS_APPLICATIONS", m_root.filePath(u"os"_s).toUtf8());
        write(u"usr/applications/org.thonny.Thonny.desktop"_s,
              "[Desktop Entry]\nType=Application\nName=Thonny\nIcon=thonny\nExec=thonny\n");
        write(u"usr/applications/htop.desktop"_s, "[Desktop Entry]\nType=Application\nName=Htop\nIcon=htop\n");
        write(u"os/htop.desktop"_s, "[Desktop Entry]\nType=Application\nName=Processes\nIcon=htop\n");
        write(u"usr/applications/kde/mail.desktop"_s, "[Desktop Entry]\nType=Application\nName=Mail\n");
        write(u"usr/applications/gone.desktop"_s, "[Desktop Entry]\nType=Application\nName=Gone\nHidden=true\n");
        write(u"usr/applications/broken.desktop"_s, "no desktop file");
        QVERIFY2(m_bus.start(), qPrintable(m_bus.why()));
    }

    void files()
    {
        QCOMPARE(NotificationApps::desktopFile(u"htop.desktop"_s), m_root.filePath(u"os/htop.desktop"_s));
        QCOMPARE(NotificationApps::desktopFile(u"kde-mail.desktop"_s),
                 m_root.filePath(u"usr/applications/kde/mail.desktop"_s));
        QCOMPARE(NotificationApps::desktopFile(u"nothing.desktop"_s), QString());
        QCOMPARE(NotificationApps::desktopFile(u"../usr/applications/htop.desktop"_s), QString());
    }

    void theList()
    {
        NotificationChoices choices;
        NotificationApps apps;
        QCOMPARE(apps.list().size(), 0);
        apps.setChoices(&choices);
        QSignalSpy changed(&apps, &NotificationApps::listChanged);
        for (const QString &id : {u"org.thonny.Thonny.desktop"_s, u"htop.desktop"_s, u"kde-mail.desktop"_s,
                                  u"backup"_s, u"gone.desktop"_s, u"broken.desktop"_s, u"missing.desktop"_s})
            QVERIFY(choices.add(id));
        QTRY_COMPARE(apps.list().size(), 4);
        // By name, whatever the case.
        QCOMPARE(of(apps, u"name"_s), (QStringList{u"backup"_s, u"Mail"_s, u"Processes"_s, u"Thonny"_s}));
        QCOMPARE(of(apps, u"id"_s), (QStringList{u"backup"_s, u"kde-mail.desktop"_s, u"htop.desktop"_s,
                                                 u"org.thonny.Thonny.desktop"_s}));
        QCOMPARE(of(apps, u"icon"_s), (QStringList{QString(), QString(), u"htop"_s, u"thonny"_s}));
        // What is chosen for one leaves the list, and the rows made of it.
        changed.clear();
        choices.setShow(u"backup"_s, NotificationChoices::Off);
        QCoreApplication::processEvents();
        QCOMPARE(changed.count(), 0);
    }

    void tryOneWithoutAServer()
    {
        NotificationApps apps;
        QSignalSpy failed(&apps, &NotificationApps::failed);
        apps.tryOne();
        QTRY_COMPARE(failed.count(), 1);
        QVERIFY(!failed.at(0).at(0).toString().isEmpty());
    }

    void tryOne()
    {
        QDBusConnection bus = QDBusConnection::connectToBus(m_bus.address(), u"server"_s);
        QVERIFY(bus.registerObject(u"/org/freedesktop/Notifications"_s, &m_server,
                                   QDBusConnection::ExportScriptableSlots));
        QVERIFY(bus.registerService(u"org.freedesktop.Notifications"_s));
        NotificationApps apps;
        QSignalSpy failed(&apps, &NotificationApps::failed);
        apps.tryOne();
        QTRY_COMPARE(m_server.replaced, QList<uint>{0});
        QVERIFY(!m_server.summary.isEmpty());
        // The shell knows it by this one, and leaves it out of the apps.
        QCOMPARE(m_server.hints.value(u"desktop-entry"_s).toString(), u"org.mfruitos.Settings"_s);
        QCOMPARE(m_server.hints.value(u"transient"_s).toBool(), true);
        // As long as was chosen.
        QCOMPARE(m_server.timeout, -1);
        // The next in place of it: they do not pile up.
        QTest::qWait(50);
        apps.tryOne();
        QTRY_COMPARE(m_server.replaced, (QList<uint>{0, 42}));
        QCOMPARE(failed.count(), 0);
    }
};

int main(int argc, char **argv)
{
    // GNOME's settings as the tests have them, in memory: nobody's own.
    qputenv("GSETTINGS_SCHEMA_DIR", TEST_SCHEMAS);
    qputenv("GSETTINGS_BACKEND", "memory");
    TestBus::isolate();
    QCoreApplication app(argc, argv);
    TestNotificationApps test;
    return QTest::qExec(&test, argc, argv);
}

#include "tst_notificationapps.moc"
