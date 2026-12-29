// The status bar's and Control Centre's sound against MockSound, a
// PulseAudio of the tests' own. What it shares with Settings has its tests
// there (tst_sound, tst_soundlogic). Skips without pulseaudio and pactl.
#include "mocksound.h"
#include "volume.h"

#include <QLoggingCategory>
#include <QTest>

using namespace Qt::StringLiterals;

namespace {
QStringList names(const SoundDevices *devices)
{
    QStringList list;
    for (int i = 0; i < devices->rowCount(); ++i)
        list << devices->data(devices->index(i), SoundDevices::NameRole).toString();
    return list;
}
} // namespace

class TestVolume : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void initTestCase();
    void init();

    void choosesOutputAndMicrophone();
    void noOutput();
    void logsTheVolume();

private:
    MockSound m_server;
};

void TestVolume::initTestCase()
{
    MockSound::isolate();
    if (!MockSound::available())
        QSKIP("needs pulseaudio and pactl");
    QVERIFY2(m_server.start(), qPrintable(m_server.why()));
}

void TestVolume::init()
{
    m_server.reset();
}

void TestVolume::choosesOutputAndMicrophone()
{
    m_server.addOutput(u"jack"_s, u"Headphones"_s);
    m_server.addOutput(u"jbl"_s, u"JBL Flip 5"_s, u"device.api=bluez"_s);
    m_server.addInput(u"desk"_s, u"Desk Mic"_s);
    m_server.addInput(u"usb"_s, u"USB Mic"_s);
    m_server.setOutput(u"jack"_s);
    Volume volume;
    QTRY_COMPARE(volume.outputName(), u"Headphones"_s);
    QCOMPARE(names(volume.outputs()), (QStringList{u"Headphones"_s, u"JBL Flip 5"_s}));
    QCOMPARE(names(volume.inputs()), (QStringList{u"Desk Mic"_s, u"USB Mic"_s}));

    volume.chooseOutput(u"jbl"_s);
    QTRY_COMPARE(volume.outputName(), u"JBL Flip 5"_s);
    QCOMPARE(m_server.output(), u"jbl"_s);
    volume.chooseInput(u"usb"_s);
    QTRY_COMPARE(volume.inputName(), u"USB Mic"_s);
    QCOMPARE(m_server.input(), u"usb"_s);
    volume.chooseInput(u"desk"_s);
    QTRY_COMPARE(volume.inputName(), u"Desk Mic"_s);
    QCOMPARE(m_server.input(), u"desk"_s);
}

// The server is there, with nothing to play on: the menu can say so, and
// nothing can be set.
void TestVolume::noOutput()
{
    Volume volume;
    QTRY_VERIFY(volume.available());
    QVERIFY(!volume.hasOutput());
    QCOMPARE(volume.outputName(), QString());
    QCOMPARE(volume.inputName(), QString());
    m_server.addOutput(u"jack"_s, u"Headphones"_s);
    QTRY_VERIFY(volume.hasOutput());
}

// The session's test follows the volume by this line.
void TestVolume::logsTheVolume()
{
    m_server.addOutput(u"jack"_s, u"Headphones"_s);
    m_server.setOutput(u"jack"_s);
    m_server.setVolume(u"jack"_s, 40);
    QLoggingCategory::setFilterRules(u"mfruit.shell.status.debug=true"_s);
    QTest::ignoreMessage(QtDebugMsg, "volume: 40% not muted");
    QTest::ignoreMessage(QtDebugMsg, "volume: 40% muted");
    Volume volume;
    QTRY_COMPARE(SoundLogic::percent(volume.volume()), 40);
    volume.setMuted(true);
    QTRY_VERIFY(m_server.muted(u"jack"_s));
    QLoggingCategory::setFilterRules(QString());
}

QTEST_GUILESS_MAIN(TestVolume)
#include "tst_volume.moc"
