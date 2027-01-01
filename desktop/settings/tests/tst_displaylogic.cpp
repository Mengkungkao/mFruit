// DisplayLogic: what the Display page decides without a compositor. The
// screens are as labwc describes them.
#include "displaylogic.h"

#include <QRegularExpression>
#include <QTest>

using namespace Qt::StringLiterals;
using namespace DisplayLogic;

namespace {
// A Full HD screen on a Raspberry Pi 4's first HDMI port.
Screen dell()
{
    Screen screen;
    screen.name = u"HDMI-A-1"_s;
    screen.make = u"Dell Inc."_s;
    screen.model = u"DELL U2415"_s;
    screen.serial = u"7MT0186418CU"_s;
    screen.modes = {{1920, 1200, 59950, true}, {1920, 1080, 60000, false}, {1920, 1080, 59940, false},
                    {1920, 1080, 50000, false}, {1280, 720, 60000, false},   {1024, 768, 75029, false},
                    {1024, 768, 60004, false},  {800, 600, 60317, false},    {640, 480, 59940, false},
                    {720, 400, 70082, false}};
    screen.mode = screen.modes[1];
    return screen;
}

// The same on the other port, with nothing to know it by.
Screen unknown()
{
    Screen screen;
    screen.name = u"HDMI-A-2"_s;
    screen.modes = {{1280, 1024, 60020, true}};
    screen.mode = screen.modes[0];
    screen.x = 1920;
    return screen;
}

QStringList texts(const QList<Choice> &choices)
{
    QStringList list;
    for (const Choice &choice : choices)
        list << choice.text + (choice.detail.isEmpty() ? QString() : u" ("_s + choice.detail + u')')
                + (choice.current ? u" *"_s : QString());
    return list;
}

// A TV with a 4K picture, on the second port.
Screen tv()
{
    Screen screen;
    screen.name = u"HDMI-A-2"_s;
    screen.make = u"Acme"_s;
    screen.model = u"TV"_s;
    screen.serial = u"1"_s;
    screen.modes = {{3840, 2160, 30000, true}, {1920, 1080, 50000, false}, {1920, 1080, 60000, false},
                    {1280, 720, 60000, false}};
    screen.mode = screen.modes[0];
    screen.x = 1920;
    return screen;
}

Screen off(Screen screen)
{
    screen.enabled = false;
    return screen;
}

// The Whisplay HAT Plus: built in, and it says nothing of itself.
Screen panel(int transform = 0)
{
    Screen screen;
    screen.name = u"DSI-1"_s;
    screen.modes = {{480, 640, 70981, true}};
    screen.mode = screen.modes[0];
    screen.transform = transform;
    return screen;
}

// "1920x1080@60 at 0,0 x1", or "off", in the order of the screens.
QStringList places(const QList<Screen> &screens)
{
    QStringList list;
    for (const Screen &s : screens)
        list << (s.enabled ? u"%1x%2@%3 at %4,%5 x%6"_s.arg(s.mode.width).arg(s.mode.height).arg(s.mode.refresh / 1000)
                                 .arg(s.x).arg(s.y).arg(s.scale) + (s.transform ? u" turned %1"_s.arg(s.transform) : QString())
                           : u"off"_s);
    return list;
}

// The arrangements to choose from: "*" the one in use, "-" not possible.
QStringList offered(const QList<Screen> &screens)
{
    QStringList list;
    for (const Arrangement &a : arrangements(screens))
        list << a.value + u'|' + a.text + (a.current ? u" *"_s : QString()) + (a.possible ? QString() : u" -"_s);
    return list;
}

Screen with(Screen screen, double scale, int transform = 0)
{
    screen.scale = scale;
    screen.transform = transform;
    return screen;
}
} // namespace

class TestDisplayLogic : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void resolutions();
    void refreshRates();
    void scales_data();
    void scales();
    void rotations();
    void inWords();
    void changesTheResolution();
    void aSmallResolutionLowersTheScale();
    void changesTheRest();
    void notAChoice();
    void takesOfTheDesktop();
    void theOthersMoveAside();
    void asksWhenItMayNotBeReadable();
    void titles();
    void profile();
    void profileOfScreensThatSayNothing();
    void replacesOnlyItsOwnProfile();
    void theBuiltInPanelStaysTurned();
    void aPortThatSaysNothing();

    void waysToUseTwoScreens();
    void duplicateNeedsASizeInCommon();
    void duplicates_data();
    void duplicates();
    void duplicatesAScreenOnItsSide();
    void changesBothWhileDuplicating();
    void onlyOne();
    void virtualScreensStandIn();
    void extends();
    void extendsAsLastTime();
    void aScreenKeepsItsOwnSettings();
    void theFileRemembersEachScreenAlone();
    void theFileRemembersTheExtendedDesktop();
    void theirPlacesInTheFile();
    void movesAScreenBeside_data();
    void movesAScreenBeside();
    void movesAScreenWithTheKeys();
    void theMainScreen();
};

void TestDisplayLogic::resolutions()
{
    // Each once, the largest first; not the 720 × 400 of a text console.
    QCOMPARE(texts(choices(dell(), Setting::Resolution)),
             (QStringList{u"1920 × 1200 (Recommended)"_s, u"1920 × 1080 *"_s, u"1280 × 720"_s, u"1024 × 768"_s,
                          u"800 × 600"_s, u"640 × 480"_s}));
    QCOMPARE(choices(dell(), Setting::Resolution)[1].value, u"1920x1080"_s);
    // A small screen's only one is offered all the same.
    Screen small = unknown();
    small.modes = {{480, 320, 0, true}};
    small.mode = small.modes[0];
    QCOMPARE(texts(choices(small, Setting::Resolution)), QStringList{u"480 × 320 (Recommended) *"_s});
    // One set by hand, which the screen does not report.
    Screen custom = dell();
    custom.mode = {1600, 900, 0, false};
    QVERIFY(texts(choices(custom, Setting::Resolution)).contains(u"1600 × 900 *"_s));
}

void TestDisplayLogic::refreshRates()
{
    // Those of the resolution in use, the fastest first.
    QCOMPARE(texts(choices(dell(), Setting::Refresh)), (QStringList{u"60 Hz *"_s, u"59.94 Hz"_s, u"50 Hz"_s}));
    QCOMPARE(choices(dell(), Setting::Refresh)[1].value, u"59940"_s);
    // Two that read the same are one.
    Screen screen = dell();
    screen.modes << Mode{1920, 1080, 60001, false};
    QCOMPARE(choices(screen, Setting::Refresh).size(), 3);
    // It does not say.
    screen.modes = {{800, 480, 0, false}};
    screen.mode = screen.modes[0];
    QCOMPARE(texts(choices(screen, Setting::Refresh)), QStringList{u"Automatic *"_s});
}

void TestDisplayLogic::scales_data()
{
    QTest::addColumn<QSize>("resolution");
    QTest::addColumn<int>("transform");
    QTest::addColumn<QStringList>("offered");
    QTest::newRow("4K") << QSize(3840, 2160) << 0
                        << QStringList{u"100%"_s, u"125%"_s, u"150%"_s, u"175%"_s, u"200%"_s, u"250%"_s, u"300%"_s};
    QTest::newRow("Full HD") << QSize(1920, 1080) << 0
                             << QStringList{u"100%"_s, u"125%"_s, u"150%"_s, u"175%"_s, u"200%"_s};
    QTest::newRow("Full HD upright") << QSize(1920, 1080) << 1
                                     << QStringList{u"100%"_s, u"125%"_s, u"150%"_s, u"175%"_s, u"200%"_s};
    QTest::newRow("XGA") << QSize(1024, 768) << 0 << QStringList{u"100%"_s, u"125%"_s};
    QTest::newRow("Touch Display") << QSize(800, 480) << 0 << QStringList{u"100%"_s};
    QTest::newRow("too small for any") << QSize(480, 320) << 0 << QStringList{u"100%"_s};
}

void TestDisplayLogic::scales()
{
    QFETCH(QSize, resolution);
    QFETCH(int, transform);
    QFETCH(QStringList, offered);
    Screen screen = unknown();
    screen.modes = {{resolution.width(), resolution.height(), 60000, true}};
    screen.mode = screen.modes[0];
    screen.transform = transform;
    offered[0] += u" *"_s;
    QCOMPARE(texts(choices(screen, Setting::Scale)), offered);
    // One set elsewhere is there too, in its place.
    screen.scale = 1.1;
    offered[0] = u"100%"_s;
    offered.insert(1, u"110% *"_s);
    QCOMPARE(texts(choices(screen, Setting::Scale)), offered);
}

void TestDisplayLogic::rotations()
{
    QCOMPARE(texts(choices(dell(), Setting::Rotation)),
             (QStringList{u"Standard *"_s, u"90°"_s, u"180°"_s, u"270°"_s}));
    QCOMPARE(texts(choices(with(dell(), 1, 3), Setting::Rotation)),
             (QStringList{u"Standard"_s, u"90°"_s, u"180°"_s, u"270° *"_s}));
    // Flipped, by hand: none of them.
    QCOMPARE(texts(choices(with(dell(), 1, 4), Setting::Rotation)),
             (QStringList{u"Standard"_s, u"90°"_s, u"180°"_s, u"270°"_s}));
}

void TestDisplayLogic::inWords()
{
    QCOMPARE(text(dell(), Setting::Resolution), u"1920 × 1080"_s);
    QCOMPARE(text(dell(), Setting::Refresh), u"60 Hz"_s);
    QCOMPARE(text(with(dell(), 1.25), Setting::Scale), u"125%"_s);
    QCOMPARE(text(dell(), Setting::Rotation), u"Standard"_s);
    QCOMPARE(text(with(dell(), 1, 2), Setting::Rotation), u"180°"_s);
    QCOMPARE(text(with(dell(), 1, 5), Setting::Rotation), u"Flipped"_s);
}

void TestDisplayLogic::changesTheResolution()
{
    // It keeps the refresh rate, or takes the closest.
    QCOMPARE(change(dell(), Setting::Resolution, u"1280x720"_s).mode, (Mode{1280, 720, 60000, false}));
    QCOMPARE(change(dell(), Setting::Resolution, u"1024x768"_s).mode, (Mode{1024, 768, 60004, false}));
    Screen fast = dell();
    fast.mode = {1920, 1080, 75000, false};
    QCOMPARE(change(fast, Setting::Resolution, u"1024x768"_s).mode, (Mode{1024, 768, 75029, false}));
    // The one it has already: nothing changes, the refresh rate neither.
    Screen slow = dell();
    slow.mode = slow.modes[3];
    QCOMPARE(change(slow, Setting::Resolution, u"1920x1080"_s), slow);
}

void TestDisplayLogic::aSmallResolutionLowersTheScale()
{
    QCOMPARE(change(with(dell(), 2), Setting::Resolution, u"1280x720"_s).scale, 1.5);
    QCOMPARE(change(with(dell(), 2), Setting::Resolution, u"1024x768"_s).scale, 1.25);
    QCOMPARE(change(with(dell(), 2), Setting::Resolution, u"640x480"_s).scale, 1.0);
    // Larger again: the scale stays.
    QCOMPARE(change(with(dell(), 1.25), Setting::Resolution, u"1920x1200"_s).scale, 1.25);
}

void TestDisplayLogic::changesTheRest()
{
    QCOMPARE(change(dell(), Setting::Refresh, u"50000"_s).mode, (Mode{1920, 1080, 50000, false}));
    QCOMPARE(change(dell(), Setting::Scale, u"1.5"_s).scale, 1.5);
    QCOMPARE(change(dell(), Setting::Rotation, u"1"_s).transform, 1);
}

void TestDisplayLogic::notAChoice()
{
    QCOMPARE(change(dell(), Setting::Resolution, u"7680x4320"_s), dell());
    QCOMPARE(change(dell(), Setting::Refresh, u"144000"_s), dell());
    QCOMPARE(change(dell(), Setting::Scale, u"9"_s), dell());
    QCOMPARE(change(dell(), Setting::Scale, u"0"_s), dell());
    QCOMPARE(change(dell(), Setting::Rotation, u"5"_s), dell());
    QCOMPARE(change(dell(), Setting::Rotation, QString()), dell());
}

void TestDisplayLogic::takesOfTheDesktop()
{
    QCOMPARE(size(dell()), QSize(1920, 1080));
    QCOMPARE(size(with(dell(), 1.5)), QSize(1280, 720));
    QCOMPARE(size(with(dell(), 1, 1)), QSize(1080, 1920));
    QCOMPARE(size(with(dell(), 1, 2)), QSize(1920, 1080));
    // As wlroots rounds it: down.
    QCOMPARE(size(with(dell(), 1.75, 3)), QSize(617, 1097));
}

void TestDisplayLogic::theOthersMoveAside()
{
    Screen left = dell();
    Screen right = unknown();
    Screen below = unknown();
    below.name = u"DSI-1"_s;
    below.x = 0;
    below.y = 1080;
    const QList<Screen> changed = arrange({left, right, below}, with(left, 1.5));
    QCOMPARE(changed.size(), 3);
    QCOMPARE(changed[0], with(left, 1.5));
    QCOMPARE(QPoint(changed[1].x, changed[1].y), QPoint(1280, 0));
    QCOMPARE(QPoint(changed[2].x, changed[2].y), QPoint(0, 720));
    // The one on the right changes: the left one stays.
    const QList<Screen> other = arrange({left, right}, with(right, 1.25));
    QCOMPARE(other[0], left);
    QCOMPARE(other[1].x, 1920);
}

void TestDisplayLogic::asksWhenItMayNotBeReadable()
{
    QVERIFY(needsAnswer(dell(), change(dell(), Setting::Resolution, u"1280x720"_s)));
    QVERIFY(needsAnswer(dell(), change(dell(), Setting::Refresh, u"50000"_s)));
    QVERIFY(needsAnswer(dell(), change(dell(), Setting::Rotation, u"2"_s)));
    QVERIFY(!needsAnswer(dell(), change(dell(), Setting::Scale, u"2"_s)));
}

void TestDisplayLogic::titles()
{
    QCOMPARE(title(dell(), {dell()}), u"DELL U2415"_s);
    QCOMPARE(title(unknown(), {dell(), unknown()}), u"HDMI 2"_s);
    // wlroots' word for a screen that has no name but a number.
    Screen number = unknown();
    number.make = u"Newhaven"_s;
    number.model = u"0x1A2B"_s;
    QCOMPARE(title(number, {number}), u"HDMI 2"_s);
    Screen panel = unknown();
    panel.name = u"DSI-1"_s;
    QCOMPARE(title(panel, {panel}), u"DSI 1"_s);
    // Two of the same.
    Screen second = dell();
    second.name = u"HDMI-A-2"_s;
    second.serial = u"other"_s;
    QCOMPARE(title(second, {dell(), second}), u"DELL U2415 (HDMI 2)"_s);
}

void TestDisplayLogic::profile()
{
    Screen off = unknown();
    off.enabled = false;
    Screen screen = with(dell(), 1.25, 1);
    screen.x = 100;
    const QString file = withProfile(QString(), {screen, off});
    QVERIFY(file.startsWith(u'#'));
    QVERIFY(file.contains(u"\nprofile {\n"
                          "\toutput \"Dell Inc. DELL U2415 7MT0186418CU\" enable mode 1920x1080@60.000Hz "
                          "position 100,0 scale 1.25 transform 90\n"
                          "\toutput \"HDMI-A-2\" disable\n"
                          "}\n"_s));
    // The rate it does not say is left out.
    Screen plain = unknown();
    plain.mode.refresh = 0;
    QVERIFY(withProfile(QString(), {plain}).contains(u"mode 1280x1024 position 1920,0 scale 1 transform normal\n"_s));
}

void TestDisplayLogic::profileOfScreensThatSayNothing()
{
    const auto line = [](const QList<Screen> &screens) { return withProfile(QString(), screens); };
    // kanshi's word for what is not said.
    Screen screen = dell();
    screen.serial = QString();
    QVERIFY(line({screen}).contains(u"output \"Dell Inc. DELL U2415 Unknown\" "_s));
    // Two that say the same: by their plugs.
    Screen second = screen;
    second.name = u"HDMI-A-2"_s;
    QVERIFY(line({screen, second}).contains(u"output \"HDMI-A-1\" "_s));
    QVERIFY(line({screen, second}).contains(u"output \"HDMI-A-2\" "_s));
    // A quote in the name, and both kinds: kanshi knows no escapes.
    screen.model = u"24\" Wide"_s;
    QVERIFY(line({screen}).contains(u"output 'Dell Inc. 24\" Wide Unknown' "_s));
    screen.model = u"24\" 'Wide'"_s;
    QVERIFY(line({screen}).contains(u"output \"HDMI-A-1\" "_s));
    screen.model = u"two\nlines"_s;
    QVERIFY(line({screen}).contains(u"output \"HDMI-A-1\" "_s));
}

void TestDisplayLogic::replacesOnlyItsOwnProfile()
{
    const QString one = withProfile(QString(), {dell()});
    const QString both = withProfile(one, {dell(), unknown()});
    // The two together, and each alone.
    QCOMPARE(both.count(u"profile {"_s), 3);
    // Again for the first set: in place of what it had, the others stay.
    const QString again = withProfile(both, {with(dell(), 2)});
    QCOMPARE(again.count(u"profile {"_s), 3);
    QCOMPARE(again.count(u" scale 2 "_s), 1);
    QCOMPARE(again.count(u"DELL U2415"_s), 2);
    QCOMPARE(again.count(u"HDMI-A-2"_s), 2);
    // The order of the screens does not matter.
    const QString turned = withProfile(again, {with(unknown(), 1.25), dell()});
    QCOMPARE(turned.count(u"profile {"_s), 3);
    QVERIFY(turned.contains(u" scale 1.25 "_s));
    // What someone wrote in by hand stays.
    const QString byHand = u"# mine\nprofile desk {\n\toutput \"DP-1\" scale 3\n}\n"_s;
    const QString kept = withProfile(byHand, {dell()});
    QVERIFY(kept.contains(byHand.trimmed()));
    QCOMPARE(kept.count(u"\nprofile "_s), 2);
    // The same twice changes nothing.
    QCOMPARE(withProfile(turned, {with(unknown(), 1.25), dell()}), turned);
}

void TestDisplayLogic::theBuiltInPanelStaysTurned()
{
    // Turned beside one monitor, while another set of screens is remembered.
    Screen right = dell();
    right.x = 480;
    QString file = withProfile({}, {panel(), right});
    Screen other = tv();
    other.x = 480;
    file = withProfile(file, {panel(), other});
    QCOMPARE(file.count(u"output \"DSI-1\""_s), 5);
    Screen moved = other;
    moved.x = 640;
    file = withProfile(file, {panel(3), moved}, {panel(), other});
    // Everywhere, and the other monitor still touches it.
    QCOMPARE(file.count(QRegularExpression(u"output \"DSI-1\".* transform 270\n"_s)), 5);
    QVERIFY(file.contains(QRegularExpression(u"DELL U2415 7MT0186418CU\" enable mode 1920x1080@60.000Hz position 640,0 "_s)));
    // With screens that have no profile, last, as kanshi takes the first.
    const QString any = u"profile {\n\toutput \"DSI-1\" enable transform 270\n\toutput \"*\" enable\n}\n"
                        "profile {\n\toutput \"DSI-1\" enable transform 270\n\toutput \"*\" enable\n"
                        "\toutput \"*\" enable\n}\n"_s;
    QVERIFY2(file.endsWith(any), qPrintable(file));
    QCOMPARE(file.count(u"\"*\""_s), 3);
    // The same twice changes nothing.
    QCOMPARE(withProfile(file, {panel(3), moved}, {panel(3), moved}), file);
    // Off, it keeps what it had; and a monitor alone has nothing to do with it.
    Screen alone = other;
    alone.x = 0;
    QVERIFY(withProfile(file, {off(panel(3)), alone}, {panel(3), moved}).contains(any));
    QVERIFY(withProfile(file, {alone}).contains(any));
    QVERIFY(!withProfile({}, {alone}).contains(u'*'));
}

void TestDisplayLogic::aPortThatSaysNothing()
{
    QVERIFY(isSilentPort(unknown()));
    Screen port = unknown();
    port.make = port.model = u"Unknown"_s;
    QVERIFY(isSilentPort(port));
    QVERIFY(!isSilentPort(dell()));
    QVERIFY(!isSilentPort(panel()));
    QVERIFY(isBuiltIn(panel()) && !isBuiltIn(dell()));
    // Beside the panel it makes no set of its own.
    const QString file = withProfile({}, {panel(1), port}, {panel(), port});
    QVERIFY2(!file.contains(u"HDMI"_s), qPrintable(file));
    QVERIFY(file.contains(u"position 0,0 scale 1 transform 90\n}"_s));
    // Without the panel it is the screen there is.
    QVERIFY(withProfile({}, {unknown()}).contains(u"HDMI-A-2"_s));
}

// Several screens --------------------------------------------------------------

void TestDisplayLogic::waysToUseTwoScreens()
{
    // One screen: nothing to choose.
    QCOMPARE(offered({dell()}), QStringList());
    QCOMPARE(together({dell()}), QString());
    const QStringList all{u"extend|Extend"_s, u"duplicate|Duplicate"_s, u"only:HDMI-A-1|DELL U2415 Only"_s,
                          u"only:HDMI-A-2|TV Only"_s};
    const auto marked = [&](qsizetype current) {
        QStringList list = all;
        list[current] += u" *"_s;
        return list;
    };
    QCOMPARE(offered({dell(), tv()}), marked(0));
    QCOMPARE(offered({dell(), off(tv())}), marked(2));
    QCOMPARE(offered({off(dell()), tv()}), marked(3));
    Screen second = tv();
    second.mode = second.modes[2];
    second.x = 0;
    QCOMPARE(offered({dell(), second}), marked(1));
    // The same place in more pixels.
    second.mode = second.modes[0];
    second.scale = 2;
    QCOMPARE(offered({dell(), second}), marked(1));
    // One over a part of the other, by hand: none of them.
    second.scale = 1;
    QCOMPARE(offered({dell(), second}), all);
}

void TestDisplayLogic::duplicateNeedsASizeInCommon()
{
    // 1280 × 1024 and wide sizes: nothing would fit both.
    QCOMPARE(offered({dell(), unknown()})[1], u"duplicate|Duplicate -"_s);
    QCOMPARE(arrangements({dell(), unknown()})[1].detail, u"These screens have no size in common."_s);
    QCOMPARE(arrangements({dell(), tv()})[1].detail, QString());
    // Nor is one that is too small for the desktop enough.
    Screen small = unknown();
    small.modes << Mode{640, 480, 59940, false};
    QCOMPARE(offered({dell(), small})[1], u"duplicate|Duplicate -"_s);
    // Asked for all the same: they stay as they are.
    QCOMPARE(arranged({dell(), small}, u"duplicate"_s, u"HDMI-A-1"_s, {}), (QList<Screen>{dell(), small}));
    QCOMPARE(arranged({dell(), tv()}, u"nonsense"_s, u"HDMI-A-1"_s, {}), (QList<Screen>{dell(), tv()}));
    QCOMPARE(arranged({dell(), tv()}, u"only:DP-1"_s, u"HDMI-A-1"_s, {}), (QList<Screen>{dell(), tv()}));
}

void TestDisplayLogic::duplicates_data()
{
    QTest::addColumn<QList<Screen>>("screens");
    QTest::addColumn<QStringList>("wanted");
    // The largest that both have; the rate each had, or the closest to 60 Hz.
    QTest::newRow("a monitor and a TV") << QList<Screen>{dell(), tv()}
                                        << QStringList{u"1920x1080@60 at 0,0 x1"_s, u"1920x1080@60 at 0,0 x1"_s};
    // The size that one of them is made for wins over a larger one: 1920 ×
    // 1200 would be squeezed on this TV.
    Screen wide = tv();
    wide.modes = {{1920, 1080, 60000, true}, {1920, 1200, 60000, false}};
    wide.mode = wide.modes[0];
    Screen monitor = dell();
    monitor.modes[0].preferred = false;
    monitor.mode = monitor.modes[4];
    QTest::newRow("made for it") << QList<Screen>{monitor, wide}
                                 << QStringList{u"1920x1080@60 at 0,0 x1"_s, u"1920x1080@60 at 0,0 x1"_s};
    // The main screen's scale, on both.
    QTest::newRow("scaled") << QList<Screen>{with(dell(), 1.25), with(tv(), 2)}
                            << QStringList{u"1920x1080@60 at 0,0 x1.25"_s, u"1920x1080@60 at 0,0 x1.25"_s};
    // One that is off comes on.
    QTest::newRow("from one") << QList<Screen>{dell(), off(tv())}
                              << QStringList{u"1920x1080@60 at 0,0 x1"_s, u"1920x1080@60 at 0,0 x1"_s};
}

void TestDisplayLogic::duplicates()
{
    QFETCH(QList<Screen>, screens);
    QFETCH(QStringList, wanted);
    const QList<Screen> both = arranged(screens, u"duplicate"_s, u"HDMI-A-1"_s, {});
    QCOMPARE(places(both), wanted);
    QCOMPARE(together(both), u"duplicate"_s);
    QCOMPARE(size(both[0]), size(both[1]));
}

void TestDisplayLogic::duplicatesAScreenOnItsSide()
{
    // Upside down is as large: each stays as it hangs.
    QCOMPARE(places(arranged({with(dell(), 1, 2), tv()}, u"duplicate"_s, u"HDMI-A-1"_s, {})),
             (QStringList{u"1920x1080@60 at 0,0 x1 turned 2"_s, u"1920x1080@60 at 0,0 x1"_s}));
    // On its side it is not: the picture would not fit the other.
    QCOMPARE(places(arranged({with(dell(), 1, 1), tv()}, u"duplicate"_s, u"HDMI-A-1"_s, {})),
             (QStringList{u"1920x1080@60 at 0,0 x1"_s, u"1920x1080@60 at 0,0 x1"_s}));
}

void TestDisplayLogic::changesBothWhileDuplicating()
{
    const QList<Screen> both = arranged({dell(), tv()}, u"duplicate"_s, u"HDMI-A-1"_s, {});
    // Only the sizes they share, and turned over but not on its side.
    QCOMPARE(texts(choices(both, both[1], Setting::Resolution)), (QStringList{u"1920 × 1080 *"_s, u"1280 × 720"_s}));
    QCOMPARE(texts(choices(both, both[1], Setting::Rotation)), (QStringList{u"Standard *"_s, u"180°"_s}));
    QCOMPARE(choices(both, both[1], Setting::Scale), choices(both[1], Setting::Scale));
    QCOMPARE(choices(both, both[0], Setting::Refresh), choices(both[0], Setting::Refresh));
    // The size and the scale go for both, the rest for one.
    QCOMPARE(places(change(both, u"HDMI-A-2"_s, Setting::Resolution, u"1280x720"_s)),
             (QStringList{u"1280x720@60 at 0,0 x1"_s, u"1280x720@60 at 0,0 x1"_s}));
    QCOMPARE(places(change(both, u"HDMI-A-1"_s, Setting::Scale, u"1.5"_s)),
             (QStringList{u"1920x1080@60 at 0,0 x1.5"_s, u"1920x1080@60 at 0,0 x1.5"_s}));
    QCOMPARE(places(change(both, u"HDMI-A-2"_s, Setting::Refresh, u"50000"_s)),
             (QStringList{u"1920x1080@60 at 0,0 x1"_s, u"1920x1080@50 at 0,0 x1"_s}));
    QCOMPARE(places(change(both, u"HDMI-A-2"_s, Setting::Rotation, u"2"_s)),
             (QStringList{u"1920x1080@60 at 0,0 x1"_s, u"1920x1080@60 at 0,0 x1 turned 2"_s}));
    // Not one of them: nothing changes.
    QCOMPARE(change(both, u"HDMI-A-2"_s, Setting::Resolution, u"3840x2160"_s), both);
    QCOMPARE(change(both, u"HDMI-A-2"_s, Setting::Rotation, u"1"_s), both);
    QCOMPARE(change(both, u"DP-1"_s, Setting::Scale, u"1.5"_s), both);
    // Side by side each is its own, and the other makes room.
    const QList<Screen> side{dell(), tv()};
    QCOMPARE(choices(side, side[1], Setting::Resolution), choices(side[1], Setting::Resolution));
    QCOMPARE(places(change(side, u"HDMI-A-1"_s, Setting::Scale, u"1.5"_s)),
             (QStringList{u"1920x1080@60 at 0,0 x1.5"_s, u"3840x2160@30 at 1280,0 x1"_s}));
}

void TestDisplayLogic::onlyOne()
{
    QCOMPARE(places(arranged({dell(), tv()}, u"only:HDMI-A-1"_s, u"HDMI-A-1"_s, {})),
             (QStringList{u"1920x1080@60 at 0,0 x1"_s, u"off"_s}));
    // The one that is left goes to the corner, whichever is the main one.
    QCOMPARE(places(arranged({dell(), with(tv(), 2)}, u"only:HDMI-A-2"_s, u"HDMI-A-1"_s, {})),
             (QStringList{u"off"_s, u"3840x2160@30 at 0,0 x2"_s}));
    // One that has been off since before this program: as it was made.
    Screen fresh = off(tv());
    fresh.mode = {};
    fresh.x = 0;
    QCOMPARE(places(arranged({dell(), fresh}, u"only:HDMI-A-2"_s, u"HDMI-A-1"_s, {})),
             (QStringList{u"off"_s, u"3840x2160@30 at 0,0 x1"_s}));
}

void TestDisplayLogic::virtualScreensStandIn()
{
    Screen made = unknown();
    made.name = u"Virtual-1"_s;
    made.isVirtual = true;
    Screen another = made;
    another.name = u"Virtual-2"_s;
    // Among real ones they do not count, not even while those are off.
    QCOMPARE(thatCount({dell(), made}), QList<Screen>{dell()});
    QCOMPARE(thatCount({off(dell()), tv(), made}), (QList<Screen>{off(dell()), tv()}));
    QCOMPARE(thatCount({off(dell()), made}), QList<Screen>{off(dell())});
    // With no other they are the screens there are.
    QCOMPARE(thatCount({made, another}), (QList<Screen>{made, another}));
    QCOMPARE(thatCount({}), QList<Screen>{});
}

void TestDisplayLogic::extends()
{
    // Side by side, the main one first.
    const QList<Screen> one = arranged({dell(), tv()}, u"only:HDMI-A-1"_s, u"HDMI-A-1"_s, {});
    QCOMPARE(places(arranged(one, u"extend"_s, u"HDMI-A-1"_s, {})),
             (QStringList{u"1920x1080@60 at 0,0 x1"_s, u"3840x2160@30 at 1920,0 x1"_s}));
    QCOMPARE(places(arranged({dell(), off(with(tv(), 2))}, u"extend"_s, u"HDMI-A-2"_s, {})),
             (QStringList{u"1920x1080@60 at 1920,0 x1"_s, u"3840x2160@30 at 0,0 x2"_s}));
    // Extended already: nothing moves.
    Screen above = tv();
    above.x = 0;
    above.y = 1080;
    QCOMPARE(arranged({dell(), above}, u"extend"_s, u"HDMI-A-1"_s, {}), (QList<Screen>{dell(), above}));
}

void TestDisplayLogic::extendsAsLastTime()
{
    // The TV on the left; then the same on both; then side by side again.
    Screen left = tv();
    left.x = 0;
    left.scale = 2;
    Screen right = dell();
    right.x = 1920;
    const QList<Screen> before{right, left};
    QString file = withProfile({}, before);
    const QList<Screen> both = arranged(before, u"duplicate"_s, u"HDMI-A-1"_s, file);
    QCOMPARE(together(both), u"duplicate"_s);
    file = withProfile(file, both, before);
    QCOMPARE(places(arranged(both, u"extend"_s, u"HDMI-A-1"_s, file)), places(before));
    // Changed meanwhile, alone: it takes that along, and they still touch.
    const QList<Screen> one = arranged(both, u"only:HDMI-A-2"_s, u"HDMI-A-1"_s, file);
    QCOMPARE(places(one), (QStringList{u"off"_s, u"3840x2160@30 at 0,0 x2"_s}));
    QList<Screen> larger = one;
    larger[1].scale = 3;
    file = withProfile(file, larger, one);
    QCOMPARE(places(arranged(larger, u"extend"_s, u"HDMI-A-1"_s, file)),
             (QStringList{u"1920x1080@60 at 1280,0 x1"_s, u"3840x2160@30 at 0,0 x3"_s}));
}

void TestDisplayLogic::aScreenKeepsItsOwnSettings()
{
    // Duplicating lowers the TV's resolution. Alone again it has its own,
    // in this program or in one that starts later and only has the file.
    QList<Screen> before{with(dell(), 1.25), with(tv(), 2)};
    before[1].x = 1536;
    const QList<Screen> both = arranged(before, u"duplicate"_s, u"HDMI-A-1"_s, {});
    const QString file = withProfile({}, both, before);
    QCOMPARE(places(arranged(both, u"only:HDMI-A-2"_s, u"HDMI-A-1"_s, file)),
             (QStringList{u"off"_s, u"3840x2160@30 at 0,0 x2"_s}));
    const QList<Screen> one = arranged(both, u"only:HDMI-A-1"_s, u"HDMI-A-1"_s, file);
    QList<Screen> later = one;
    later[1].mode = {};
    later[1].scale = 1;
    later[1].x = 0;
    QCOMPARE(places(arranged(later, u"extend"_s, u"HDMI-A-1"_s, withProfile(file, one, both))),
             (QStringList{u"1920x1080@60 at 0,0 x1.25"_s, u"3840x2160@30 at 1536,0 x2"_s}));
    // A resolution it no longer has: the one it is made for.
    later[1].modes.removeFirst();
    later[1].modes[0].preferred = true;
    QCOMPARE(places(arranged(later, u"only:HDMI-A-2"_s, u"HDMI-A-1"_s, file)),
             (QStringList{u"off"_s, u"1920x1080@50 at 0,0 x2"_s}));
}

void TestDisplayLogic::theFileRemembersEachScreenAlone()
{
    // With only one of two in use, unplugging it has to turn the other on:
    // kanshi does that with the other's own profile.
    const QList<Screen> before{dell(), with(tv(), 2)};
    const QList<Screen> one = arranged(before, u"only:HDMI-A-1"_s, u"HDMI-A-1"_s, {});
    const QString file = withProfile({}, one, before);
    QVERIFY2(file.contains(u"\nprofile {\n\toutput \"Dell Inc. DELL U2415 7MT0186418CU\" enable mode "
                           "1920x1080@60.000Hz position 0,0 scale 1 transform normal\n\toutput \"Acme TV 1\" "
                           "disable\n}\n"_s), qPrintable(file));
    QVERIFY2(file.contains(u"\nprofile {\n\toutput \"Acme TV 1\" enable mode 3840x2160@30.000Hz position 0,0 "
                           "scale 2 transform normal\n}\n"_s), qPrintable(file));
    // The choice is above what is only remembered: kanshi takes the first.
    QVERIFY(file.indexOf(u"disable"_s) < file.lastIndexOf(u"profile {"_s));
    // One that nothing is known of: on, as the compositor would have it.
    Screen strange = off(unknown());
    strange.mode = {};
    strange.modes = {};
    QVERIFY(withProfile({}, {dell(), strange}).contains(u"\toutput \"HDMI-A-2\" enable position 0,0 scale 1 "_s));
}

void TestDisplayLogic::theFileRemembersTheExtendedDesktop()
{
    const QList<Screen> side{dell(), tv()};
    QString file = withProfile({}, side);
    const auto profiles = [&] { return file.count(u"profile {"_s); };
    QCOMPARE(profiles(), 3);
    const QList<Screen> both = arranged(side, u"duplicate"_s, u"HDMI-A-1"_s, file);
    file = withProfile(file, both, side);
    // In use, the extended one, and each alone.
    QCOMPARE(profiles(), 4);
    const QList<Screen> one = arranged(both, u"only:HDMI-A-2"_s, u"HDMI-A-1"_s, file);
    file = withProfile(file, one, both);
    QCOMPARE(profiles(), 4);
    QCOMPARE(file.count(u"disable"_s), 1);
    // Extended again: one is enough.
    file = withProfile(file, arranged(one, u"extend"_s, u"HDMI-A-1"_s, file), one);
    QCOMPARE(profiles(), 3);
    QCOMPARE(file.count(u"disable"_s), 0);
    // However often it is changed, it does not grow.
    const QString last = file;
    for (int i = 0; i < 5; ++i) {
        file = withProfile(file, both, side);
        file = withProfile(file, side, both);
    }
    QCOMPARE(file, last);
}

void TestDisplayLogic::theirPlacesInTheFile()
{
    const QList<Screen> side{dell(), tv()};
    const QList<Screen> both = arranged(side, u"duplicate"_s, u"HDMI-A-1"_s, {});
    const QString file = withProfile({}, both, side);
    // One was moved aside, and the rest is as it was kept.
    QList<Screen> aside = both;
    aside[0].x = 1920;
    // As the compositor counts it.
    aside[0].scale = 1.00390625;
    const auto places = savedPlaces(aside, file);
    QVERIFY(places);
    QCOMPARE(places->at(0).x, 0);
    QCOMPARE(places->at(0).scale, 1.00390625);
    QCOMPARE(places->at(1), both[1]);
    QVERIFY(savedPlaces(both, file) == both);
    // Something else differs: not for us to say.
    QVERIFY(!savedPlaces(side, file));
    aside[1].enabled = false;
    QVERIFY(!savedPlaces(aside, file));
    // Nothing is kept for these.
    QVERIFY(!savedPlaces(side, {}));
    QVERIFY(!savedPlaces({}, file));
}

void TestDisplayLogic::movesAScreenBeside_data()
{
    // The TV, 1920 × 1080 of the desktop, let go of at a place; the monitor
    // stands at 0,0 with the same size, or a smaller one.
    QTest::addColumn<QPoint>("to");
    QTest::addColumn<double>("scale");
    QTest::addColumn<QStringList>("wanted");
    const auto at = [](const char *monitor, const char *other) {
        return QStringList{QString::fromLatin1(monitor), QString::fromLatin1(other)};
    };
    QTest::newRow("right") << QPoint(2100, 30) << 1.0 << at("0,0", "1920,0");
    // Left of the corner: everything moves over, as nothing is left of 0.
    QTest::newRow("left") << QPoint(-1700, -20) << 1.0 << at("1920,0", "0,0");
    QTest::newRow("above") << QPoint(40, -900) << 1.0 << at("0,1080", "0,0");
    QTest::newRow("below") << QPoint(-30, 1000) << 1.0 << at("0,0", "0,1080");
    // Along the side, where it is let go of.
    QTest::newRow("lower") << QPoint(1900, 400) << 1.0 << at("0,0", "1920,400");
    // Far away: it touches again, by a part of its side.
    QTest::newRow("far") << QPoint(9000, 9000) << 1.0 << at("0,0", "1920,810");
    // On top of the other: to the side that is closest.
    QTest::newRow("on top") << QPoint(300, 100) << 1.0 << at("0,0", "300,1080");
    // Bottom to bottom, and middle to middle, beside a smaller one.
    QTest::newRow("bottoms") << QPoint(1290, -350) << 1.5 << at("0,360", "1280,0");
    QTest::newRow("middles") << QPoint(1290, -190) << 1.5 << at("0,180", "1280,0");
}

void TestDisplayLogic::movesAScreenBeside()
{
    QFETCH(QPoint, to);
    QFETCH(double, scale);
    QFETCH(QStringList, wanted);
    const QList<Screen> moved = placed({with(dell(), scale), with(tv(), 2)}, u"HDMI-A-2"_s, to);
    QStringList at;
    for (const Screen &screen : moved)
        at << u"%1,%2"_s.arg(screen.x).arg(screen.y);
    QCOMPARE(at, wanted);
    QCOMPARE(together(moved), u"extend"_s);
}

void TestDisplayLogic::movesAScreenWithTheKeys()
{
    const QList<Screen> side{with(dell(), 1.5), with(tv(), 2)};
    const auto at = [&](Side to) {
        const QList<Screen> moved = beside(side, u"HDMI-A-2"_s, to);
        return u"%1,%2 %3,%4"_s.arg(moved[0].x).arg(moved[0].y).arg(moved[1].x).arg(moved[1].y);
    };
    QCOMPARE(at(Side::Right), u"0,0 1280,0"_s);
    QCOMPARE(at(Side::Left), u"1920,0 0,0"_s);
    QCOMPARE(at(Side::Above), u"0,1080 0,0"_s);
    QCOMPARE(at(Side::Below), u"0,0 0,720"_s);
    // Nothing to stand beside, and none of that name.
    QCOMPARE(beside({dell()}, u"HDMI-A-1"_s, Side::Left), QList<Screen>{dell()});
    QCOMPARE(beside(side, u"DP-1"_s, Side::Left), side);
}

void TestDisplayLogic::theMainScreen()
{
    // None chosen: the first plug.
    QCOMPARE(mainScreen({dell(), tv()}, {}), u"HDMI-A-1"_s);
    QCOMPARE(mainScreen({off(dell()), tv()}, {}), u"HDMI-A-2"_s);
    QCOMPARE(mainScreen({off(dell())}, {}), QString());
    // By what the screen says of itself, so that it is found on either plug.
    const QString chosen = mainText({dell(), tv()}, u"HDMI-A-2"_s);
    QCOMPARE(chosen, u"Acme TV 1\n"_s);
    QCOMPARE(mainScreen({dell(), tv()}, chosen), u"HDMI-A-2"_s);
    Screen swapped = tv();
    swapped.name = u"HDMI-A-1"_s;
    Screen other = dell();
    other.name = u"HDMI-A-2"_s;
    QCOMPARE(mainScreen({swapped, other}, chosen), u"HDMI-A-1"_s);
    // It is off, or not there: the first that is on.
    QCOMPARE(mainScreen({dell(), off(tv())}, chosen), u"HDMI-A-1"_s);
    QCOMPARE(mainScreen({dell()}, chosen), u"HDMI-A-1"_s);
    // One that says nothing: by its plug.
    QCOMPARE(mainText({dell(), unknown()}, u"HDMI-A-2"_s), u"HDMI-A-2\n"_s);
    QCOMPARE(mainScreen({dell(), unknown()}, u"HDMI-A-2\n"_s), u"HDMI-A-2"_s);
}

QTEST_GUILESS_MAIN(TestDisplayLogic)

#include "tst_displaylogic.moc"
