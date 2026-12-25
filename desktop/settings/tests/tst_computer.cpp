// What the About page says: the texts (computerlogic), and what ComputerInfo
// reads of a computer whose files are the test's own (MockComputer).
#include "computerinfo.h"
#include "computerlogic.h"
#include "mockcomputer.h"

#include <QSignalSpy>
#include <QTest>

using namespace Qt::StringLiterals;

class TestComputer : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void memory_data()
    {
        QTest::addColumn<QByteArray>("meminfo");
        QTest::addColumn<QString>("text");
        // What the kernel has is less than what is on the board: the
        // firmware, the graphics and the kernel itself keep some.
        QTest::newRow("Zero 2") << QByteArray("MemTotal:         437888 kB\n") << u"512 MB"_s;
        QTest::newRow("1 GB") << QByteArray("MemTotal:         926248 kB\n") << u"1 GB"_s;
        QTest::newRow("2 GB") << QByteArray("MemTotal:        1892468 kB\n") << u"2 GB"_s;
        QTest::newRow("3 GB") << QByteArray("MemTotal:        2894000 kB\n") << u"3 GB"_s;
        QTest::newRow("4 GB") << QByteArray("MemTotal:        3881584 kB\nMemFree: 5 kB\n") << u"4 GB"_s;
        QTest::newRow("8 GB") << QByteArray("MemTotal:        7995888 kB\n") << u"8 GB"_s;
        QTest::newRow("16 GB") << QByteArray("MemTotal:       16608304 kB\n") << u"16 GB"_s;
        QTest::newRow("64 GB") << QByteArray("MemTotal:       65758192 kB\n") << u"64 GB"_s;
        QTest::newRow("exactly") << QByteArray("MemTotal:        2097152 kB\n") << u"2 GB"_s;
        QTest::newRow("not there") << QByteArray("MemFree:  5 kB\n") << QString();
        QTest::newRow("nothing") << QByteArray() << QString();
        QTest::newRow("none") << QByteArray("MemTotal:  0 kB\n") << QString();
    }

    void memory()
    {
        QFETCH(QByteArray, meminfo);
        QTEST(ComputerLogic::memoryText(meminfo), "text");
    }

    void version_data()
    {
        QTest::addColumn<QByteArray>("release");
        QTest::addColumn<QString>("text");
        QTest::newRow("mFruit OS") << QByteArray("PRETTY_NAME=\"mFruit OS 0.1 (Acerola)\"\nVERSION=\"0.1 (Acerola)\"\n"
                                                 "ID=mfruitos\n") << u"0.1 (Acerola)"_s;
        QTest::newRow("quotes") << QByteArray("ID='mfruitos'\nVERSION='1.0'\n") << u"1.0"_s;
        QTest::newRow("bare") << QByteArray("VERSION=1.0\nID=mfruitos") << u"1.0"_s;
        QTest::newRow("escaped") << QByteArray("ID=mfruitos\nVERSION=\"1 \\\"b\\\"\"\n") << u"1 \"b\""_s;
        // The desktop on another system: that one's name.
        QTest::newRow("Debian") << QByteArray("PRETTY_NAME=\"Debian GNU/Linux 13 (trixie)\"\nVERSION=\"13 (trixie)\"\n"
                                              "ID=debian\n") << u"Debian GNU/Linux 13 (trixie)"_s;
        QTest::newRow("no version") << QByteArray("ID=mfruitos\nPRETTY_NAME=\"mFruit OS\"\n") << u"mFruit OS"_s;
        QTest::newRow("a comment") << QByteArray("#VERSION=2\n\nID=mfruitos\nVERSION=1\n") << u"1"_s;
        QTest::newRow("nothing") << QByteArray() << QString();
    }

    void version()
    {
        QFETCH(QByteArray, release);
        QTEST(ComputerLogic::versionText(release), "text");
    }

    void throttling_data()
    {
        QTest::addColumn<int>("flags");
        QTest::addColumn<QString>("text");
        QTest::addColumn<bool>("power");
        QTest::addColumn<bool>("heat");
        QTest::newRow("cannot be read") << -1 << u"Not Available"_s << false << false;
        QTest::newRow("none") << 0 << u"None"_s << false << false;
        // The voltage caps the processor: that is not heat.
        QTest::newRow("weak supply now") << 0x50005 << u"Now"_s << true << false;
        QTest::newRow("weak supply, capped") << 0x30003 << u"Now"_s << true << false;
        QTest::newRow("weak supply earlier") << 0x50000 << u"Earlier"_s << true << false;
        QTest::newRow("hot now") << 0x80008 << u"Now"_s << false << true;
        QTest::newRow("very hot now") << 0xe0006 << u"Now"_s << false << true;
        QTest::newRow("hot earlier") << 0x60000 << u"Earlier"_s << false << true;
        QTest::newRow("both now") << 0xf000f << u"Now"_s << true << true;
        QTest::newRow("both earlier") << 0x90000 << u"Earlier"_s << true << true;
        // Now is what counts: a weak supply earlier does not hide the heat.
        QTest::newRow("hot now, weak supply earlier") << 0xd0008 << u"Now"_s << false << true;
        QTest::newRow("bits it does not know") << 0x100010 << u"None"_s << false << false;
    }

    void throttling()
    {
        QFETCH(int, flags);
        QFETCH(bool, power);
        QFETCH(bool, heat);
        QTEST(ComputerLogic::throttlingText(flags), "text");
        const QString advice = ComputerLogic::throttlingAdvice(flags);
        QCOMPARE(advice.contains(u"power supply"_s), power);
        QCOMPARE(advice.contains(u"hot"_s), heat);
        QCOMPARE(advice.isEmpty(), !power && !heat);
        // It says when.
        if (!advice.isEmpty())
            QCOMPARE(advice.contains(u"since it started"_s), ComputerLogic::throttlingText(flags) == u"Earlier"_s);
    }

    void names_data()
    {
        QTest::addColumn<QString>("name");
        QTest::addColumn<bool>("good");
        QTest::newRow("a name") << u"kitchen"_s << true;
        QTest::newRow("a hyphen and numbers") << u"Kitchen-Pi-2"_s << true;
        QTest::newRow("one letter") << u"k"_s << true;
        QTest::newRow("a number") << u"4"_s << true;
        QTest::newRow("63") << QString(63, u'a') << true;
        QTest::newRow("64") << QString(64, u'a') << false;
        QTest::newRow("empty") << QString() << false;
        QTest::newRow("a space") << u"my pi"_s << false;
        QTest::newRow("a dot") << u"pi.local"_s << false;
        QTest::newRow("an underscore") << u"my_pi"_s << false;
        QTest::newRow("an accent") << u"caf\u00e9"_s << false;
        QTest::newRow("a hyphen first") << u"-pi"_s << false;
        QTest::newRow("a hyphen last") << u"pi-"_s << false;
        QTest::newRow("a line's end") << u"pi\n"_s << false;
    }

    // As mfruitos-system takes them.
    void names()
    {
        QFETCH(QString, name);
        QFETCH(bool, good);
        QCOMPARE(ComputerLogic::nameProblem(name).isEmpty(), good);
    }

    void reads()
    {
        MockComputer files;
        ComputerInfo computer;
        computer.setRoot(files.root());
        QCOMPARE(computer.model(), u"Raspberry Pi 4 Model B Rev 1.5"_s);
        QCOMPARE(computer.memory(), u"4 GB"_s);
        QCOMPARE(computer.version(), u"0.1 (Acerola)"_s);
        QCOMPARE(computer.temperature(), u"48 \u00b0C"_s);
        // The kernel and the name it has now are the system's own.
        QCOMPARE(computer.kernel(), QSysInfo::kernelVersion());
        QCOMPARE(computer.hostName(), QSysInfo::machineHostName());
    }

    void temperatureFollows()
    {
        MockComputer files;
        ComputerInfo computer;
        computer.setRoot(files.root());
        QSignalSpy changed(&computer, &ComputerInfo::temperatureChanged);
        computer.refresh();
        QCOMPARE(changed.count(), 0);
        files.setTemperature(80500);
        computer.refresh();
        QCOMPARE(computer.temperature(), u"81 \u00b0C"_s);
        QCOMPARE(changed.count(), 1);
        files.setTemperature(-4600);
        computer.refresh();
        QCOMPARE(computer.temperature(), u"\u22125 \u00b0C"_s);
    }

    // Other sensors are there too, in any order: the processor's counts.
    void theProcessorsSensor()
    {
        MockComputer files;
        files.write(u"sys/class/thermal/thermal_zone0/type"_s, "rp1_adc\n");
        files.write(u"sys/class/thermal/thermal_zone0/temp"_s, "30000\n");
        files.write(u"sys/class/thermal/thermal_zone1/type"_s, "CPU-therm\n");
        files.write(u"sys/class/thermal/thermal_zone1/temp"_s, "55000\n");
        ComputerInfo computer;
        computer.setRoot(files.root());
        QCOMPARE(computer.temperature(), u"55 \u00b0C"_s);
        // None says it is the processor's: the first.
        files.write(u"sys/class/thermal/thermal_zone1/type"_s, "wifi\n");
        computer.setRoot(files.root());
        QCOMPARE(computer.temperature(), u"30 \u00b0C"_s);
        // It cannot be read just now, as some cannot when they sleep.
        files.write(u"sys/class/thermal/thermal_zone0/temp"_s, "\n");
        computer.refresh();
        QCOMPARE(computer.temperature(), QString());
    }

    // Not a Raspberry Pi, and no sensor: nothing, not a mistake.
    void whatIsNotThere()
    {
        MockComputer files;
        files.remove(u"proc/device-tree"_s);
        files.remove(u"sys"_s);
        ComputerInfo computer;
        computer.setRoot(files.root());
        QCOMPARE(computer.model(), QString());
        QCOMPARE(computer.temperature(), QString());
        QCOMPARE(computer.memory(), u"4 GB"_s);
    }
};

QTEST_GUILESS_MAIN(TestComputer)

#include "tst_computer.moc"
