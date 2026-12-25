// DisplaySettings against MockScreens, a compositor of the tests' own that only
// speaks wlr-output-management, and the file it saves against kanshi itself
// (skipped without it). Nothing reaches the computer's own desktop.
#include "displaysettings.h"
#include "mockscreens.h"

#include <QAbstractItemModelTester>
#include <QDir>
#include <QFile>
#include <QSignalSpy>
#include <QStandardPaths>
#include <QTest>
#include <csignal>

using namespace Qt::StringLiterals;

namespace {
const QString hdmi1 = u"HDMI-A-1"_s;
const QString hdmi2 = u"HDMI-A-2"_s;
const QStringList dellModes = {u"1920x1080@60000"_s, u"1920x1200@59950!"_s, u"1920x1080@50000"_s,
                               u"1280x720@60000"_s};

QVariant value(const DisplaySettings &display, int row, Screens::Role role)
{
    return display.screens()->data(display.screens()->index(row), role);
}
} // namespace

class TestDisplay : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void initTestCase();
    void init();
    void cleanup();

    void noCompositor();
    void screens();
    void screensComeAndGo();
    void changedElsewhere();
    void choicesOfAScreen();
    void scaleIsKeptAtOnce();
    void resolutionWaitsForAnAnswer();
    void keepsIt();
    void goesBackByItself();
    void goesBackWhenAsked();
    void goesBackWhenSettingsCloses();
    void refused();
    void outdatedIsAskedAgain();
    void theOtherScreenStaysBeside();
    void theScreenGoesWhileAsking();
    void nothingToDo();
    void cannotSave();
    void compositorGoes();
    void kanshiPutsItBack();

private:
    void plugDell() { m_server.plug(hdmi1, u"Dell Inc.|DELL U2415|7MT0"_s, dellModes); }

    MockScreens m_server;
    MockSystemd m_systemd;
};

void TestDisplay::initTestCase()
{
    MockScreens::isolate();
    if (MockSystemd::available())
        QVERIFY(m_systemd.start());
    QVERIFY2(m_server.start(), qPrintable(m_server.why()));
}

void TestDisplay::init()
{
    m_server.reset();
    m_systemd.asked.clear();
}

void TestDisplay::cleanup()
{
    QCOMPARE(m_server.mistakes(), QString());
}

void TestDisplay::noCompositor()
{
    m_server.stop();
    DisplaySettings display;
    QTest::qWait(100);
    QVERIFY(!display.available());
    QCOMPARE(display.summary(), QString());
    QCOMPARE(display.screens()->rowCount(), 0);
    // Nothing to change, and nothing goes wrong.
    display.choose(hdmi1, u"scale"_s, u"2"_s);
    display.keep();
    display.goBack();
    QVERIFY(display.choices(hdmi1, u"scale"_s).isEmpty());
    QVERIFY(m_server.start());
}

void TestDisplay::screens()
{
    m_server.plug(hdmi2, QString(), {u"1280x1024@60020!"_s});
    plugDell();
    DisplaySettings display;
    QAbstractItemModelTester tester(display.screens());
    QTRY_VERIFY(display.available());
    QCOMPARE(display.screens()->property("count").toInt(), 2);
    // By their plugs, not as they came.
    QCOMPARE(value(display, 0, Screens::NameRole).toString(), hdmi1);
    QCOMPARE(value(display, 0, Screens::TitleRole).toString(), u"DELL U2415"_s);
    QCOMPARE(value(display, 0, Screens::ResolutionRole).toString(), u"1920 × 1080"_s);
    QCOMPARE(value(display, 0, Screens::RefreshRole).toString(), u"60 Hz"_s);
    QCOMPARE(value(display, 0, Screens::ScaleRole).toString(), u"100%"_s);
    QCOMPARE(value(display, 0, Screens::RotationRole).toString(), u"Standard"_s);
    QCOMPARE(value(display, 0, Screens::ChoicesRole).toList(), (QVariantList{3, 2, 5, 4}));
    QCOMPARE(value(display, 1, Screens::TitleRole).toString(), u"HDMI 2"_s);
    QCOMPARE(display.summary(), u"2 screens"_s);
}

void TestDisplay::screensComeAndGo()
{
    DisplaySettings display;
    QAbstractItemModelTester tester(display.screens());
    QTRY_VERIFY(display.available());
    QCOMPARE(display.screens()->rowCount(), 0);
    QCOMPARE(display.summary(), QString());
    plugDell();
    QTRY_COMPARE(display.screens()->rowCount(), 1);
    QCOMPARE(display.summary(), u"1920 × 1080"_s);
    m_server.plug(hdmi2, QString(), {u"1280x1024@60020!"_s});
    QTRY_COMPARE(display.screens()->rowCount(), 2);
    m_server.unplug(hdmi1);
    QTRY_COMPARE(display.screens()->rowCount(), 1);
    QCOMPARE(value(display, 0, Screens::NameRole).toString(), hdmi2);
    // One that is off has nothing to set.
    m_server.set(hdmi2, u"off"_s, 1);
    QTRY_COMPARE(display.screens()->rowCount(), 0);
    m_server.set(hdmi2, u"off"_s, 0);
    QTRY_COMPARE(display.screens()->rowCount(), 1);
    QCOMPARE(display.summary(), u"1280 × 1024"_s);
}

void TestDisplay::changedElsewhere()
{
    plugDell();
    DisplaySettings display;
    QTRY_COMPARE(display.screens()->rowCount(), 1);
    m_server.set(hdmi1, u"scale"_s, 1.5);
    QTRY_COMPARE(value(display, 0, Screens::ScaleRole).toString(), u"150%"_s);
    m_server.set(hdmi1, u"transform"_s, 1);
    QTRY_COMPARE(value(display, 0, Screens::RotationRole).toString(), u"90°"_s);
    // It is not Settings' to keep.
    QVERIFY(!display.asking());
    QCOMPARE(m_server.saved(), QString());
}

void TestDisplay::choicesOfAScreen()
{
    plugDell();
    DisplaySettings display;
    QTRY_COMPARE(display.screens()->rowCount(), 1);
    const QVariantList resolutions = display.choices(hdmi1, u"resolution"_s);
    QCOMPARE(resolutions.size(), 3);
    QCOMPARE(resolutions[0].toMap(),
             (QVariantMap{{u"value"_s, u"1920x1200"_s},
                          {u"text"_s, u"1920 × 1200"_s},
                          {u"detail"_s, u"Recommended"_s},
                          {u"current"_s, false}}));
    QCOMPARE(resolutions[1].toMap().value(u"current"_s).toBool(), true);
    QCOMPARE(display.choices(hdmi1, u"refresh"_s).size(), 2);
    QVERIFY(display.choices(hdmi1, u"colour"_s).isEmpty());
    QVERIFY(display.choices(hdmi2, u"scale"_s).isEmpty());
}

void TestDisplay::scaleIsKeptAtOnce()
{
    plugDell();
    DisplaySettings display;
    QTRY_COMPARE(display.screens()->rowCount(), 1);
    display.choose(hdmi1, u"scale"_s, u"1.25"_s);
    QTRY_COMPARE(value(display, 0, Screens::ScaleRole).toString(), u"125%"_s);
    QCOMPARE(m_server.state(hdmi1), u"1920x1080@60000 at 0,0 scale 1.25 transform 0"_s);
    QVERIFY(!display.asking());
    QTRY_VERIFY(m_server.saved().contains(u"\toutput \"Dell Inc. DELL U2415 7MT0\" enable mode 1920x1080@60.000Hz "
                                          "position 0,0 scale 1.25 transform normal\n"_s));
    // kanshi reads the file again, or starts.
    if (!MockSystemd::available())
        QSKIP("needs dbus-daemon");
    QTRY_COMPARE(m_systemd.asked, QStringList{u"mfruitos-displays.service replace"_s});
}

void TestDisplay::resolutionWaitsForAnAnswer()
{
    plugDell();
    DisplaySettings display;
    QTRY_COMPARE(display.screens()->rowCount(), 1);
    QCOMPARE(display.property("secondsToAnswer").toInt(), 20);
    QSignalSpy asking(&display, &DisplaySettings::askingChanged);
    display.choose(hdmi1, u"resolution"_s, u"1280x720"_s);
    QTRY_VERIFY(display.asking());
    QCOMPARE(asking.size(), 1);
    QCOMPARE(display.askingAbout(), u"resolution"_s);
    QCOMPARE(display.secondsLeft(), 20);
    QCOMPARE(m_server.state(hdmi1), u"1280x720@60000 at 0,0 scale 1 transform 0"_s);
    // It is on the screen, and nowhere else yet.
    QCOMPARE(m_server.saved(), QString());
    QVERIFY(m_systemd.asked.isEmpty());
    // One question at a time.
    display.choose(hdmi1, u"scale"_s, u"1.25"_s);
    QTest::qWait(50);
    QCOMPARE(m_server.applied(), 1);
    QTRY_COMPARE_WITH_TIMEOUT(display.secondsLeft(), 19, 2000);
}

void TestDisplay::keepsIt()
{
    plugDell();
    DisplaySettings display;
    display.setProperty("secondsToAnswer", 1);
    QTRY_COMPARE(display.screens()->rowCount(), 1);
    display.choose(hdmi1, u"rotation"_s, u"1"_s);
    QTRY_VERIFY(display.asking());
    QCOMPARE(display.askingAbout(), u"rotation"_s);
    display.keep();
    QVERIFY(!display.asking());
    QTRY_VERIFY(m_server.saved().contains(u" transform 90\n"_s));
    // It stays.
    QTest::qWait(1300);
    QCOMPARE(m_server.state(hdmi1), u"1920x1080@60000 at 0,0 scale 1 transform 1"_s);
    QCOMPARE(m_server.applied(), 1);
}

void TestDisplay::goesBackByItself()
{
    plugDell();
    DisplaySettings display;
    display.setProperty("secondsToAnswer", 2);
    QTRY_COMPARE(display.screens()->rowCount(), 1);
    display.choose(hdmi1, u"refresh"_s, u"50000"_s);
    QTRY_VERIFY(display.asking());
    QCOMPARE(display.askingAbout(), u"refresh"_s);
    QCOMPARE(m_server.state(hdmi1), u"1920x1080@50000 at 0,0 scale 1 transform 0"_s);
    QTRY_VERIFY_WITH_TIMEOUT(!display.asking(), 3000);
    QTRY_COMPARE(m_server.state(hdmi1), u"1920x1080@60000 at 0,0 scale 1 transform 0"_s);
    QCOMPARE(m_server.saved(), QString());
    // And another can be tried, once the compositor has answered: the screen
    // is back a moment before that, and a choice made meanwhile is left out.
    QTRY_VERIFY((display.choose(hdmi1, u"rotation"_s, u"2"_s), display.asking()));
}

void TestDisplay::goesBackWhenAsked()
{
    plugDell();
    m_server.set(hdmi1, u"scale"_s, 2);
    DisplaySettings display;
    QTRY_COMPARE(display.screens()->rowCount(), 1);
    display.choose(hdmi1, u"resolution"_s, u"1280x720"_s);
    QTRY_VERIFY(display.asking());
    // The scale came down with it, and goes back with it.
    QCOMPARE(m_server.state(hdmi1), u"1280x720@60000 at 0,0 scale 1.5 transform 0"_s);
    display.goBack();
    QVERIFY(!display.asking());
    QTRY_COMPARE(m_server.state(hdmi1), u"1920x1080@60000 at 0,0 scale 2 transform 0"_s);
    QCOMPARE(m_server.saved(), QString());
}

void TestDisplay::goesBackWhenSettingsCloses()
{
    plugDell();
    {
        DisplaySettings display;
        QTRY_COMPARE(display.screens()->rowCount(), 1);
        display.choose(hdmi1, u"resolution"_s, u"1280x720"_s);
        QTRY_VERIFY(display.asking());
    }
    QCOMPARE(m_server.state(hdmi1), u"1920x1080@60000 at 0,0 scale 1 transform 0"_s);
    // Closed before the compositor answered at all.
    {
        DisplaySettings display;
        QTRY_COMPARE(display.screens()->rowCount(), 1);
        display.choose(hdmi1, u"rotation"_s, u"1"_s);
    }
    QCOMPARE(m_server.state(hdmi1), u"1920x1080@60000 at 0,0 scale 1 transform 0"_s);
    QCOMPARE(m_server.saved(), QString());
    // What was kept stays.
    {
        DisplaySettings display;
        QTRY_COMPARE(display.screens()->rowCount(), 1);
        display.choose(hdmi1, u"rotation"_s, u"1"_s);
        QTRY_VERIFY(display.asking());
        display.keep();
    }
    QCOMPARE(m_server.state(hdmi1), u"1920x1080@60000 at 0,0 scale 1 transform 1"_s);
}

void TestDisplay::refused()
{
    plugDell();
    DisplaySettings display;
    QTRY_COMPARE(display.screens()->rowCount(), 1);
    QSignalSpy failed(&display, &DisplaySettings::failed);
    m_server.refuse(1);
    display.choose(hdmi1, u"resolution"_s, u"1920x1200"_s);
    QTRY_COMPARE(failed.size(), 1);
    QCOMPARE(failed[0][0].toString(), u"The screen did not accept that setting. It stays as it was."_s);
    QVERIFY(!display.asking());
    QCOMPARE(m_server.saved(), QString());
    // The next one works.
    display.choose(hdmi1, u"scale"_s, u"1.5"_s);
    QTRY_COMPARE(value(display, 0, Screens::ScaleRole).toString(), u"150%"_s);
    QCOMPARE(failed.size(), 1);
}

void TestDisplay::outdatedIsAskedAgain()
{
    plugDell();
    DisplaySettings display;
    QTRY_COMPARE(display.screens()->rowCount(), 1);
    QSignalSpy failed(&display, &DisplaySettings::failed);
    m_server.outdate(2);
    display.choose(hdmi1, u"scale"_s, u"1.5"_s);
    QTRY_COMPARE(m_server.state(hdmi1), u"1920x1080@60000 at 0,0 scale 1.5 transform 0"_s);
    // Saved, so the compositor's answer has come.
    QTRY_VERIFY(m_server.saved().contains(u" scale 1.5 "_s));
    // Always too late: it gives up, and says so.
    m_server.outdate(1000);
    display.choose(hdmi1, u"scale"_s, u"2"_s);
    QTRY_COMPARE(failed.size(), 1);
    m_server.outdate(0);
    QCOMPARE(m_server.state(hdmi1), u"1920x1080@60000 at 0,0 scale 1.5 transform 0"_s);
}

void TestDisplay::theOtherScreenStaysBeside()
{
    plugDell();
    m_server.plug(hdmi2, QString(), {u"1280x1024@60020!"_s});
    DisplaySettings display;
    QTRY_COMPARE(display.screens()->rowCount(), 2);
    display.choose(hdmi1, u"scale"_s, u"1.5"_s);
    QTRY_COMPARE(m_server.state(hdmi2), u"1280x1024@60020 at 1280,0 scale 1 transform 0"_s);
    // Both are in the profile, which is for the two together.
    QTRY_VERIFY(m_server.saved().contains(u"\toutput \"HDMI-A-2\" enable mode 1280x1024@60.020Hz position 1280,0 "_s));
    // One that is off stays off.
    m_server.set(hdmi2, u"off"_s, 1);
    QTRY_COMPARE(display.screens()->rowCount(), 1);
    display.choose(hdmi1, u"scale"_s, u"1"_s);
    QTRY_COMPARE(m_server.state(hdmi1), u"1920x1080@60000 at 0,0 scale 1 transform 0"_s);
    QCOMPARE(m_server.state(hdmi2), u"off"_s);
    QTRY_VERIFY(m_server.saved().contains(u"\toutput \"HDMI-A-2\" disable\n"_s));
}

void TestDisplay::theScreenGoesWhileAsking()
{
    plugDell();
    m_server.plug(hdmi2, QString(), {u"1280x1024@60020!"_s});
    DisplaySettings display;
    QTRY_COMPARE(display.screens()->rowCount(), 2);
    display.choose(hdmi1, u"rotation"_s, u"1"_s);
    QTRY_VERIFY(display.asking());
    m_server.unplug(hdmi1);
    QTRY_VERIFY(!display.asking());
    QCOMPARE(m_server.saved(), QString());
    // Something else may be unplugged meanwhile.
    display.choose(hdmi2, u"rotation"_s, u"2"_s);
    QTRY_VERIFY(display.asking());
    plugDell();
    QTRY_COMPARE(display.screens()->rowCount(), 2);
    QVERIFY(display.asking());
    display.goBack();
    QTRY_VERIFY(m_server.state(hdmi2).endsWith(u"transform 0"_s));
    QVERIFY(m_server.state(hdmi1).startsWith(u"1920x1080@60000"_s));
}

void TestDisplay::nothingToDo()
{
    plugDell();
    DisplaySettings display;
    QTRY_COMPARE(display.screens()->rowCount(), 1);
    display.choose(hdmi1, u"scale"_s, u"1"_s);
    display.choose(hdmi1, u"resolution"_s, u"1x1"_s);
    display.choose(hdmi1, u"colour"_s, u"red"_s);
    display.choose(hdmi2, u"scale"_s, u"2"_s);
    display.keep();
    display.goBack();
    QTest::qWait(100);
    QCOMPARE(m_server.applied(), 0);
    QCOMPARE(m_server.saved(), QString());
}

void TestDisplay::cannotSave()
{
    plugDell();
    // A folder is in the file's place.
    QVERIFY(QDir().mkpath(MockScreens::savedPath() + u"/x"_s));
    DisplaySettings display;
    QTRY_COMPARE(display.screens()->rowCount(), 1);
    QSignalSpy failed(&display, &DisplaySettings::failed);
    display.choose(hdmi1, u"scale"_s, u"1.5"_s);
    QTRY_COMPARE(failed.size(), 1);
    QCOMPARE(failed[0][0].toString(), u"The setting could not be saved. It lasts until you log out."_s);
    QVERIFY(QDir(MockScreens::savedPath()).removeRecursively());
    QCOMPARE(m_server.state(hdmi1), u"1920x1080@60000 at 0,0 scale 1.5 transform 0"_s);
    QVERIFY(m_systemd.asked.isEmpty());
}

void TestDisplay::compositorGoes()
{
    plugDell();
    DisplaySettings display;
    QTRY_COMPARE(display.screens()->rowCount(), 1);
    display.choose(hdmi1, u"rotation"_s, u"1"_s);
    QTRY_VERIFY(display.asking());
    m_server.stop();
    QTRY_VERIFY(!display.available());
    QVERIFY(!display.asking());
    QCOMPARE(display.screens()->rowCount(), 0);
    display.choose(hdmi1, u"scale"_s, u"2"_s);
    QVERIFY(m_server.start());
}

void TestDisplay::kanshiPutsItBack()
{
    const QString program = QStandardPaths::findExecutable(u"kanshi"_s);
    if (program.isEmpty())
        QSKIP("needs kanshi");
    plugDell();
    m_server.plug(hdmi2, u"A \"B\"|C|"_s, {u"1280x1024@60020!"_s, u"1024x768@60004"_s});
    {
        DisplaySettings display;
        QTRY_COMPARE(display.screens()->rowCount(), 2);
        for (const auto &[setting, value] : {std::pair{u"resolution"_s, u"1280x720"_s}, {u"rotation"_s, u"3"_s}}) {
            display.choose(hdmi1, setting, value);
            QTRY_VERIFY(display.asking());
            display.keep();
        }
        display.choose(hdmi1, u"scale"_s, u"1.25"_s);
        QTRY_VERIFY(m_server.saved().contains(u" scale 1.25 "_s));
    }
    const QString first = m_server.state(hdmi1);
    const QString second = m_server.state(hdmi2);
    QCOMPARE(first, u"1280x720@60000 at 0,0 scale 1.25 transform 3"_s);
    // The next login: the screens as the compositor starts with them.
    m_server.unplug(hdmi1);
    m_server.unplug(hdmi2);
    m_server.plug(hdmi2, u"A \"B\"|C|"_s, {u"1280x1024@60020!"_s, u"1024x768@60004"_s});
    plugDell();
    QVERIFY(m_server.state(hdmi1) != first);
    QProcess kanshi;
    kanshi.setProcessChannelMode(QProcess::MergedChannels);
    kanshi.start(program, {u"--config"_s, MockScreens::savedPath()});
    const auto stop = qScopeGuard([&] {
        kanshi.terminate();
        if (!kanshi.waitForFinished(3000))
            kanshi.kill();
        kanshi.waitForFinished(1000);
    });
    QTRY_COMPARE(m_server.state(hdmi1), first);
    QCOMPARE(m_server.state(hdmi2), second);
    // While it runs it leaves alone what Settings only tries out.
    const int before = m_server.applied();
    DisplaySettings display;
    QTRY_COMPARE(display.screens()->rowCount(), 2);
    display.choose(hdmi1, u"rotation"_s, u"0"_s);
    QTRY_VERIFY(display.asking());
    QTest::qWait(300);
    QCOMPARE(m_server.applied(), before + 1);
    QVERIFY(m_server.state(hdmi1).endsWith(u"transform 0"_s));
    display.keep();
    // And takes the new settings when systemd reloads it (SIGHUP).
    QTRY_VERIFY(m_server.saved().contains(u" transform normal\n"_s));
    m_server.unplug(hdmi1);
    plugDell();
    ::kill(pid_t(kanshi.processId()), SIGHUP);
    QTRY_COMPARE(m_server.state(hdmi1), u"1280x720@60000 at 0,0 scale 1.25 transform 0"_s);
}

QTEST_GUILESS_MAIN(TestDisplay)

#include "tst_display.moc"
