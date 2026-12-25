// DisplayLogic: what the Display page decides without a compositor. The
// screens are as labwc describes them.
#include "displaylogic.h"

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
    QCOMPARE(both.count(u"profile {"_s), 2);
    // Again for the first set: in place of what it had, the other stays.
    const QString again = withProfile(both, {with(dell(), 2)});
    QCOMPARE(again.count(u"profile {"_s), 2);
    QVERIFY(again.contains(u" scale 2 "_s));
    QCOMPARE(again.count(u"DELL U2415"_s), 2);
    QCOMPARE(again.count(u"HDMI-A-2"_s), 1);
    // The order of the screens does not matter.
    const QString turned = withProfile(again, {with(unknown(), 1.25), dell()});
    QCOMPARE(turned.count(u"profile {"_s), 2);
    QVERIFY(turned.contains(u" scale 1.25 "_s));
    // What someone wrote in by hand stays.
    const QString byHand = u"# mine\nprofile desk {\n\toutput \"DP-1\" scale 3\n}\n"_s;
    const QString kept = withProfile(byHand, {dell()});
    QVERIFY(kept.contains(byHand.trimmed()));
    QCOMPARE(kept.count(u"\nprofile "_s), 2);
    // The same twice changes nothing.
    QCOMPARE(withProfile(turned, {with(unknown(), 1.25), dell()}), turned);
}

QTEST_GUILESS_MAIN(TestDisplayLogic)

#include "tst_displaylogic.moc"
