// The sound of a screen on HDMI, brought back when the sound server missed
// it: ScreenSound, with stand-ins for what it looks at and for the restart
// it asks systemd for, and its waits cut to milliseconds. Nothing here
// reaches a sound server, a sound card or systemd.
#include "screensound.h"

#include <QElapsedTimer>
#include <QSemaphore>
#include <QTest>

#include <atomic>
#include <memory>
#include <optional>

using namespace Qt::StringLiterals;

namespace {

using Port = ScreenSound::Port;
using Ports = ScreenSound::Ports;

// A port with no screen, one whose screen's sound can be chosen, one whose
// screen takes sound that nobody offers, and one the server has not got to.
const Port empty{1, true, false, false};
const Port good{0, true, true, false};
const Port missing{0, true, false, true};
const Port unlisted{0, false, false, false};

ScreenSound::Waits quick()
{
    ScreenSound::Waits waits;
    waits.start = 10;
    waits.change = 10;
    waits.later = 60;
    waits.retry = 10;
    waits.confirm = 10;
    waits.after = 20;
    waits.apart = 0;
    return waits;
}

// The computer: what its ports look like, and what a restart does.
class Computer
{
public:
    // What each look sees, in order; the last one stays.
    QList<Ports> sees;
    // What the ports are after a restart, if it changes anything.
    std::optional<Ports> restarted;
    // Counted in the thread that looks.
    std::atomic<int> looks = 0;
    int restarts = 0;

    std::unique_ptr<ScreenSound> make(const ScreenSound::Waits &waits = quick())
    {
        return std::make_unique<ScreenSound>([this] { return look(); }, [this] { restart(); }, waits);
    }

private:
    Ports look()
    {
        const Ports ports = sees.size() > 1 ? sees.takeFirst() : sees.value(0);
        ++looks;
        return ports;
    }
    void restart()
    {
        ++restarts;
        if (restarted)
            sees = {*restarted};
    }
};

// Long enough for everything that could still happen.
void settle()
{
    QTest::qWait(300);
}

} // namespace

class TestScreenSound : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void judges_data()
    {
        QTest::addColumn<Ports>("ports");
        QTest::addColumn<ScreenSound::Verdict>("verdict");
        using enum ScreenSound::Verdict;

        QTest::newRow("no HDMI port") << Ports{} << Fine;
        QTest::newRow("no screen") << Ports{empty} << Fine;
        QTest::newRow("a screen's sound can be chosen") << Ports{good, empty} << Fine;
        QTest::newRow("a screen's sound is missing") << Ports{missing, empty} << Missing;
        QTest::newRow("one of two is missing") << Ports{good, Port{1, true, false, true}} << Missing;
        QTest::newRow("the server is not there yet") << Ports{unlisted, unlisted} << Wait;
        QTest::newRow("the server is at the second") << Ports{good, unlisted} << Wait;
        QTest::newRow("missing, whatever comes next") << Ports{missing, unlisted} << Missing;
    }

    void judges()
    {
        QFETCH(Ports, ports);
        QFETCH(ScreenSound::Verdict, verdict);
        QCOMPARE(ScreenSound::judge(ports), verdict);
    }

    // PipeWire's profiles of a card, as the Pi has them. "Pro Audio" is
    // there whether the port takes sound or not.
    void offers_data()
    {
        QTest::addColumn<QStringList>("profiles");
        QTest::addColumn<bool>("offered");

        QTest::newRow("a screen") << QStringList{u"off"_s, u"output:hdmi-stereo"_s, u"pro-audio"_s} << true;
        QTest::newRow("surround") << QStringList{u"off"_s, u"output:hdmi-surround"_s} << true;
        QTest::newRow("a card described by ALSA's own files") << QStringList{u"off"_s, u"HiFi"_s, u"pro-audio"_s} << true;
        QTest::newRow("missed") << QStringList{u"off"_s, u"pro-audio"_s} << false;
        QTest::newRow("none") << QStringList{} << false;
    }

    void offers()
    {
        QFETCH(QStringList, profiles);
        QTEST(ScreenSound::offers(profiles), "offered");
    }

    // One look a moment after the shell starts, and nothing is polled.
    void leavesGoodSoundAlone()
    {
        Computer computer;
        computer.sees = {{good, empty}};
        const auto sound = computer.make();
        QTRY_COMPARE(computer.looks.load(), 1);
        settle();
        QCOMPARE(computer.looks.load(), 1);
        QCOMPARE(computer.restarts, 0);
    }

    void bringsMissingSoundBack()
    {
        Computer computer;
        computer.sees = {{missing, empty}};
        computer.restarted = Ports{good, empty};
        const auto sound = computer.make();
        QTRY_COMPARE(computer.restarts, 1);
        // Looked twice before the restart, and once after it.
        QTRY_COMPARE(computer.looks.load(), 3);
        settle();
        QCOMPARE(computer.restarts, 1);
        QCOMPARE(computer.looks.load(), 3);
    }

    // The server was still at it: the second look finds it there.
    void looksTwiceBeforeARestart()
    {
        Computer computer;
        computer.sees = {{missing}, {good}};
        const auto sound = computer.make();
        QTRY_COMPARE(computer.looks.load(), 2);
        settle();
        QCOMPARE(computer.restarts, 0);
        QCOMPARE(computer.looks.load(), 2);
    }

    void waitsForTheServer()
    {
        Computer computer;
        computer.sees = {{unlisted}, {unlisted}, {missing}};
        computer.restarted = Ports{good};
        const auto sound = computer.make();
        QTRY_COMPARE(computer.restarts, 1);
    }

    // No sound server at all: it gives up after a few looks.
    void givesUpWithoutAServer()
    {
        Computer computer;
        computer.sees = {{unlisted}};
        const auto sound = computer.make();
        settle();
        QCOMPARE(computer.looks.load(), 1 + quick().retries);
        QCOMPARE(computer.restarts, 0);
        // A screen that comes later starts it again.
        computer.sees = {{missing}};
        computer.restarted = Ports{good};
        sound->screenChanged();
        QTRY_COMPARE(computer.restarts, 1);
    }

    // The restart did not help: no second one until a screen comes or goes,
    // and no third at all, for each stops the sound for a moment.
    void doesNotKeepRestarting()
    {
        Computer computer;
        computer.sees = {{missing}};
        const auto sound = computer.make();
        QTRY_COMPARE(computer.restarts, 1);
        settle();
        QCOMPARE(computer.restarts, 1);
        sound->screenChanged();
        QTRY_COMPARE(computer.restarts, 2);
        settle();
        QCOMPARE(computer.restarts, 2);
        sound->screenChanged();
        settle();
        QCOMPARE(computer.restarts, 2);
    }

    // A screen plugged in after the login, which is several events: a look
    // once they are over, and one more for a slow screen.
    void looksWhenAScreenComes()
    {
        Computer computer;
        computer.sees = {{empty}};
        const auto sound = computer.make();
        QTRY_COMPARE(computer.looks.load(), 1);
        for (int i = 0; i < 5; ++i)
            sound->screenChanged();
        QTRY_COMPARE(computer.looks.load(), 3);
        settle();
        QCOMPARE(computer.looks.load(), 3);
        QCOMPARE(computer.restarts, 0);
    }

    // The slow screen: its sound is there only at the second look.
    void repairsAtTheLaterLook()
    {
        Computer computer;
        computer.sees = {{empty}, {empty}, {missing}};
        computer.restarted = Ports{good};
        const auto sound = computer.make();
        QTRY_COMPARE(computer.looks.load(), 1);
        sound->screenChanged();
        QTRY_COMPARE(computer.restarts, 1);
    }

    // Two restarts keep their distance, however often a screen comes.
    void keepsRestartsApart()
    {
        Computer computer;
        computer.sees = {{missing}};
        computer.restarted = Ports{good};
        ScreenSound::Waits waits = quick();
        waits.apart = 800;
        const auto sound = computer.make(waits);
        QTRY_COMPARE(computer.restarts, 1);
        QElapsedTimer since;
        since.start();
        QTRY_COMPARE(computer.looks.load(), 3);
        computer.sees = {{missing}};
        sound->screenChanged();
        QTRY_COMPARE_WITH_TIMEOUT(computer.restarts, 2, 3000);
        QVERIFY2(since.elapsed() >= 700, qPrintable(QString::number(since.elapsed())));
    }

    // The look runs in a thread of its own; the shell may end meanwhile.
    void endsWhileLooking()
    {
        QSemaphore looking, go;
        std::atomic<bool> restarted = false;
        auto sound = std::make_unique<ScreenSound>(
            [&] {
                looking.release();
                go.acquire();
                return Ports{missing};
            },
            [&] { restarted = true; }, quick());
        QVERIFY(QTest::qWaitFor([&] { return looking.tryAcquire(); }));
        sound.reset();
        go.release();
        settle();
        QVERIFY(!restarted);
    }
};

QTEST_GUILESS_MAIN(TestScreenSound)
#include "tst_screensound.moc"
