// The notification server (Notifications), without D-Bus: banners and how
// long they show, the list, replacing, closing and the reasons given,
// actions, Do Not Disturb, transient notifications, pictures and the limit
// on what is kept. And what the person chose, for every app and for one, in
// GNOME's settings in memory.

// GLib's headers first: they use "signals" as a name, which Qt's headers make
// a keyword.
#include "gnomesettings.h"

#include "notificationchoices.h"
#include "notifications.h"

#include <QAbstractItemModelTester>
#include <QDir>
#include <QFile>
#include <QSettings>
#include <QSignalSpy>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QTest>
#include <QUrl>

using namespace Qt::StringLiterals;

class TestNotifications : public QObject
{
    Q_OBJECT

private:
    QTemporaryDir m_root;
    Notifications *m_server = nullptr;

    QVariant role(int row, int role) const { return m_server->data(m_server->index(row), role); }

    int rowOf(uint id) const
    {
        for (int row = 0; row < m_server->rowCount(); ++row) {
            if (role(row, Notifications::IdRole).toUInt() == id)
                return row;
        }
        return -1;
    }

    uint send(const QString &summary, int timeout = -1, const QVariantMap &hints = {}, const QStringList &actions = {},
              uint replaces = 0, const QString &icon = {})
    {
        return m_server->notify(u"notify-send"_s, replaces, icon, summary, u"Body"_s, actions, hints, timeout);
    }

    // As it comes over D-Bus.
    uint app(const QString &name, const QString &desktopEntry = {}, QVariantMap hints = {}, uint replaces = 0)
    {
        if (!desktopEntry.isEmpty())
            hints.insert(u"desktop-entry"_s, desktopEntry);
        return m_server->notifyFromApp(name, replaces, {}, u"Hello"_s, u"Body"_s, {}, hints, -1);
    }

    static QString ini()
    {
        return QStandardPaths::writableLocation(QStandardPaths::GenericStateLocation) + u"/mfruitos/shell.ini"_s;
    }

    static void write(const QString &path, const QByteArray &contents)
    {
        QDir().mkpath(QFileInfo(path).absolutePath());
        QFile file(path);
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.write(contents);
    }

private Q_SLOTS:
    void initTestCase()
    {
        QStandardPaths::setTestModeEnabled(true);
        const QString root = m_root.path();
        qputenv("XDG_DATA_HOME", (root + u"/home/share"_s).toUtf8());
        qputenv("XDG_DATA_DIRS", (root + u"/usr/share"_s).toUtf8());
        qputenv("XDG_CURRENT_DESKTOP", "mFruit:wlroots");
        write(root + u"/usr/share/applications/org.example.Mail.desktop"_s,
              "[Desktop Entry]\nType=Application\nName=Mail\nIcon=mail-client\nExec=mail\n");
        // Do Not Disturb from an earlier run would change the banners.
        QFile::remove(QStandardPaths::writableLocation(QStandardPaths::GenericStateLocation)
                      + u"/mfruitos/shell.ini"_s);
    }

    void init()
    {
        m_server = new Notifications(false, this);
        new QAbstractItemModelTester(m_server, QAbstractItemModelTester::FailureReportingMode::QtTest, m_server);
        new QAbstractItemModelTester(m_server->banners(), QAbstractItemModelTester::FailureReportingMode::QtTest,
                                     m_server);
    }

    void cleanup()
    {
        m_server->setDoNotDisturb(false);
        delete m_server;
        m_server = nullptr;
        NotificationChoices choices;
        choices.setBannerSeconds(5);
        for (const QString &one : choices.apps())
            choices.setShow(one, NotificationChoices::Banners);
    }

    void capabilities()
    {
        const QStringList caps = Notifications::capabilities();
        QVERIFY(caps.contains(u"actions"_s));
        QVERIFY(caps.contains(u"body"_s));
        QVERIFY(caps.contains(u"persistence"_s));
        // Plain text only.
        QVERIFY(!caps.contains(u"body-markup"_s));
    }

    void bannerTimes()
    {
        QCOMPARE(Notifications::bannerTime(-1, 1), 5000);
        QCOMPARE(Notifications::bannerTime(2500, 1), 2500);
        QCOMPARE(Notifications::bannerTime(120000, 0), 60000);
        // Until dismissed.
        QCOMPARE(Notifications::bannerTime(0, 1), 0);
        QCOMPARE(Notifications::bannerTime(3000, 2), 0);
    }

    void bannerThenTheList()
    {
        QSignalSpy closed(m_server, &Notifications::notificationClosed);
        const uint id = send(u"Hello"_s, 150);
        QCOMPARE(id, 1u);
        QCOMPARE(m_server->rowCount(), 1);
        QCOMPARE(role(0, Notifications::SummaryRole).toString(), u"Hello"_s);
        QCOMPARE(role(0, Notifications::AppNameRole).toString(), u"notify-send"_s);
        QCOMPARE(role(0, Notifications::BannerRole).toBool(), true);
        QCOMPARE(m_server->banners()->rowCount(), 1);
        QCOMPARE(m_server->unread(), 1);
        // The banner goes; the notification stays, and nobody is told it
        // closed.
        QTRY_COMPARE(role(0, Notifications::BannerRole).toBool(), false);
        QCOMPARE(m_server->banners()->rowCount(), 0);
        QCOMPARE(m_server->rowCount(), 1);
        QCOMPARE(closed.count(), 0);
    }

    void newestFirst()
    {
        const uint first = send(u"First"_s);
        const uint second = send(u"Second"_s);
        QVERIFY(second > first);
        QCOMPARE(role(0, Notifications::IdRole).toUInt(), second);
        QCOMPARE(role(1, Notifications::IdRole).toUInt(), first);
        QCOMPARE(m_server->banners()->rowCount(), 2);
    }

    void replacing()
    {
        const uint id = send(u"Downloading"_s);
        send(u"Other"_s);
        QSignalSpy count(m_server, &Notifications::countChanged);
        QCOMPARE(send(u"Downloaded"_s, -1, {}, {}, id), id);
        QCOMPARE(m_server->rowCount(), 2);
        QCOMPARE(count.count(), 0);
        // At the top, with its banner again.
        QCOMPARE(role(0, Notifications::IdRole).toUInt(), id);
        QCOMPARE(role(0, Notifications::SummaryRole).toString(), u"Downloaded"_s);
        QCOMPARE(role(0, Notifications::BannerRole).toBool(), true);
        // An ID the server does not have: a new one.
        const uint fresh = send(u"New"_s, -1, {}, {}, 999);
        QVERIFY(fresh != 999 && fresh != id);
        QCOMPARE(m_server->rowCount(), 3);
    }

    void closingAndTheReasons()
    {
        QSignalSpy closed(m_server, &Notifications::notificationClosed);
        const uint a = send(u"A"_s);
        const uint b = send(u"B"_s);
        const uint c = send(u"C"_s);
        m_server->closeNotification(a); // the app asked
        m_server->dismiss(b);           // the person did
        QCOMPARE(closed.count(), 2);
        QCOMPARE(closed.at(0), (QVariantList{a, 3u}));
        QCOMPARE(closed.at(1), (QVariantList{b, 2u}));
        QCOMPARE(m_server->rowCount(), 1);
        // Closing one that is gone says nothing.
        m_server->closeNotification(a);
        QCOMPARE(closed.count(), 2);
        send(u"D"_s);
        m_server->clear();
        QCOMPARE(m_server->rowCount(), 0);
        QCOMPARE(closed.count(), 4);
        QCOMPARE(closed.at(2).at(1).toUInt(), 2u);
        Q_UNUSED(c)
    }

    void actions()
    {
        QSignalSpy invoked(m_server, &Notifications::actionInvoked);
        QSignalSpy closed(m_server, &Notifications::notificationClosed);
        const QStringList actions{u"default"_s, u"Open"_s, u"reply"_s, u"Reply"_s};
        const uint id = send(u"Message"_s, -1, {}, actions);
        QCOMPARE(role(0, Notifications::HasDefaultRole).toBool(), true);
        const QVariantList shown = role(0, Notifications::ActionsRole).toList();
        QCOMPARE(shown.size(), 1);
        QCOMPARE(shown.at(0).toMap().value(u"key"_s).toString(), u"reply"_s);
        QCOMPARE(shown.at(0).toMap().value(u"label"_s).toString(), u"Reply"_s);
        m_server->invoke(id, u"reply"_s);
        QCOMPARE(invoked.count(), 1);
        QCOMPARE(invoked.at(0), (QVariantList{id, u"reply"_s}));
        // Then it closes, as dismissed.
        QCOMPARE(closed.count(), 1);
        QCOMPARE(closed.at(0), (QVariantList{id, 2u}));

        // A resident one stays, without its banner.
        const uint resident = send(u"Player"_s, -1, {{u"resident"_s, true}}, actions);
        m_server->invoke(resident, u"default"_s);
        QCOMPARE(invoked.count(), 2);
        QCOMPARE(rowOf(resident), 0);
        QCOMPARE(role(0, Notifications::BannerRole).toBool(), false);

        // An action it does not have only puts the banner away.
        const uint plain = send(u"Plain"_s);
        QCOMPARE(role(0, Notifications::HasDefaultRole).toBool(), false);
        m_server->invoke(plain, u"default"_s);
        QCOMPARE(invoked.count(), 2);
        QCOMPARE(role(rowOf(plain), Notifications::BannerRole).toBool(), false);
        QVERIFY(rowOf(plain) >= 0);
    }

    void hideBanner()
    {
        const uint id = send(u"Swiped"_s, 0);
        QCOMPARE(role(0, Notifications::BannerRole).toBool(), true);
        m_server->hideBanner(id);
        QCOMPARE(role(0, Notifications::BannerRole).toBool(), false);
        QCOMPARE(m_server->rowCount(), 1);
    }

    void critical()
    {
        // Until dismissed, whatever the app asked.
        send(u"Battery low"_s, 100, {{u"urgency"_s, QVariant::fromValue(uchar(2))}});
        QCOMPARE(role(0, Notifications::UrgencyRole).toInt(), 2);
        QTest::qWait(300);
        QCOMPARE(role(0, Notifications::BannerRole).toBool(), true);
    }

    void doNotDisturb()
    {
        QSignalSpy changed(m_server, &Notifications::doNotDisturbChanged);
        m_server->setDoNotDisturb(true);
        QCOMPARE(changed.count(), 1);
        send(u"Quiet"_s);
        QCOMPARE(role(0, Notifications::BannerRole).toBool(), false);
        QCOMPARE(m_server->rowCount(), 1);
        QCOMPARE(m_server->unread(), 1);
        // Critical ones still show.
        send(u"Loud"_s, -1, {{u"urgency"_s, QVariant::fromValue(uchar(2))}});
        QCOMPARE(role(0, Notifications::BannerRole).toBool(), true);
        // It is kept: a server made later starts with it on.
        Notifications later(false);
        QCOMPARE(later.doNotDisturb(), true);
    }

    void doNotDisturbElsewhere()
    {
        // Settings has the same switch.
        NotificationChoices choices;
        QSignalSpy changed(m_server, &Notifications::doNotDisturbChanged);
        choices.setDoNotDisturb(true);
        QTRY_COMPARE(changed.count(), 1);
        QCOMPARE(m_server->doNotDisturb(), true);
        m_server->setDoNotDisturb(false);
        QCOMPARE(choices.doNotDisturb(), false);
        QCOMPARE(changed.count(), 2);
    }

    void takesOverWhatWasSet()
    {
        // Where the shell kept it before. GNOME's settings as they came:
        // the tests before this one chose something.
        const auto reset = [] {
            GSettings *settings = g_settings_new("org.gnome.desktop.notifications");
            g_settings_reset(settings, "show-banners");
            g_object_unref(settings);
        };
        reset();
        QSettings(ini(), QSettings::IniFormat).setValue(u"Notifications/doNotDisturb"_s, true);
        {
            Notifications later(false);
            QCOMPARE(later.doNotDisturb(), true);
            QCOMPARE(NotificationChoices().doNotDisturb(), true);
        }
        // Once: what was chosen since counts.
        QCOMPARE(QSettings(ini(), QSettings::IniFormat).contains(u"Notifications/doNotDisturb"_s), false);
        NotificationChoices().setDoNotDisturb(false);
        QSettings(ini(), QSettings::IniFormat).setValue(u"Notifications/doNotDisturb"_s, true);
        {
            Notifications later(false);
            QCOMPARE(later.doNotDisturb(), false);
        }
    }

    void chosenBannerTimes_data()
    {
        QTest::addColumn<int>("timeout");
        QTest::addColumn<int>("urgency");
        QTest::addColumn<int>("seconds");
        QTest::addColumn<int>("time");
        QTest::newRow("longer") << -1 << 1 << 10 << 10000;
        QTest::newRow("longer than the app's") << 2500 << 1 << 10 << 10000;
        QTest::newRow("the app's is longer still") << 20000 << 1 << 10 << 20000;
        QTest::newRow("until closed") << -1 << 1 << 0 << 0;
        QTest::newRow("until closed, whatever the app's") << 2500 << 1 << 0 << 0;
        QTest::newRow("as it comes, the app's") << 2500 << 1 << 5 << 2500;
        QTest::newRow("the app wants it closed") << 0 << 1 << 10 << 0;
        QTest::newRow("critical") << 2500 << 2 << 10 << 0;
    }

    void chosenBannerTimes()
    {
        QFETCH(int, timeout);
        QFETCH(int, urgency);
        QFETCH(int, seconds);
        QTEST(Notifications::bannerTime(timeout, urgency, seconds), "time");
    }

    void untilClosed()
    {
        NotificationChoices().setBannerSeconds(0);
        send(u"Stays"_s, 50);
        QTest::qWait(200);
        QCOMPARE(role(0, Notifications::BannerRole).toBool(), true);
    }

    void knowsWhoSent()
    {
        app(u"mail"_s, u"org.example.Mail"_s);
        // By the name of an installed app, and by no more than a name.
        app(u"Mail"_s);
        app(u"backup"_s);
        // An app that is not installed is no more than its name.
        app(u"Gone"_s, u"org.example.Gone"_s);
        // No name at all.
        app({});
        // Settings' own, to try one.
        app(u"Settings"_s, u"org.mfruitos.Settings"_s);
        // The shell's own.
        send(u"Screens"_s);
        QCOMPARE(m_server->rowCount(), 7);
        QCOMPARE(NotificationChoices().apps(),
                 (QStringList{u"org.example.Mail.desktop"_s, u"backup"_s, u"Gone"_s}));
    }

    void quietly()
    {
        NotificationChoices choices;
        choices.setShow(u"org.example.Mail.desktop"_s, NotificationChoices::Quietly);
        app(u"Mail"_s, u"org.example.Mail"_s);
        QCOMPARE(m_server->rowCount(), 1);
        QCOMPARE(m_server->unread(), 1);
        QCOMPARE(role(0, Notifications::BannerRole).toBool(), false);
        // An urgent one too: the person chose it for this app.
        app(u"Mail"_s, u"org.example.Mail"_s, {{u"urgency"_s, QVariant::fromValue(uchar(2))}});
        QCOMPARE(role(0, Notifications::BannerRole).toBool(), false);
        // Another app's shows.
        app(u"backup"_s);
        QCOMPARE(role(0, Notifications::BannerRole).toBool(), true);
    }

    void off()
    {
        const uint shown = app(u"backup"_s);
        NotificationChoices choices;
        choices.setShow(u"backup"_s, NotificationChoices::Off);
        QSignalSpy closed(m_server, &Notifications::notificationClosed);
        const uint id = app(u"backup"_s, {}, {{u"urgency"_s, QVariant::fromValue(uchar(2))}});
        QVERIFY(id > shown);
        // The app hears it is over, after it has the ID.
        QCOMPARE(closed.count(), 0);
        QTRY_COMPARE(closed.count(), 1);
        QCOMPARE(closed.at(0), (QVariantList{id, 1u}));
        QCOMPARE(m_server->rowCount(), 1);
        // In place of one that is there: both are gone.
        QCOMPARE(app(u"backup"_s, {}, {}, shown), shown);
        QTRY_COMPARE(closed.count(), 2);
        QCOMPARE(closed.at(1), (QVariantList{shown, 1u}));
        QCOMPARE(m_server->rowCount(), 0);
    }

    void theShellsOwnAlwaysShow()
    {
        // A security warning is not silenced by an app that has its name.
        NotificationChoices choices;
        choices.setShow(u"Security"_s, NotificationChoices::Off);
        m_server->notify(u"Security"_s, 0, {}, u"Many Wrong Passwords"_s, {}, {},
                         {{u"urgency"_s, QVariant::fromValue(uchar(2))}}, 0);
        QCOMPARE(role(0, Notifications::BannerRole).toBool(), true);
    }

    void transient()
    {
        QSignalSpy closed(m_server, &Notifications::notificationClosed);
        const uint id = send(u"Volume 40%"_s, 100, {{u"transient"_s, true}});
        QTRY_COMPARE(closed.count(), 1);
        QCOMPARE(closed.at(0), (QVariantList{id, 1u}));
        QCOMPARE(m_server->rowCount(), 0);
        // With nowhere to show it, it is over at once.
        m_server->setDoNotDisturb(true);
        const uint quiet = send(u"Volume 50%"_s, -1, {{u"transient"_s, true}});
        QTRY_COMPARE(closed.count(), 2);
        QCOMPARE(closed.at(1), (QVariantList{quiet, 1u}));
    }

    void unread()
    {
        send(u"One"_s);
        send(u"Two"_s);
        QSignalSpy changed(m_server, &Notifications::unreadChanged);
        QCOMPARE(m_server->unread(), 2);
        m_server->markRead();
        QCOMPARE(m_server->unread(), 0);
        QCOMPARE(changed.count(), 1);
        QCOMPARE(role(0, Notifications::UnreadRole).toBool(), false);
        send(u"Three"_s);
        QCOMPARE(m_server->unread(), 1);
    }

    void pictures()
    {
        // 2 by 1, RGBA, rows of 8 bytes.
        const QByteArray rgba = QByteArray::fromHex("ff000080" "00ff00ff");
        QImage image = Notifications::imageFromData(2, 1, 8, true, 8, 4, rgba);
        QCOMPARE(image.size(), QSize(2, 1));
        QCOMPARE(image.pixelColor(1, 0), QColor(0, 255, 0, 255));
        QCOMPARE(image.pixelColor(0, 0).alpha(), 128);
        // RGB with padded rows.
        image = Notifications::imageFromData(1, 2, 4, false, 8, 3, QByteArray::fromHex("0000ff00" "ffffff"));
        QCOMPARE(image.pixelColor(0, 0), QColor(0, 0, 255));
        QCOMPARE(image.pixelColor(0, 1), QColor(255, 255, 255));
        // What does not describe a picture.
        QVERIFY(Notifications::imageFromData(2, 2, 8, true, 8, 4, rgba).isNull());   // too little data
        QVERIFY(Notifications::imageFromData(2, 1, 8, true, 16, 4, rgba).isNull());  // 16 bits
        QVERIFY(Notifications::imageFromData(2, 1, 4, true, 8, 4, rgba).isNull());   // rows too short
        QVERIFY(Notifications::imageFromData(0, 1, 8, true, 8, 4, rgba).isNull());
        QVERIFY(Notifications::imageFromData(2, 1, 8, true, 8, 2, rgba).isNull());
        // A big one is scaled down.
        const QByteArray big(512 * 512 * 3, '\x7f');
        QCOMPARE(Notifications::imageFromData(512, 512, 512 * 3, false, 8, 3, big).size(), QSize(256, 256));
    }

    void icons()
    {
        // An icon name.
        send(u"Named"_s, -1, {}, {}, 0, u"dialog-information"_s);
        QCOMPARE(role(0, Notifications::IconNameRole).toString(), u"dialog-information"_s);
        QCOMPARE(role(0, Notifications::ImageRole).toString(), QString());
        // A file, as a path or a URL, in image-path or app_icon.
        const QString picture = m_root.path() + u"/picture.png"_s;
        QImage(4, 4, QImage::Format_RGB32).save(picture);
        send(u"Path"_s, -1, {{u"image-path"_s, picture}}, {}, 0, u"dialog-information"_s);
        QCOMPARE(role(0, Notifications::ImageRole).toString(), QUrl::fromLocalFile(picture).toString());
        QCOMPARE(role(0, Notifications::IconNameRole).toString(), QString());
        send(u"Url"_s, -1, {}, {}, 0, QUrl::fromLocalFile(picture).toString());
        QCOMPARE(role(0, Notifications::ImageRole).toString(), QUrl::fromLocalFile(picture).toString());
        // A file that is not there: nothing.
        send(u"Missing"_s, -1, {}, {}, 0, u"/nowhere/at/all.png"_s);
        QCOMPARE(role(0, Notifications::ImageRole).toString(), QString());
        QCOMPARE(role(0, Notifications::IconNameRole).toString(), QString());
        // The app's desktop file: its icon, and its name when the app gave
        // none.
        m_server->notify(QString(), 0, QString(), u"Mail"_s, QString(), {},
                         {{u"desktop-entry"_s, u"org.example.Mail"_s}}, -1);
        QCOMPARE(role(0, Notifications::IconNameRole).toString(), u"mail-client"_s);
        QCOMPARE(role(0, Notifications::AppNameRole).toString(), u"Mail"_s);
    }

    void keepsAHundred()
    {
        QSignalSpy closed(m_server, &Notifications::notificationClosed);
        const uint first = send(u"0"_s);
        for (int i = 1; i <= 100; ++i)
            send(QString::number(i));
        QCOMPARE(m_server->rowCount(), 100);
        QCOMPARE(closed.count(), 1);
        QCOMPARE(closed.at(0), (QVariantList{first, 1u}));
        QCOMPARE(rowOf(first), -1);
    }
};

int main(int argc, char **argv)
{
    // GNOME's settings as the tests have them, in memory: nobody's own.
    qputenv("GSETTINGS_SCHEMA_DIR", TEST_SCHEMAS);
    qputenv("GSETTINGS_BACKEND", "memory");
    QCoreApplication application(argc, argv);
    TestNotifications test;
    return QTest::qExec(&test, argc, argv);
}

#include "tst_notifications.moc"
