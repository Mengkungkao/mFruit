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

const QStringList tvModes = {u"3840x2160@30000!"_s, u"1920x1080@60000"_s, u"1280x720@60000"_s};

// The arrangements by their values, "*" the one in use.
QStringList offered(const DisplaySettings &display)
{
    QStringList list;
    const QVariantList arrangements = display.property("arrangements").toList();
    for (const QVariant &arrangement : arrangements) {
        const QVariantMap map = arrangement.toMap();
        list << map.value(u"value"_s).toString() + (map.value(u"current"_s).toBool() ? u"*"_s : QString());
    }
    return list;
}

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
    void kanshiKeepsThePanelTurned();

    void arrangements();
    void shapes();
    void duplicates();
    void putBackWhenPushedAside();
    void neverPutsItBackForEver();
    void anArrangementGoesBack();
    void duplicatingChangesBoth();
    void onlyOneIsUnpluggedWhileAsking();
    void neverAllOff();
    void aVirtualScreenIsNoneInUse();
    void theMainScreen();
    void aScreenIsMoved();
    void backToTheExtendedDesktop();
    void kanshiTurnsTheOtherOn();
    void theSavedPlacesAfterPluggingIn();
    void kanshiDuplicatesAfterPluggingIn();

private:
    void plugDell() { m_server.plug(hdmi1, u"Dell Inc.|DELL U2415|7MT0"_s, dellModes); }
    void plugTv() { m_server.plug(hdmi2, u"Acme|TV|1"_s, tvModes); }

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

// Turned alone; then with a monitor that no profile knows, as with an HDMI
// port that is forced on.
void TestDisplay::kanshiKeepsThePanelTurned()
{
    const QString program = QStandardPaths::findExecutable(u"kanshi"_s);
    if (program.isEmpty())
        QSKIP("needs kanshi");
    const QString panel = u"DSI-1"_s;
    m_server.plug(panel, QString(), {u"800x1280@60000!"_s});
    {
        DisplaySettings display;
        QTRY_COMPARE(display.screens()->rowCount(), 1);
        display.choose(panel, u"rotation"_s, u"3"_s);
        QTRY_VERIFY(display.asking());
        display.keep();
        QTRY_VERIFY(m_server.saved().contains(u" transform 270\n"_s));
    }
    for (const QString &identity : {QString(), u"Acme|TV|1"_s}) {
        m_server.unplug(panel);
        m_server.unplug(hdmi1);
        m_server.plug(hdmi1, identity, tvModes);
        m_server.plug(panel, QString(), {u"800x1280@60000!"_s});
        QVERIFY(m_server.state(panel).endsWith(u"transform 0"_s));
        QProcess kanshi;
        kanshi.start(program, {u"--config"_s, MockScreens::savedPath()});
        const auto stop = qScopeGuard([&] {
            kanshi.terminate();
            if (!kanshi.waitForFinished(3000))
                kanshi.kill();
            kanshi.waitForFinished(1000);
        });
        QTRY_VERIFY(m_server.state(panel).endsWith(u"transform 3"_s));
        QVERIFY(m_server.state(hdmi1).startsWith(u"3840x2160@30000 at 0,0 "_s));
    }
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

// Two screens ------------------------------------------------------------------

void TestDisplay::arrangements()
{
    plugDell();
    DisplaySettings display;
    QTRY_COMPARE(display.screens()->rowCount(), 1);
    // One screen: nothing to choose, nothing to arrange.
    QCOMPARE(offered(display), QStringList());
    QCOMPARE(display.arrangement(), QString());
    QCOMPARE(display.mainScreen(), hdmi1);
    plugTv();
    QTRY_COMPARE(offered(display), (QStringList{u"extend*"_s, u"duplicate"_s, u"only:HDMI-A-1"_s, u"only:HDMI-A-2"_s}));
    QCOMPARE(display.property("arrangements").toList()[3].toMap(),
             (QVariantMap{{u"value"_s, u"only:HDMI-A-2"_s},
                          {u"text"_s, u"TV Only"_s},
                          {u"detail"_s, QString()},
                          {u"current"_s, false},
                          {u"possible"_s, true}}));
    const QVariantList layout = display.property("layout").toList();
    QCOMPARE(layout.size(), 2);
    QCOMPARE(layout[1].toMap(), (QVariantMap{{u"name"_s, hdmi2},
                                             {u"title"_s, u"TV"_s},
                                             {u"x"_s, 1920},
                                             {u"y"_s, 0},
                                             {u"width"_s, 3840},
                                             {u"height"_s, 2160},
                                             {u"main"_s, false}}));
    // One of them off is one of the arrangements too.
    m_server.set(hdmi1, u"off"_s, 1);
    QTRY_COMPARE(display.arrangement(), u"only:HDMI-A-2"_s);
    QCOMPARE(display.mainScreen(), hdmi2);
    m_server.unplug(hdmi1);
    QTRY_COMPARE(offered(display), QStringList());
}

// For the pictures: as on the extended desktop, whatever they do now, and
// in the order of arrangements (by their plugs).
void TestDisplay::shapes()
{
    const auto shape = [](int x, int width, int height, bool builtIn) {
        return QVariantMap{{u"x"_s, x}, {u"y"_s, 0}, {u"width"_s, width}, {u"height"_s, height}, {u"builtIn"_s, builtIn}};
    };
    const QString panel = u"DSI-1"_s;
    plugDell();
    DisplaySettings display;
    QTRY_COMPARE(display.screens()->rowCount(), 1);
    QCOMPARE(display.shapes(), QVariantList());
    m_server.plug(panel, QString(), {u"480x640@70981!"_s});
    QTRY_COMPARE(display.shapes(), (QVariantList{shape(1920, 480, 640, true), shape(0, 1920, 1080, false)}));
    // On its side, and alone.
    m_server.set(panel, u"transform"_s, 3);
    QTRY_COMPARE(display.shapes(), (QVariantList{shape(1920, 640, 480, true), shape(0, 1920, 1080, false)}));
    m_server.set(hdmi1, u"off"_s, 1);
    QTRY_COMPARE(display.arrangement(), u"only:DSI-1"_s);
    QCOMPARE(display.shapes().size(), 2);
    QCOMPARE(display.shapes()[0].toMap()[u"width"_s], 640);
}

void TestDisplay::duplicates()
{
    plugDell();
    plugTv();
    DisplaySettings display;
    QTRY_COMPARE(display.screens()->rowCount(), 2);
    display.arrange(u"duplicate"_s);
    QTRY_VERIFY(display.asking());
    QCOMPARE(display.askingAbout(), u"arrangement"_s);
    QCOMPARE(m_server.state(hdmi1), u"1920x1080@60000 at 0,0 scale 1 transform 0"_s);
    QCOMPARE(m_server.state(hdmi2), u"1920x1080@60000 at 0,0 scale 1 transform 0"_s);
    QTRY_COMPARE(display.arrangement(), u"duplicate"_s);
    QCOMPARE(display.summary(), u"Duplicate"_s);
    // One change, for both screens at once.
    QCOMPARE(m_server.applied(), 1);
    QCOMPARE(m_server.saved(), QString());
    display.keep();
    // For these two, for when they are extended again, and each alone.
    QTRY_COMPARE(m_server.saved().count(u"profile {"_s), 4);
    if (!MockSystemd::available())
        QSKIP("needs dbus-daemon");
    QTRY_COMPARE(m_systemd.asked, QStringList{u"mfruitos-displays.service replace"_s});
    // What it is already, and what it cannot be.
    display.arrange(u"duplicate"_s);
    display.arrange(u"only:DP-1"_s);
    display.arrange(QString());
    QTest::qWait(50);
    QCOMPARE(m_server.applied(), 1);
}

// The compositor may move a screen to make room for another, and still say
// that all went well: it is asked again.
void TestDisplay::putBackWhenPushedAside()
{
    plugDell();
    plugTv();
    DisplaySettings display;
    QTRY_COMPARE(display.screens()->rowCount(), 2);
    m_server.pushAside(1);
    display.arrange(u"duplicate"_s);
    QTRY_VERIFY(display.asking());
    QCOMPARE(m_server.state(hdmi1), u"1920x1080@60000 at 0,0 scale 1 transform 0"_s);
    QCOMPARE(m_server.state(hdmi2), u"1920x1080@60000 at 0,0 scale 1 transform 0"_s);
    QCOMPARE(m_server.applied(), 2);
    QCOMPARE(display.arrangement(), u"duplicate"_s);
}

void TestDisplay::neverPutsItBackForEver()
{
    plugDell();
    plugTv();
    DisplaySettings display;
    QTRY_COMPARE(display.screens()->rowCount(), 2);
    QSignalSpy failed(&display, &DisplaySettings::failed);
    // As often as it is asked; then going back works.
    m_server.pushAside(5);
    display.arrange(u"duplicate"_s);
    QTRY_COMPARE(display.arrangement(), u"extend"_s);
    QTRY_COMPARE(failed.size(), 1);
    QCOMPARE(failed[0][0].toString(), u"The screens did not accept that. They stay as they were."_s);
    QTRY_COMPARE(m_server.applied(), 6);
    QTRY_COMPARE(m_server.state(hdmi1), u"1920x1080@60000 at 0,0 scale 1 transform 0"_s);
    QCOMPARE(m_server.state(hdmi2), u"3840x2160@30000 at 1920,0 scale 1 transform 0"_s);
    QVERIFY(!display.asking());
    QCOMPARE(m_server.saved(), QString());
}

void TestDisplay::anArrangementGoesBack()
{
    plugDell();
    plugTv();
    DisplaySettings display;
    display.setProperty("secondsToAnswer", 1);
    QTRY_COMPARE(display.screens()->rowCount(), 2);
    display.arrange(u"only:HDMI-A-2"_s);
    QTRY_VERIFY(display.asking());
    QCOMPARE(m_server.state(hdmi1), u"off"_s);
    QCOMPARE(m_server.state(hdmi2), u"3840x2160@30000 at 0,0 scale 1 transform 0"_s);
    // Nobody could see it.
    QTRY_VERIFY_WITH_TIMEOUT(!display.asking(), 2500);
    QTRY_COMPARE(m_server.state(hdmi1), u"1920x1080@60000 at 0,0 scale 1 transform 0"_s);
    QTRY_COMPARE(m_server.state(hdmi2), u"3840x2160@30000 at 1920,0 scale 1 transform 0"_s);
    QCOMPARE(m_server.saved(), QString());
    // The compositor refuses: as it was, and it says so.
    QSignalSpy failed(&display, &DisplaySettings::failed);
    m_server.refuse(1);
    QTRY_VERIFY((display.arrange(u"duplicate"_s), failed.size() == 1));
    QCOMPARE(failed[0][0].toString(), u"The screens did not accept that. They stay as they were."_s);
    QCOMPARE(display.arrangement(), u"extend"_s);
}

void TestDisplay::duplicatingChangesBoth()
{
    plugDell();
    plugTv();
    DisplaySettings display;
    QTRY_COMPARE(display.screens()->rowCount(), 2);
    display.arrange(u"duplicate"_s);
    QTRY_VERIFY(display.asking());
    display.keep();
    QCOMPARE(display.choices(hdmi2, u"resolution"_s).size(), 2);
    QCOMPARE(value(display, 1, Screens::ChoicesRole).toList()[0].toInt(), 2);
    display.choose(hdmi2, u"scale"_s, u"1.5"_s);
    QTRY_COMPARE(m_server.state(hdmi1), u"1920x1080@60000 at 0,0 scale 1.5 transform 0"_s);
    QCOMPARE(m_server.state(hdmi2), u"1920x1080@60000 at 0,0 scale 1.5 transform 0"_s);
    QTRY_COMPARE(display.arrangement(), u"duplicate"_s);
}

void TestDisplay::onlyOneIsUnpluggedWhileAsking()
{
    plugDell();
    plugTv();
    DisplaySettings display;
    QTRY_COMPARE(display.screens()->rowCount(), 2);
    display.arrange(u"only:HDMI-A-1"_s);
    QTRY_VERIFY(display.asking());
    m_server.unplug(hdmi1);
    QTRY_VERIFY(!display.asking());
    QCOMPARE(m_server.saved(), QString());
    // Settings leaves the rest to the shell.
    QTest::qWait(300);
    QCOMPARE(m_server.state(hdmi2), u"off"_s);
}

void TestDisplay::neverAllOff()
{
    plugDell();
    plugTv();
    DisplaySettings display;
    display.setProperty("caretaker", true);
    display.setProperty("patience", 100);
    QTRY_COMPARE(display.screens()->rowCount(), 2);
    // The only one in use is unplugged, and nothing else turns the other on.
    m_server.set(hdmi2, u"off"_s, 1);
    QTRY_COMPARE(display.arrangement(), u"only:HDMI-A-1"_s);
    m_server.unplug(hdmi1);
    QTRY_COMPARE(m_server.state(hdmi2), u"3840x2160@30000 at 0,0 scale 1 transform 0"_s);
    QCOMPARE(m_server.applied(), 1);
    // The person turned it off, and it is still there: that is how they want
    // it.
    m_server.set(hdmi2, u"off"_s, 1);
    QTest::qWait(250);
    QCOMPARE(m_server.state(hdmi2), u"off"_s);
    QCOMPARE(m_server.applied(), 1);
    // Something else turned the other one on, in time.
    plugDell();
    QTRY_COMPARE(display.arrangement(), u"only:HDMI-A-1"_s);
    m_server.unplug(hdmi1);
    QTest::qWait(30);
    m_server.set(hdmi2, u"off"_s, 0);
    QTest::qWait(250);
    QCOMPARE(m_server.applied(), 1);
    // No screen at all is not that.
    m_server.unplug(hdmi2);
    QTest::qWait(250);
    QCOMPARE(m_server.applied(), 1);
    // It is not what the person chose: not saved.
    QCOMPARE(m_server.saved(), QString());
}

void TestDisplay::aVirtualScreenIsNoneInUse()
{
    // labwc can be told (LABWC_FALLBACK_OUTPUT) to make one as soon as no
    // other is on, for whoever controls the computer from afar.
    const QString made = u"Virtual-1"_s;
    m_server.plug(made, QString(), {u"1920x1080@60000"_s});
    DisplaySettings display;
    display.setProperty("caretaker", true);
    display.setProperty("patience", 100);
    // On its own it is a screen like any other.
    QTRY_COMPARE(display.screens()->rowCount(), 1);
    QCOMPARE(display.mainScreen(), made);
    m_server.unplug(made);
    plugDell();
    plugTv();
    QTRY_COMPARE(display.screens()->rowCount(), 2);
    m_server.set(hdmi1, u"off"_s, 1);
    QTRY_COMPARE(display.arrangement(), u"only:HDMI-A-2"_s);
    // The only one in use is unplugged, and labwc makes its own.
    m_server.unplug(hdmi2);
    m_server.plug(made, QString(), {u"1920x1080@60000"_s});
    QTRY_COMPARE(m_server.state(hdmi1), u"1920x1080@60000 at 0,0 scale 1 transform 0"_s);
    // labwc's own is left to labwc, and is nothing to choose.
    QVERIFY(m_server.state(made) != u"off"_s);
    QCOMPARE(m_server.applied(), 1);
    QTRY_COMPARE(display.screens()->rowCount(), 1);
    QCOMPARE(display.mainScreen(), hdmi1);
    QVERIFY(display.property("arrangements").toList().isEmpty());
    QCOMPARE(m_server.mistakes(), QString());
}

void TestDisplay::theMainScreen()
{
    plugDell();
    plugTv();
    DisplaySettings settings;
    DisplaySettings shell;
    QTRY_COMPARE(settings.screens()->rowCount(), 2);
    QTRY_COMPARE(shell.screens()->rowCount(), 2);
    QCOMPARE(shell.mainScreen(), hdmi1);
    settings.setMainScreen(hdmi2);
    QCOMPARE(settings.mainScreen(), hdmi2);
    // The other program sees it, and moves nothing.
    QTRY_COMPARE(shell.mainScreen(), hdmi2);
    QCOMPARE(m_server.applied(), 0);
    QCOMPARE(settings.property("layout").toList()[1].toMap().value(u"main"_s).toBool(), true);
    // It comes back with the screen.
    m_server.unplug(hdmi2);
    QTRY_COMPARE(shell.mainScreen(), hdmi1);
    plugTv();
    QTRY_COMPARE(shell.mainScreen(), hdmi2);
    settings.setMainScreen(hdmi1);
    QTRY_COMPARE(shell.mainScreen(), hdmi1);
    // None of that name.
    settings.setMainScreen(u"DP-1"_s);
    QCOMPARE(settings.mainScreen(), hdmi1);
}

void TestDisplay::aScreenIsMoved()
{
    plugDell();
    plugTv();
    DisplaySettings display;
    QTRY_COMPARE(display.screens()->rowCount(), 2);
    display.place(hdmi2, -3500, 20);
    QTRY_COMPARE(m_server.state(hdmi1), u"1920x1080@60000 at 3840,0 scale 1 transform 0"_s);
    QCOMPARE(m_server.state(hdmi2), u"3840x2160@30000 at 0,0 scale 1 transform 0"_s);
    // Both are as readable as before: nothing to ask, and it is saved.
    QVERIFY(!display.asking());
    QTRY_VERIFY(m_server.saved().contains(u" position 3840,0 "_s));
    QTRY_VERIFY((display.placeBeside(hdmi2, u"below"_s), m_server.applied() == 2));
    QTRY_COMPARE(m_server.state(hdmi2), u"3840x2160@30000 at 0,1080 scale 1 transform 0"_s);
    // Where it is already, and nowhere.
    QTRY_VERIFY(m_server.saved().contains(u" position 0,1080 "_s));
    display.placeBeside(hdmi2, u"below"_s);
    display.placeBeside(hdmi2, u"behind"_s);
    display.place(u"DP-1"_s, 0, 0);
    QTest::qWait(50);
    QCOMPARE(m_server.applied(), 2);
}

void TestDisplay::backToTheExtendedDesktop()
{
    plugDell();
    plugTv();
    const auto arrange = [](DisplaySettings &display, const QString &arrangement) {
        QTRY_VERIFY((display.arrange(arrangement), display.asking()));
        display.keep();
        QTRY_COMPARE(display.arrangement(), arrangement);
    };
    {
        DisplaySettings display;
        QTRY_COMPARE(display.screens()->rowCount(), 2);
        display.placeBeside(hdmi2, u"left"_s);
        QTRY_VERIFY(m_server.saved().contains(u" position 3840,0 "_s));
        QTRY_COMPARE(display.property("layout").toList()[0].toMap().value(u"x"_s).toInt(), 3840);
        arrange(display, u"duplicate"_s);
        arrange(display, u"only:HDMI-A-1"_s);
    }
    // Settings opened again.
    DisplaySettings display;
    QTRY_COMPARE(display.arrangement(), u"only:HDMI-A-1"_s);
    arrange(display, u"extend"_s);
    QCOMPARE(m_server.state(hdmi1), u"1920x1080@60000 at 3840,0 scale 1 transform 0"_s);
    QCOMPARE(m_server.state(hdmi2), u"3840x2160@30000 at 0,0 scale 1 transform 0"_s);
}

void TestDisplay::kanshiTurnsTheOtherOn()
{
    const QString program = QStandardPaths::findExecutable(u"kanshi"_s);
    if (program.isEmpty())
        QSKIP("needs kanshi");
    plugDell();
    plugTv();
    {
        DisplaySettings display;
        QTRY_COMPARE(display.screens()->rowCount(), 2);
        display.arrange(u"only:HDMI-A-1"_s);
        QTRY_VERIFY(display.asking());
        display.keep();
        QTRY_COMPARE(m_server.saved().count(u"profile {"_s), 4);
    }
    QProcess kanshi;
    kanshi.setProcessChannelMode(QProcess::MergedChannels);
    kanshi.start(program, {u"--config"_s, MockScreens::savedPath()});
    const auto stop = qScopeGuard([&] {
        kanshi.terminate();
        if (!kanshi.waitForFinished(3000))
            kanshi.kill();
        kanshi.waitForFinished(1000);
    });
    QVERIFY(kanshi.waitForStarted());
    QTest::qWait(300);
    QCOMPARE(m_server.state(hdmi2), u"off"_s);
    // The only one in use is unplugged.
    m_server.unplug(hdmi1);
    QTRY_COMPARE(m_server.state(hdmi2), u"3840x2160@30000 at 0,0 scale 1 transform 0"_s);
    // Back again: what was chosen for the two.
    plugDell();
    QTRY_COMPARE(m_server.state(hdmi2), u"off"_s);
    QCOMPARE(m_server.state(hdmi1), u"1920x1080@60000 at 0,0 scale 1 transform 0"_s);
}

// kanshi puts the screens how they were kept when one is plugged in, but the
// compositor pushes one aside. The shell looks after that; Settings does not.
void TestDisplay::theSavedPlacesAfterPluggingIn()
{
    plugDell();
    plugTv();
    DisplaySettings display;
    display.setProperty("caretaker", true);
    QTRY_COMPARE(display.screens()->rowCount(), 2);
    display.arrange(u"duplicate"_s);
    QTRY_VERIFY(display.asking());
    display.keep();
    QTRY_VERIFY(!m_server.saved().isEmpty());
    m_server.unplug(hdmi2);
    QTRY_COMPARE(display.screens()->rowCount(), 1);
    const int before = m_server.applied();
    // Something else gives it the size it was kept with, as kanshi does, and
    // it stands beside the first.
    m_server.plug(hdmi2, u"Acme|TV|1"_s, {u"1920x1080@60000"_s, u"3840x2160@30000!"_s});
    QTRY_COMPARE(m_server.state(hdmi2), u"1920x1080@60000 at 0,0 scale 1 transform 0"_s);
    QCOMPARE(m_server.state(hdmi1), u"1920x1080@60000 at 0,0 scale 1 transform 0"_s);
    QCOMPARE(m_server.applied(), before + 1);
    QVERIFY(!display.asking());
    // Moved by another program later on: that is how the person wants it.
    m_server.set(hdmi2, u"x"_s, 1920);
    QTest::qWait(600);
    QCOMPARE(m_server.applied(), before + 1);
    QVERIFY(m_server.state(hdmi2).contains(u" at 1920,0 "_s));
}

void TestDisplay::kanshiDuplicatesAfterPluggingIn()
{
    const QString program = QStandardPaths::findExecutable(u"kanshi"_s);
    if (program.isEmpty())
        QSKIP("needs kanshi");
    plugDell();
    plugTv();
    {
        DisplaySettings display;
        QTRY_COMPARE(display.screens()->rowCount(), 2);
        display.arrange(u"duplicate"_s);
        QTRY_VERIFY(display.asking());
        display.keep();
        QTRY_VERIFY(!m_server.saved().isEmpty());
    }
    // The next login, with only the first plugged in.
    m_server.unplug(hdmi1);
    m_server.unplug(hdmi2);
    plugDell();
    QProcess kanshi;
    kanshi.setProcessChannelMode(QProcess::MergedChannels);
    kanshi.start(program, {u"--config"_s, MockScreens::savedPath()});
    const auto stop = qScopeGuard([&] {
        kanshi.terminate();
        if (!kanshi.waitForFinished(3000))
            kanshi.kill();
        kanshi.waitForFinished(1000);
    });
    QVERIFY(kanshi.waitForStarted());
    DisplaySettings shell;
    shell.setProperty("caretaker", true);
    QTRY_COMPARE(shell.screens()->rowCount(), 1);
    QTest::qWait(300);
    plugTv();
    QTRY_COMPARE(shell.arrangement(), u"duplicate"_s);
    QCOMPARE(m_server.state(hdmi1), u"1920x1080@60000 at 0,0 scale 1 transform 0"_s);
    QCOMPARE(m_server.state(hdmi2), u"1920x1080@60000 at 0,0 scale 1 transform 0"_s);
    // And it stays so: the two do not undo each other's work.
    const int applied = m_server.applied();
    QTest::qWait(800);
    QCOMPARE(m_server.applied(), applied);
}

QTEST_GUILESS_MAIN(TestDisplay)

#include "tst_display.moc"
