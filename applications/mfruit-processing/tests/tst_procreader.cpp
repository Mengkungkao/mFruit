// Reading /proc and /sys, from a computer of the test's own.
#include "procreader.h"
#include "testcomputer.h"

#include <QTest>

using namespace Qt::StringLiterals;

class TestProcReader : public QObject
{
    Q_OBJECT

private:
    static ProcessSample find(const Snapshot &snapshot, int pid)
    {
        for (const ProcessSample &p : snapshot.processes) {
            if (p.pid == pid)
                return p;
        }
        return {};
    }

private Q_SLOTS:
    void readsAProcess()
    {
        TestComputer computer;
        computer.setProcess({.pid = 412, .name = u"NetworkManager"_s, .group = Groups::service(u"NetworkManager.service"_s),
                             .user = 30, .system = 12, .start = 2500, .resident = 3000, .shared = 1000});
        ProcReader reader(computer.root());
        const Snapshot snapshot = reader.read(true);
        QCOMPARE(snapshot.processes.size(), 1);
        const ProcessSample &p = snapshot.processes.first();
        QCOMPARE(p.pid, 412);
        QCOMPARE(p.name, u"NetworkManager"_s);
        QCOMPARE(p.group, u"/system.slice/NetworkManager.service"_s);
        QCOMPARE(p.ticks, 42u);
        QCOMPARE(p.start, 2500u);
        QVERIFY(!p.kernel);
        // What it has less what it could share.
        QCOMPARE(p.memory, 2000u * 4096u);
    }

    // A name can have spaces and brackets.
    void readsOddNames()
    {
        TestComputer computer;
        computer.setProcess({.pid = 9, .name = u"a) S 2 (b"_s, .group = u"/init.scope"_s, .user = 7});
        ProcReader reader(computer.root());
        const Snapshot snapshot = reader.read(true);
        QCOMPARE(snapshot.processes.size(), 1);
        QCOMPARE(snapshot.processes.first().name, u"a) S 2 (b"_s);
        QCOMPARE(snapshot.processes.first().ticks, 7u);
        QVERIFY(!snapshot.processes.first().kernel);
    }

    // The kernel keeps 15 letters of a name; the command line has the rest.
    void completesLongNames()
    {
        TestComputer computer;
        computer.setProcess({.pid = 20, .name = u"xdg-desktop-portal-wlr"_s, .group = u"/a.service"_s,
                             .commandLine = u"/usr/libexec/xdg-desktop-portal-wlr --verbose"_s});
        // Not its name: a script's interpreter.
        computer.setProcess({.pid = 21, .name = u"mfruitos-wifi-keepalive"_s, .group = u"/b.service"_s,
                             .commandLine = u"/usr/bin/python3 x"_s});
        ProcReader reader(computer.root());
        const Snapshot snapshot = reader.read(true);
        QCOMPARE(find(snapshot, 20).name, u"xdg-desktop-portal-wlr"_s);
        QCOMPARE(find(snapshot, 21).name, u"mfruitos-wifi-k"_s);
    }

    void knowsTheKernelsThreads()
    {
        TestComputer computer;
        computer.setProcess({.pid = 2, .name = u"kthreadd"_s, .group = u"/"_s, .parent = 0});
        computer.setProcess({.pid = 40, .name = u"kworker/0:1"_s, .group = u"/"_s, .parent = 2});
        computer.setProcess({.pid = 1, .name = u"systemd"_s, .group = u"/init.scope"_s, .parent = 0});
        ProcReader reader(computer.root());
        const Snapshot snapshot = reader.read(true);
        QVERIFY(find(snapshot, 2).kernel);
        QVERIFY(find(snapshot, 40).kernel);
        QVERIFY(!find(snapshot, 1).kernel);
    }

    void aPersonsProcessHasItsFairShare()
    {
        TestComputer computer;
        const QString group = Groups::personal(u"app-mfruit-vlc-1f.scope"_s);
        TestProcess vlc{.pid = 500, .name = u"vlc"_s, .group = group, .resident = 9000, .shared = 1000, .fair = 20000};
        computer.setProcess(vlc);
        ProcReader reader(computer.root());
        // It is new, so it is read without being told to.
        QCOMPARE(find(reader.read(false), 500).memory, 20000u * 1024u);

        // Then only when told to.
        vlc.fair = 30000;
        computer.setProcess(vlc);
        QCOMPARE(find(reader.read(false), 500).memory, 20000u * 1024u);
        QCOMPARE(find(reader.read(true), 500).memory, 30000u * 1024u);

        // Another process with the same number is new.
        vlc.fair = 5000;
        vlc.start = 7777;
        computer.setProcess(vlc);
        QCOMPARE(find(reader.read(false), 500).memory, 5000u * 1024u);
    }

    // Another person's, or one that hides it.
    void withoutTheFairShareItIsAnEstimate()
    {
        TestComputer computer;
        TestProcess other{.pid = 500, .name = u"vlc"_s, .group = Groups::personal(u"app-vlc.scope"_s, u"app.slice"_s, 1001),
                          .resident = 9000, .shared = 1000};
        computer.setProcess(other);
        ProcReader reader(computer.root());
        QCOMPARE(find(reader.read(true), 500).memory, 8000u * 4096u);
        other.resident = 10000;
        computer.setProcess(other);
        QCOMPARE(find(reader.read(false), 500).memory, 9000u * 4096u);
    }

    // One that ends while it is read is not there; nor is what is no process.
    void leavesOutWhatIsNotThere()
    {
        TestComputer computer;
        computer.setProcess({.pid = 5, .name = u"a"_s, .group = u"/a.service"_s});
        computer.write(u"proc/77/cmdline"_s, "");
        computer.write(u"proc/self/stat"_s, "5 (a) S 1");
        computer.write(u"proc/78/stat"_s, "78 (broken");
        ProcReader reader(computer.root());
        QCOMPARE(reader.read(true).processes.size(), 1);
        computer.endProcess(5);
        QCOMPARE(reader.read(true).processes.size(), 0);
    }

    void readsTheComputer()
    {
        TestComputer computer;
        computer.setTicks(100, 50, 800, 30);
        computer.setMemory(4000000, 3000000);
        computer.setUptime(4321.5);
        ProcReader reader(computer.root());
        const Snapshot snapshot = reader.read(true);
        QCOMPARE(snapshot.busyTicks, 150u);
        QCOMPARE(snapshot.allTicks, 980u);
        QCOMPARE(snapshot.cores, 4);
        QCOMPARE(snapshot.memoryTotal, 4000000u * 1024u);
        QCOMPARE(snapshot.memoryUsed, 1000000u * 1024u);
        QCOMPARE(snapshot.uptime, 4321.5);
    }

    // Not what goes to the computer itself, or round it a second time.
    void addsUpTheRealNetworks()
    {
        TestComputer computer;
        computer.setNetwork(u"eth0"_s, 1000, 200, true);
        computer.setNetwork(u"wlan0"_s, 30, 4, true);
        computer.setNetwork(u"docker0"_s, 7000, 7000, false);
        ProcReader reader(computer.root());
        const Snapshot snapshot = reader.read(true);
        QCOMPARE(snapshot.received, 1030u);
        QCOMPARE(snapshot.sent, 204u);
    }

    void readsTheProcessorsTemperature()
    {
        TestComputer computer;
        computer.setTemperature(0, u"gpu-thermal"_s, 40000);
        computer.setTemperature(1, u"cpu-thermal"_s, 52069);
        ProcReader reader(computer.root());
        const Snapshot snapshot = reader.read(true);
        QVERIFY(snapshot.temperature.has_value());
        QCOMPARE(*snapshot.temperature, 52.069);
    }

    void aComputerWithoutASensorHasNone()
    {
        TestComputer computer;
        ProcReader reader(computer.root());
        QVERIFY(!reader.read(true).temperature.has_value());
    }

    void anEmptyFolderIsNoFault()
    {
        QTemporaryDir empty;
        ProcReader reader(empty.path());
        const Snapshot snapshot = reader.read(true);
        QVERIFY(snapshot.processes.isEmpty());
        QCOMPARE(snapshot.allTicks, 0u);
        QCOMPARE(snapshot.memoryUsed, 0u);
    }
};

QTEST_GUILESS_MAIN(TestProcReader)
#include "tst_procreader.moc"
