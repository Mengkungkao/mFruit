// Rest: the screens fade and turn off once nobody is there, or at once when
// asked, and what brings them back; against a compositor made for the test.
// And the choice of when, in GNOME's settings.

// GLib's headers first: they use "signals" as a name, which Qt's headers make
// a keyword.
#include "gnomesettings.h"

#include "rest.h"
#include "restchoices.h"

#include <QDir>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>

using namespace Qt::StringLiterals;

class Compositor : public RestScreens
{
    Q_OBJECT

public:
    bool canTurnOff() const override { return monitor; }
    void turn(bool on) override { this->on = on; turned << on; }
    void watch(int milliseconds) override { watched = milliseconds; }
    void listen(bool on) override { listening = on; }

    bool monitor = true;
    bool on = true;
    QList<bool> turned;
    int watched = -1;
    bool listening = false;
};

class TestRest : public QObject
{
    Q_OBJECT

private:
    GSettings *m_session = nullptr;
    Compositor *m_screens = nullptr;
    std::unique_ptr<Rest> m_rest;

    void idle()
    {
        Q_EMIT m_screens->idled();
        Q_EMIT m_screens->quiet();
    }

private Q_SLOTS:
    void initTestCase()
    {
        m_session = g_settings_new("org.gnome.desktop.session");
    }

    void init()
    {
        g_settings_reset(m_session, "idle-delay");
        m_screens = new Compositor;
        m_rest = std::make_unique<Rest>(m_screens);
    }

    void cleanup() { m_rest.reset(); }

    void cleanupTestCase() { g_object_unref(m_session); }

    void theComputersButtonEndsIt()
    {
        m_rest->end();
        QVERIFY(m_screens->turned == QList<bool>{true} && !m_rest->dark());
        m_rest->now();
        m_rest->end();
        QVERIFY(!m_rest->dark() && m_screens->on);
        m_rest->now();
        Q_EMIT m_screens->quiet();
        QTRY_VERIFY(m_rest->resting());
        m_rest->end();
        QVERIFY(!m_rest->dark() && m_screens->on && !m_screens->listening);
    }

    void theChoice()
    {
        RestChoices choices;
        QSignalSpy changes(&choices, &RestChoices::changed);
        QVERIFY(choices.available());
        QCOMPARE(choices.seconds(), 600);
        choices.setSeconds(60);
        QCOMPARE(g_settings_get_uint(m_session, "idle-delay"), 60u);
        QCOMPARE(changes.count(), 1);
        // Another program's, and what is no time.
        g_settings_set_uint(m_session, "idle-delay", 0);
        QCOMPARE(changes.count(), 2);
        QCOMPARE(choices.seconds(), 0);
        g_settings_set_uint(m_session, "idle-delay", 4294967295u);
        QCOMPARE(choices.seconds(), 86400);
        choices.setSeconds(-5);
        QCOMPARE(choices.seconds(), 0);
    }

    void followsTheChoice()
    {
        QCOMPARE(m_screens->watched, 600000);
        g_settings_set_uint(m_session, "idle-delay", 120);
        QCOMPARE(m_screens->watched, 120000);
        g_settings_set_uint(m_session, "idle-delay", 0);
        QCOMPARE(m_screens->watched, 0);
    }

    // What a shell that crashed left off.
    void turnsThemOnAtFirst()
    {
        QCOMPARE(m_screens->turned, QList<bool>{true});
        QVERIFY(m_rest->available() && !m_rest->dark() && !m_rest->resting());
    }

    void nobodyIsThere()
    {
        QSignalSpy changes(m_rest.get(), &Rest::changed);
        idle();
        QVERIFY(m_rest->dark() && !m_rest->resting() && m_screens->on);
        QCOMPARE(m_rest->fadeTime(), Rest::idleFade);
        // Not before they are black.
        QTest::qWait(500);
        QVERIFY(m_screens->on);
        QTRY_VERIFY_WITH_TIMEOUT(m_rest->resting(), Rest::idleFade + 1000);
        QVERIFY(!m_screens->on && m_screens->listening);
        QCOMPARE(changes.count(), 2);
        // A video that starts, or ends, does not wake them; a touch does.
        Q_EMIT m_screens->resumed();
        QVERIFY(m_rest->resting());
        Q_EMIT m_screens->input();
        QVERIFY(!m_rest->dark() && !m_rest->resting() && m_screens->on && !m_screens->listening);
        // And again the next time.
        idle();
        QVERIFY(m_rest->dark());
    }

    void backAsTheyFade()
    {
        idle();
        QTest::qWait(200);
        Q_EMIT m_screens->input();
        Q_EMIT m_screens->resumed();
        QVERIFY(!m_rest->dark());
        QTest::qWait(Rest::idleFade + 200);
        QVERIFY(!m_rest->dark());
        // They never went off.
        QCOMPARE(m_screens->turned, QList<bool>{true});
    }

    void asked()
    {
        m_rest->now();
        QVERIFY(m_rest->dark());
        QCOMPARE(m_rest->fadeTime(), Rest::askedFade);
        // The button is let go of after they are black.
        QTest::qWait(Rest::askedFade + 200);
        QVERIFY(m_rest->dark() && !m_rest->resting());
        Q_EMIT m_screens->quiet();
        QVERIFY(m_rest->resting() && !m_screens->on);
        // Once more changes nothing.
        m_rest->now();
        QVERIFY(m_rest->resting());
        Q_EMIT m_screens->input();
        QVERIFY(!m_rest->dark() && m_screens->on);
    }

    // The black starts to fade as "dark" changes: its time is there by then.
    void theTimeComesFirst()
    {
        int known = 0;
        connect(m_rest.get(), &Rest::fadeTimeChanged, this, [&] { known = m_rest->dark() ? -1 : m_rest->fadeTime(); });
        m_rest->now();
        QCOMPARE(known, Rest::askedFade);
        Q_EMIT m_screens->quiet();
        QTRY_VERIFY(m_rest->resting());
        Q_EMIT m_screens->input();
        idle();
        QCOMPARE(known, Rest::idleFade);
        QVERIFY(m_rest->dark());
    }

    void askedAndStillThere()
    {
        m_rest->now();
        Q_EMIT m_screens->quiet();
        Q_EMIT m_screens->input();
        QVERIFY(m_rest->dark());
        QTRY_VERIFY_WITH_TIMEOUT(!m_rest->dark(), Rest::askedFade + Rest::patience + 1000);
        QCOMPARE(m_screens->turned, QList<bool>{true});
    }

    void aVirtualScreen()
    {
        QSignalSpy available(m_rest.get(), &Rest::availableChanged);
        m_screens->monitor = false;
        Q_EMIT m_screens->changed();
        QCOMPARE(available.count(), 1);
        QVERIFY(!m_rest->available());
        idle();
        m_rest->now();
        QVERIFY(!m_rest->dark());
        m_screens->monitor = true;
        Q_EMIT m_screens->changed();
        QCOMPARE(available.count(), 2);
        m_rest->now();
        QVERIFY(m_rest->dark());
    }

    void anotherScreen()
    {
        m_rest->now();
        Q_EMIT m_screens->quiet();
        QTRY_VERIFY(m_rest->resting());
        Q_EMIT m_screens->changed();
        QVERIFY(!m_rest->dark() && m_screens->on);
    }

    void aScreenThatDoesNot()
    {
        m_rest->now();
        Q_EMIT m_screens->quiet();
        QTRY_VERIFY(m_rest->resting());
        Q_EMIT m_screens->failed();
        QVERIFY(!m_rest->dark() && m_screens->on);
        const qsizetype turned = m_screens->turned.count();
        Q_EMIT m_screens->failed();
        QCOMPARE(m_screens->turned.count(), turned);
    }

    void monitors()
    {
        QTemporaryDir folder;
        QVERIFY(QDir(folder.path()).mkpath(u"card1-HDMI-A-1"_s));
        QVERIFY(QDir(folder.path()).mkpath(u"card0"_s));
        QVERIFY(Rest::isMonitor(folder.path(), u"HDMI-A-1"_s));
        for (const QString &name : {u"HDMI-A-2"_s, u"NOOP-fallback"_s, u"HEADLESS-1"_s, u"*"_s, QString()})
            QVERIFY2(!Rest::isMonitor(folder.path(), name), qPrintable(name));
    }
};

int main(int argc, char **argv)
{
    qputenv("GSETTINGS_BACKEND", "memory");
    qputenv("GSETTINGS_SCHEMA_DIR", TEST_SCHEMAS);
    QCoreApplication app(argc, argv);
    TestRest test;
    return QTest::qExec(&test, argc, argv);
}

#include "tst_rest.moc"
