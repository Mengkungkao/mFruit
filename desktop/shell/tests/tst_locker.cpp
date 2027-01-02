// Locking by itself once the screen has been off, as chosen in GNOME's
// settings, and at once; and who is never locked out.

// GLib's headers first: they use "signals" as a name, which Qt's headers make
// a keyword.
#include "gnomesettings.h"

#include "lockchoices.h"
#include "locker.h"

#include <QSignalSpy>
#include <QTest>

class TestLocker : public QObject
{
    Q_OBJECT

private:
    GSettings *m_settings = nullptr;
    bool m_password = true;
    bool m_automatic = false;
    int m_started = 0;
    bool m_running = false;
    const Locker::Ask m_ask = [this](const std::function<void(bool)> &answer) { answer(m_running); };
    std::unique_ptr<Locker> m_locker;

private Q_SLOTS:
    void initTestCase()
    {
        m_settings = g_settings_new("org.gnome.desktop.screensaver");
        LockChoices::askPassword = [this] { return m_password; };
        LockChoices::askAutomatic = [this] { return m_automatic; };
    }
    void cleanupTestCase() { g_object_unref(m_settings); }

    void init()
    {
        g_settings_reset(m_settings, "lock-enabled");
        g_settings_reset(m_settings, "lock-delay");
        m_password = true;
        m_automatic = false;
        m_started = 0;
        m_running = false;
        m_locker = std::make_unique<Locker>(true, [this] { ++m_started; }, m_ask);
    }
    void cleanup() { m_locker.reset(); }

    void theChoice()
    {
        LockChoices choices;
        QSignalSpy changes(&choices, &LockChoices::changed);
        QCOMPARE(choices.seconds(), 300);
        choices.setSeconds(0);
        QCOMPARE(choices.seconds(), 0);
        QVERIFY(g_settings_get_boolean(m_settings, "lock-enabled"));
        QCOMPARE(g_settings_get_uint(m_settings, "lock-delay"), 0u);
        choices.setSeconds(LockChoices::never);
        QCOMPARE(choices.seconds(), -1);
        QVERIFY(!g_settings_get_boolean(m_settings, "lock-enabled"));
        choices.setSeconds(900);
        QCOMPARE(choices.seconds(), 900);
        QVERIFY(changes.count() >= 3);
        // By another program.
        changes.clear();
        g_settings_set_uint(m_settings, "lock-delay", 77);
        QTRY_VERIFY(changes.count() > 0);
        QCOMPARE(choices.seconds(), 77);
    }

    void automaticLogin()
    {
        m_automatic = true;
        LockChoices choices;
        QCOMPARE(choices.seconds(), -1);
        // Chosen all the same.
        choices.setSeconds(300);
        QCOMPARE(choices.seconds(), 300);
    }

    void withoutAPassword()
    {
        m_password = false;
        LockChoices choices;
        QVERIFY(!choices.hasPassword());
        QCOMPARE(choices.seconds(), -1);
        QSignalSpy changes(&choices, &LockChoices::changed);
        m_password = true;
        choices.refresh();
        QCOMPARE(changes.count(), 1);
        QVERIFY(choices.hasPassword());
        QCOMPARE(choices.seconds(), 300);
    }

    void whoLogsInAutomatically_data()
    {
        QTest::addColumn<QByteArray>("dropIn");
        QTest::addColumn<bool>("me");
        const QByteArray service = "[Service]\nExecStart=\n";
        QTest::newRow("me") << service + "ExecStart=-/sbin/agetty --autologin alice --noclear %I $TERM\n" << true;
        QTest::newRow("with =") << service + "ExecStart=-/sbin/agetty --autologin=alice --noclear %I\n" << true;
        QTest::newRow("another") << service + "ExecStart=-/sbin/agetty --autologin alicia --noclear %I\n" << false;
        QTest::newRow("off") << service + "ExecStart=-/sbin/agetty --noclear %I $TERM\n" << false;
        QTest::newRow("turned off after") << service + "ExecStart=-/sbin/agetty --autologin alice\nExecStart=\n" << false;
        QTest::newRow("nothing") << QByteArray() << false;
    }
    void whoLogsInAutomatically()
    {
        QFETCH(QByteArray, dropIn);
        QTEST(LockChoices::logsInAutomatically(dropIn, QStringLiteral("alice")), "me");
        QVERIFY(!LockChoices::logsInAutomatically(dropIn, QString()));
    }

    void afterTheScreenTurnedOff()
    {
        g_settings_set_uint(m_settings, "lock-delay", 1);
        m_locker->setScreenOff(true);
        QTest::qWait(500);
        QCOMPARE(m_started, 0);
        QTRY_COMPARE_WITH_TIMEOUT(m_started, 1, 2000);
        // Once.
        QTest::qWait(1200);
        QCOMPARE(m_started, 1);
    }

    void atOnce()
    {
        g_settings_set_uint(m_settings, "lock-delay", 0);
        QTest::qWait(50);
        QCOMPARE(m_started, 0);
        m_locker->setScreenOff(true);
        QTRY_COMPARE(m_started, 1);
    }

    void backBeforeThat()
    {
        g_settings_set_uint(m_settings, "lock-delay", 1);
        m_locker->setScreenOff(true);
        QTest::qWait(300);
        m_locker->setScreenOff(false);
        QTest::qWait(1200);
        QCOMPARE(m_started, 0);
    }

    void neverMeansNever()
    {
        g_settings_set_uint(m_settings, "lock-delay", 0);
        g_settings_set_boolean(m_settings, "lock-enabled", false);
        m_locker->setScreenOff(true);
        QTest::qWait(200);
        QCOMPARE(m_started, 0);
    }

    void thePasswordHasGone()
    {
        g_settings_set_uint(m_settings, "lock-delay", 1);
        m_locker->setScreenOff(true);
        m_password = false;
        QTest::qWait(1300);
        QCOMPARE(m_started, 0);
    }

    void aPasswordHasCome()
    {
        m_password = false;
        g_settings_set_uint(m_settings, "lock-delay", 0);
        m_locker = std::make_unique<Locker>(true, [this] { ++m_started; }, m_ask);
        m_password = true;
        m_locker->setScreenOff(true);
        QTRY_COMPARE(m_started, 1);
    }

    void askedFor()
    {
        // The lock screen itself says why it does not lock.
        m_password = false;
        m_locker->now();
        QCOMPARE(m_started, 1);
    }

    void whetherItIsLocked()
    {
        QSignalSpy answers(m_locker.get(), &Locker::looked);
        m_locker->look();
        m_running = true;
        m_locker->look();
        m_locker = std::make_unique<Locker>(false, [this] { ++m_started; }, m_ask);
        QCOMPARE(answers, QList<QVariantList>({{false}, {true}}));
        QSignalSpy without(m_locker.get(), &Locker::looked);
        m_locker->look();
        QCOMPARE(without, QList<QVariantList>({{false}}));
    }

    void notInstalled()
    {
        g_settings_set_uint(m_settings, "lock-delay", 0);
        m_locker = std::make_unique<Locker>(false, [this] { ++m_started; }, m_ask);
        m_locker->setScreenOff(true);
        m_locker->now();
        QTest::qWait(100);
        QCOMPARE(m_started, 0);
    }
};

int main(int argc, char *argv[])
{
    qputenv("GSETTINGS_BACKEND", "memory");
    qputenv("GSETTINGS_SCHEMA_DIR", TEST_SCHEMAS);
    QCoreApplication app(argc, argv);
    TestLocker test;
    return QTest::qExec(&test, argc, argv);
}

#include "tst_locker.moc"
