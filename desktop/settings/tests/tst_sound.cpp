// Sound against MockSound, a PulseAudio of the tests' own with outputs and
// inputs that do nothing. Skips without pulseaudio and pactl.
#include "mocksound.h"
#include "sound.h"

#include <QAbstractItemModelTester>
#include <QSignalSpy>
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

class TestSound : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void initTestCase();
    void init();

    void noServer();
    void outputs();
    void noOutput();
    void outputsComeAndGo();
    void choosesAnOutput();
    void choosesOneThatHasGone();
    void volume();
    void volumeDoesNotJumpBack();
    void mute();
    void inputs();
    void serverRestarts();

private:
    MockSound m_server;
};

void TestSound::initTestCase()
{
    MockSound::isolate();
    if (!MockSound::available())
        QSKIP("needs pulseaudio and pactl");
    QVERIFY2(m_server.start(), qPrintable(m_server.why()));
}

void TestSound::init()
{
    m_server.reset();
}

void TestSound::noServer()
{
    m_server.stop();
    Sound sound;
    QTest::qWait(200);
    QVERIFY(!sound.available());
    QVERIFY(!sound.hasOutput());
    QVERIFY(!sound.hasInput());
    QCOMPARE(sound.summary(), QString());
    // Nothing to set, and nothing goes wrong.
    sound.setVolume(0.5);
    sound.setMuted(true);
    sound.chooseOutput(u"jack"_s);
    // It is found once it is there.
    QVERIFY2(m_server.start(), qPrintable(m_server.why()));
    QTRY_VERIFY(sound.available());
}

void TestSound::outputs()
{
    m_server.addOutput(u"jack"_s, u"Headphones"_s);
    m_server.addOutput(u"jbl"_s, u"JBL Flip 5"_s, u"device.api=bluez"_s);
    m_server.setOutput(u"jack"_s);
    m_server.setVolume(u"jack"_s, 40);
    Sound sound;
    QAbstractItemModelTester tester(sound.outputs());
    QTRY_COMPARE(names(sound.outputs()), (QStringList{u"Headphones"_s, u"JBL Flip 5"_s}));
    QVERIFY(sound.available());
    QVERIFY(sound.hasOutput());
    QCOMPARE(sound.outputs()->property("count").toInt(), 2);
    const QModelIndex jbl = sound.outputs()->index(1);
    QCOMPARE(jbl.data(SoundDevices::IdRole).toString(), u"jbl"_s);
    QCOMPARE(jbl.data(SoundDevices::DetailRole).toString(), u"Bluetooth"_s);
    QCOMPARE(jbl.data(SoundDevices::CurrentRole).toBool(), false);
    QCOMPARE(sound.outputs()->index(0).data(SoundDevices::CurrentRole).toBool(), true);
    QCOMPARE(sound.summary(), u"Headphones"_s);
    QCOMPARE(SoundLogic::percent(sound.volume()), 40);
    QVERIFY(!sound.muted());
    // What records an output is no input.
    QVERIFY(!sound.hasInput());
    QCOMPARE(sound.inputs()->rowCount(), 0);
}

void TestSound::noOutput()
{
    Sound sound;
    QTRY_VERIFY(sound.available());
    QVERIFY(!sound.hasOutput());
    // The one the server makes up is none either.
    QSignalSpy changed(&sound, &Sound::changed);
    m_server.addOutput(u"auto_null"_s, u"Dummy Output"_s);
    QTest::qWait(300);
    QVERIFY(!sound.hasOutput());
    QCOMPARE(sound.summary(), QString());
    QCOMPARE(sound.outputs()->rowCount(), 0);
}

void TestSound::outputsComeAndGo()
{
    m_server.addOutput(u"jack"_s, u"Headphones"_s);
    Sound sound;
    QAbstractItemModelTester tester(sound.outputs());
    QTRY_COMPARE(names(sound.outputs()), QStringList{u"Headphones"_s});
    QSignalSpy reset(sound.outputs(), &SoundDevices::modelReset);
    QSignalSpy removed(sound.outputs(), &SoundDevices::rowsRemoved);
    m_server.addOutput(u"jbl"_s, u"A Speaker"_s, u"device.api=bluez"_s);
    QTRY_COMPARE(names(sound.outputs()), (QStringList{u"A Speaker"_s, u"Headphones"_s}));
    // The row that was there stays, with the keyboard on it.
    QCOMPARE(removed.size(), 0);
    m_server.setOutput(u"jbl"_s);
    QTRY_COMPARE(sound.summary(), u"A Speaker"_s);
    QCOMPARE(removed.size(), 0);
    // It goes: the server uses another.
    m_server.remove(u"jbl"_s);
    QTRY_COMPARE(names(sound.outputs()), QStringList{u"Headphones"_s});
    QTRY_COMPARE(sound.summary(), u"Headphones"_s);
    QCOMPARE(reset.size(), 0);
}

void TestSound::choosesAnOutput()
{
    m_server.addOutput(u"jack"_s, u"Headphones"_s);
    m_server.addOutput(u"jbl"_s, u"JBL Flip 5"_s);
    m_server.setOutput(u"jack"_s);
    m_server.setVolume(u"jack"_s, 40);
    m_server.setVolume(u"jbl"_s, 70);
    Sound sound;
    QTRY_COMPARE(sound.summary(), u"Headphones"_s);
    QSignalSpy failed(&sound, &Sound::failed);
    sound.chooseOutput(u"jbl"_s);
    QTRY_COMPARE(m_server.output(), u"jbl"_s);
    QTRY_COMPARE(sound.summary(), u"JBL Flip 5"_s);
    // The volume is that output's own.
    QCOMPARE(SoundLogic::percent(sound.volume()), 70);
    QCOMPARE(failed.size(), 0);
}

void TestSound::choosesOneThatHasGone()
{
    m_server.addOutput(u"jack"_s, u"Headphones"_s);
    Sound sound;
    QTRY_VERIFY(sound.hasOutput());
    QSignalSpy failed(&sound, &Sound::failed);
    sound.chooseOutput(u"jbl"_s);
    QTRY_COMPARE(failed.size(), 1);
    QCOMPARE(failed[0][0].toString(), u"The sound could not be switched. The device may have been unplugged."_s);
    QCOMPARE(sound.summary(), u"Headphones"_s);
}

void TestSound::volume()
{
    m_server.addOutput(u"jack"_s, u"Headphones"_s);
    m_server.addOutput(u"other"_s, u"Other"_s);
    m_server.setOutput(u"jack"_s);
    Sound sound;
    QTRY_VERIFY(sound.hasOutput());
    sound.setVolume(0.3);
    QTRY_COMPARE(m_server.volume(u"jack"_s), 30);
    QTRY_COMPARE(SoundLogic::percent(sound.volume()), 30);
    QCOMPARE(m_server.volume(u"other"_s), 100);
    // Never over 100% from here.
    sound.setVolume(1.7);
    QTRY_COMPARE(m_server.volume(u"jack"_s), 100);
    sound.setVolume(-1);
    QTRY_COMPARE(m_server.volume(u"jack"_s), 0);
    // Changed elsewhere, as with the volume keys.
    m_server.setVolume(u"jack"_s, 55);
    QTRY_COMPARE(SoundLogic::percent(sound.volume()), 55);
}

// An arrow key held down: each step starts where the last one ended, though
// the server is still telling of the ones before.
void TestSound::volumeDoesNotJumpBack()
{
    m_server.addOutput(u"jack"_s, u"Headphones"_s);
    Sound sound;
    QTRY_VERIFY(sound.hasOutput());
    QStringList jumps;
    int wanted = 100;
    connect(&sound, &Sound::changed, this, [&] {
        if (SoundLogic::percent(sound.volume()) != wanted)
            jumps << u"%1 for %2"_s.arg(SoundLogic::percent(sound.volume())).arg(wanted);
    });
    for (wanted = 98; wanted > 20; wanted -= 2) {
        sound.setVolume(wanted / 100.0);
        QCOMPARE(SoundLogic::percent(sound.volume()), wanted);
        QTest::qWait(3);
    }
    wanted += 2;
    QTest::qWait(300);
    QCOMPARE(jumps, QStringList());
    QCOMPARE(m_server.volume(u"jack"_s), wanted);
    // And it follows the server again.
    wanted = 77;
    m_server.setVolume(u"jack"_s, 77);
    QTRY_COMPARE(SoundLogic::percent(sound.volume()), 77);
    sound.setMuted(true);
    QVERIFY(sound.muted());
}

void TestSound::mute()
{
    m_server.addOutput(u"jack"_s, u"Headphones"_s);
    Sound sound;
    QTRY_VERIFY(sound.hasOutput());
    sound.setMuted(true);
    QTRY_VERIFY(m_server.muted(u"jack"_s));
    QTRY_VERIFY(sound.muted());
    m_server.setMuted(u"jack"_s, false);
    QTRY_VERIFY(!sound.muted());
}

void TestSound::inputs()
{
    m_server.addOutput(u"jack"_s, u"Headphones"_s);
    m_server.addInput(u"usb"_s, u"USB Microphone"_s);
    m_server.addInput(u"cam"_s, u"Camera"_s);
    Sound sound;
    QTRY_COMPARE(names(sound.inputs()), (QStringList{u"Camera"_s, u"USB Microphone"_s}));
    sound.chooseInput(u"cam"_s);
    QTRY_COMPARE(m_server.input(), u"cam"_s);
    QTRY_COMPARE(sound.inputs()->current(), u"Camera"_s);
    QVERIFY(sound.hasInput());
    sound.setInputVolume(0.6);
    QTRY_COMPARE(m_server.volume(u"cam"_s, u"source"_s), 60);
    QTRY_COMPARE(SoundLogic::percent(sound.inputVolume()), 60);
    sound.setInputMuted(true);
    QTRY_VERIFY(m_server.muted(u"cam"_s, u"source"_s));
    QTRY_VERIFY(sound.inputMuted());
    QVERIFY(!sound.muted());
}

void TestSound::serverRestarts()
{
    m_server.addOutput(u"jack"_s, u"Headphones"_s);
    Sound sound;
    QTRY_VERIFY(sound.hasOutput());
    m_server.stop();
    QTRY_VERIFY(!sound.available());
    QVERIFY(!sound.hasOutput());
    QCOMPARE(sound.outputs()->rowCount(), 0);
    QVERIFY2(m_server.start(), qPrintable(m_server.why()));
    m_server.addOutput(u"jbl"_s, u"JBL Flip 5"_s);
    QTRY_COMPARE(names(sound.outputs()), QStringList{u"JBL Flip 5"_s});
}

QTEST_GUILESS_MAIN(TestSound)

#include "tst_sound.moc"
