// SoundLogic: what the Sound page decides without a sound server. What the
// server says of the devices is as PipeWire describes them on a Raspberry Pi
// and on a Jetson with a screen on HDMI.
#include "soundlogic.h"

#include <QTest>

using namespace Qt::StringLiterals;
using namespace SoundLogic;

namespace {
Info hdmi(const QString &id, const QString &product = {})
{
    Info info;
    info.id = id;
    info.description = u"Built-in Audio Digital Stereo (HDMI)"_s;
    info.device = u"Built-in Audio"_s;
    info.card = u"vc4-hdmi-0"_s;
    info.port = u"hdmi-output-0"_s;
    info.portText = u"HDMI / DisplayPort"_s;
    info.product = product;
    info.api = u"alsa"_s;
    return info;
}

Info jack()
{
    Info info;
    info.id = u"alsa_output.platform-fe00b840.mailbox.stereo-fallback"_s;
    info.description = u"Built-in Audio Stereo"_s;
    info.device = u"Built-in Audio"_s;
    info.card = u"bcm2835 Headphones"_s;
    info.port = u"analog-output"_s;
    info.portText = u"Analog Output"_s;
    info.api = u"alsa"_s;
    return info;
}

Info usb(const QString &id)
{
    Info info;
    info.id = id;
    info.description = u"USB Audio Device Analog Stereo"_s;
    info.device = u"USB Audio Device"_s;
    info.card = u"USB Audio Device"_s;
    info.port = u"analog-output-speaker"_s;
    info.portText = u"Speakers"_s;
    info.api = u"alsa"_s;
    info.bus = u"usb"_s;
    return info;
}

Info bluetooth()
{
    Info info;
    info.id = u"bluez_output.F8_5C_7E_00_00_00.1"_s;
    info.description = u"JBL Flip 5"_s;
    info.device = u"JBL Flip 5"_s;
    info.port = u"speaker-output"_s;
    info.portText = u"Speaker"_s;
    info.api = u"bluez5"_s;
    info.bus = u"bluetooth"_s;
    return info;
}

QStringList names(const QList<Choice> &choices)
{
    QStringList list;
    for (const Choice &choice : choices)
        list << choice.name;
    return list;
}
} // namespace

class TestSoundLogic : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void deviceNames_data();
    void deviceNames();
    void choicesInOrder();
    void sameNames();
    void nothingPluggedIn();
    void noRealOutput();
    void percentages();
};

void TestSoundLogic::deviceNames_data()
{
    QTest::addColumn<Info>("info");
    QTest::addColumn<bool>("input");
    QTest::addColumn<QString>("name");
    QTest::addColumn<QString>("detail");

    QTest::newRow("headphone jack") << jack() << false << u"Headphones"_s << u"Built-in"_s;
    QTest::newRow("screen") << hdmi(u"a"_s, u"ARZOPA"_s) << false << u"ARZOPA"_s << u"HDMI"_s;
    QTest::newRow("screen with no name") << hdmi(u"a"_s) << false << u"HDMI"_s << QString();
    // The card says it when the port does not.
    Info pro = hdmi(u"alsa_output.platform-fef00700.hdmi.pro-output-0"_s);
    pro.port.clear();
    pro.portText.clear();
    QTest::newRow("HDMI without a port") << pro << false << u"HDMI"_s << QString();
    QTest::newRow("USB") << usb(u"u"_s) << false << u"USB Audio Device"_s << u"USB"_s;
    QTest::newRow("Bluetooth") << bluetooth() << false << u"JBL Flip 5"_s << u"Bluetooth"_s;
    // PulseAudio's word for it.
    Info older = bluetooth();
    older.api = u"bluez"_s;
    QTest::newRow("Bluetooth, PulseAudio") << older << false << u"JBL Flip 5"_s << u"Bluetooth"_s;
    // Headphones on Bluetooth keep their own name.
    Info buds = bluetooth();
    buds.description = u"Buds Headphones"_s;
    QTest::newRow("Bluetooth headphones") << buds << false << u"Buds Headphones"_s << u"Bluetooth"_s;

    // A sound HAT: "Built-in Audio" says nothing, its card does.
    Info hat = jack();
    hat.card = u"wm8960-soundcard"_s;
    QTest::newRow("sound HAT") << hat << false << u"wm8960-soundcard"_s << u"Built-in"_s;
    hat.port = u"analog-output-speaker"_s;
    hat.portText = u"Speakers"_s;
    QTest::newRow("built-in speakers") << hat << false << u"Speakers"_s << u"Built-in"_s;
    hat.port = u"analog-output-lineout"_s;
    hat.portText = u"Line Out"_s;
    QTest::newRow("line out") << hat << false << u"Line Out"_s << u"Built-in"_s;

    Info mic = jack();
    mic.card = u"wm8960-soundcard"_s;
    mic.port = u"analog-input-internal-mic"_s;
    mic.portText = u"Internal Microphone"_s;
    QTest::newRow("built-in microphone") << mic << true << u"Microphone"_s << u"Built-in"_s;
    mic.port = u"analog-input-headset-mic"_s;
    mic.portText = u"Headset Microphone"_s;
    QTest::newRow("headset microphone") << mic << true << u"Headset Microphone"_s << u"Built-in"_s;
    mic.port = u"analog-input-linein"_s;
    mic.portText = u"Line In"_s;
    QTest::newRow("line in") << mic << true << u"Line In"_s << u"Built-in"_s;
    // "Headphones" is no name for an input of the same card.
    Info input = jack();
    input.port = u"analog-input"_s;
    input.portText = u"Analog Input"_s;
    QTest::newRow("input of the jack's card") << input << true << u"bcm2835 Headphones"_s << u"Built-in"_s;

    // Something else's, such as an app's: what it calls itself.
    Info other;
    other.id = u"null"_s;
    other.description = u"Null Output"_s;
    QTest::newRow("no card") << other << false << u"Null Output"_s << QString();
    other.description.clear();
    QTest::newRow("no name at all") << other << false << u"null"_s << QString();
}

void TestSoundLogic::deviceNames()
{
    QFETCH(Info, info);
    QFETCH(bool, input);
    const QList<Choice> list = choices({info}, {}, input);
    QCOMPARE(list.size(), 1);
    QCOMPARE(list[0].id, info.id);
    QTEST(list[0].name, "name");
    QTEST(list[0].detail, "detail");
    QVERIFY(!list[0].current);
}

void TestSoundLogic::choicesInOrder()
{
    const QList<Choice> list = choices({jack(), usb(u"u"_s), bluetooth(), hdmi(u"h"_s, u"arzopa"_s)}, jack().id, false);
    QCOMPARE(names(list), (QStringList{u"arzopa"_s, u"Headphones"_s, u"JBL Flip 5"_s, u"USB Audio Device"_s}));
    for (const Choice &choice : list)
        QCOMPARE(choice.current, choice.name == u"Headphones"_s);
}

void TestSoundLogic::sameNames()
{
    // Two screens that do not say their names, whatever order they come in.
    const QList<Info> two{hdmi(u"alsa_output.platform-fef05700.hdmi.hdmi-stereo"_s),
                          hdmi(u"alsa_output.platform-fef00700.hdmi.hdmi-stereo"_s), jack()};
    const QList<Choice> list = choices(two, {}, false);
    QCOMPARE(names(list), (QStringList{u"HDMI 1"_s, u"HDMI 2"_s, u"Headphones"_s}));
    QCOMPARE(list[0].id, u"alsa_output.platform-fef00700.hdmi.hdmi-stereo"_s);
    // The one that is left needs no number.
    QCOMPARE(names(choices({two[0], jack()}, {}, false)), (QStringList{u"HDMI"_s, u"Headphones"_s}));
}

void TestSoundLogic::nothingPluggedIn()
{
    Info screen = hdmi(u"h"_s);
    screen.plugged = false;
    QCOMPARE(names(choices({screen, jack()}, jack().id, false)), QStringList{u"Headphones"_s});
    // The one in use shows all the same.
    QCOMPARE(names(choices({screen, jack()}, screen.id, false)), (QStringList{u"HDMI"_s, u"Headphones"_s}));
}

void TestSoundLogic::noRealOutput()
{
    // What the sound server makes up when there is no output.
    Info dummy;
    dummy.id = u"auto_null"_s;
    dummy.description = u"Dummy Output"_s;
    QVERIFY(choices({dummy}, dummy.id, false).isEmpty());
}

void TestSoundLogic::percentages()
{
    QCOMPARE(percent(0), 0);
    QCOMPARE(percent(0.284), 28);
    QCOMPARE(percent(1), 100);
    QCOMPARE(percent(1.5), 150);
}

QTEST_GUILESS_MAIN(TestSoundLogic)

#include "tst_soundlogic.moc"
