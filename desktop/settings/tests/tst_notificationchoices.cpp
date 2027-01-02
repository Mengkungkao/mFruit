// What the person chose for notifications (NotificationChoices,
// desktop/common), against GNOME's settings in memory: what each choice
// writes, where GNOME keeps an app's, and what is not remembered.

// GLib's headers first: they use "signals" as a name, which Qt's headers make
// a keyword.
#include "gnomesettings.h"

#include "notificationchoices.h"

#include <QRegularExpression>
#include <QSignalSpy>
#include <QTest>

using namespace Qt::StringLiterals;

class TestNotificationChoices : public QObject
{
    Q_OBJECT

private:
    GSettings *m_gnome = nullptr;
    GSettings *m_own = nullptr;

    static GSettings *child(const QString &key)
    {
        return g_settings_new_with_path("org.gnome.desktop.notifications.application",
                                        u"/org/gnome/desktop/notifications/application/%1/"_s.arg(key).toUtf8());
    }

private Q_SLOTS:
    void initTestCase()
    {
        m_gnome = g_settings_new("org.gnome.desktop.notifications");
        m_own = g_settings_new("org.mfruitos.desktop.notifications");
    }

    void init()
    {
        NotificationChoices choices;
        for (const QString &app : choices.apps())
            choices.setShow(app, NotificationChoices::Banners);
        for (const char *key : {"show-banners", "application-children"})
            g_settings_reset(m_gnome, key);
        for (const char *key : {"quiet-hours", "quiet-from", "quiet-to", "banner-seconds"})
            g_settings_reset(m_own, key);
    }

    void cleanupTestCase()
    {
        g_object_unref(m_gnome);
        g_object_unref(m_own);
    }

    void asItCame()
    {
        const NotificationChoices choices;
        QVERIFY(choices.available());
        QVERIFY(choices.canSchedule());
        QCOMPARE(choices.doNotDisturb(), false);
        QCOMPARE(choices.doNotDisturbChosen(), false);
        QCOMPARE(choices.quietHours(), false);
        QCOMPARE(choices.quietFrom(), 22 * 60);
        QCOMPARE(choices.quietTo(), 7 * 60);
        QCOMPARE(choices.bannerSeconds(), 5);
        QCOMPARE(choices.apps(), QStringList());
    }

    void writes()
    {
        NotificationChoices choices;
        NotificationChoices other; // as another program has it
        QSignalSpy changed(&other, &NotificationChoices::changed);
        choices.setDoNotDisturb(true);
        QCOMPARE(bool(g_settings_get_boolean(m_gnome, "show-banners")), false);
        QTRY_COMPARE(changed.count(), 1);
        QCOMPARE(other.doNotDisturb(), true);
        QCOMPARE(other.doNotDisturbChosen(), true);
        choices.setQuietHours(true);
        choices.setQuietFrom(23 * 60 + 15);
        choices.setQuietTo(0);
        choices.setBannerSeconds(0);
        QCOMPARE(bool(g_settings_get_boolean(m_own, "quiet-hours")), true);
        QCOMPARE(g_settings_get_int(m_own, "quiet-from"), 1395);
        QCOMPARE(g_settings_get_int(m_own, "quiet-to"), 0);
        QCOMPARE(g_settings_get_int(m_own, "banner-seconds"), 0);
        QTRY_COMPARE(changed.count(), 5);
        QCOMPARE(other.bannerSeconds(), 0);
    }

    void outOfRange()
    {
        NotificationChoices choices;
        choices.setQuietFrom(1440);
        QCOMPARE(choices.quietFrom(), 1439);
        choices.setQuietTo(-5);
        QCOMPARE(choices.quietTo(), 0);
        choices.setBannerSeconds(900);
        QCOMPARE(choices.bannerSeconds(), 60);
    }

    void anApp()
    {
        NotificationChoices choices;
        NotificationChoices other;
        QSignalSpy changed(&other, &NotificationChoices::changed);
        const QString thonny = u"org.thonny.Thonny.desktop"_s;
        QCOMPARE(choices.show(thonny), NotificationChoices::Banners);
        QCOMPARE(choices.add(thonny), true);
        QTRY_COMPARE(changed.count(), 1);
        QCOMPARE(other.apps(), QStringList{thonny});
        // A second time is no change.
        QCOMPARE(choices.add(thonny), true);
        QCOMPARE(choices.apps(), QStringList{thonny});

        // As GNOME keeps it.
        GSettings *settings = child(u"org-thonny-thonny"_s);
        choices.setShow(thonny, NotificationChoices::Quietly);
        QCOMPARE(bool(g_settings_get_boolean(settings, "enable")), true);
        QCOMPARE(bool(g_settings_get_boolean(settings, "show-banners")), false);
        QCOMPARE(other.show(thonny), NotificationChoices::Quietly);
        choices.setShow(thonny, NotificationChoices::Off);
        QCOMPARE(bool(g_settings_get_boolean(settings, "enable")), false);
        QCOMPARE(other.show(thonny), NotificationChoices::Off);
        choices.setShow(thonny, NotificationChoices::Banners);
        QCOMPARE(bool(g_settings_get_boolean(settings, "enable")), true);
        QCOMPARE(bool(g_settings_get_boolean(settings, "show-banners")), true);
        QCOMPARE(other.show(thonny), NotificationChoices::Banners);
        g_object_unref(settings);
    }

    void theChoiceIsAnnounced()
    {
        NotificationChoices choices;
        choices.add(u"backup"_s);
        QSignalSpy changed(&choices, &NotificationChoices::changed);
        choices.setShow(u"backup"_s, NotificationChoices::Off);
        QCOMPARE(changed.count(), 1);
    }

    void aChoiceRemembersTheApp()
    {
        NotificationChoices choices;
        choices.setShow(u"backup"_s, NotificationChoices::Off);
        QCOMPARE(choices.apps(), QStringList{u"backup"_s});
    }

    void keys_data()
    {
        QTest::addColumn<QString>("app");
        QTest::addColumn<QString>("key");
        QTest::newRow("desktop file") << u"org.thonny.Thonny.desktop"_s << u"org-thonny-thonny"_s;
        QTest::newRow("name") << u"My  Backup (daily)"_s << u"my-backup-daily-"_s;
        QTest::newRow("path") << u"a/../b"_s << u"a-b"_s;
        QTest::newRow("empty") << QString() << QString();
        QTest::newRow("only desktop") << u".desktop"_s << QString();
    }

    void keys()
    {
        QFETCH(QString, app);
        QTEST(NotificationChoices::key(app), "key");
    }

    void namesInOtherScripts()
    {
        // GNOME's rule alone gives all of these the key "-".
        const QString one = NotificationChoices::key(u"日記"_s);
        const QString two = NotificationChoices::key(u"Дневник"_s);
        QVERIFY(one != two);
        static const QRegularExpression allowed(u"^[a-z0-9-]+$"_s);
        QVERIFY(allowed.match(one).hasMatch());
        QVERIFY(!one.contains(u"--"_s));
    }

    void notRemembered()
    {
        NotificationChoices choices;
        QCOMPARE(choices.add({}), false);
        QCOMPARE(choices.add(u"   "_s), false);
        QCOMPARE(choices.add(QString(300, u'a')), false);
        QCOMPARE(choices.show({}), NotificationChoices::Banners);
        for (int i = 0; i < NotificationChoices::mostApps; ++i)
            QVERIFY(choices.add(u"app%1"_s.arg(i)));
        QCOMPARE(choices.add(u"one more"_s), false);
        QCOMPARE(choices.apps().size(), NotificationChoices::mostApps);
        for (const QString &app : choices.apps())
            QVERIFY(!app.isEmpty());
    }
};

int main(int argc, char **argv)
{
    // GNOME's settings as the tests have them, in memory: nobody's own.
    qputenv("GSETTINGS_SCHEMA_DIR", TEST_SCHEMAS);
    qputenv("GSETTINGS_BACKEND", "memory");
    QCoreApplication app(argc, argv);
    TestNotificationChoices test;
    return QTest::qExec(&test, argc, argv);
}

#include "tst_notificationchoices.moc"
