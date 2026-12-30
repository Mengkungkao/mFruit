// Adding processes up to apps, services, the desktop and the kernel.
#include "tally.h"
#include "testcomputer.h"

#include <QTest>

using namespace Qt::StringLiterals;

namespace {

Directory directory()
{
    Directory d;
    d.me = 1000;
    d.people.insert(1001, u"Anna"_s);
    const auto app = [&d](const QString &id, const QString &name, const QString &icon, bool terminal = false) {
        d.apps.insert(id, {id, name, icon, terminal});
    };
    app(u"chromium.desktop"_s, u"Chromium"_s, u"chromium"_s);
    app(u"org.thonny.Thonny.desktop"_s, u"Thonny"_s, u"thonny"_s);
    app(u"rustdesk.desktop"_s, u"RustDesk"_s, u"rustdesk"_s);
    app(u"zutty.desktop"_s, u"Command"_s, u"zutty"_s);
    app(u"vim.desktop"_s, u"Vim"_s, u"gvim"_s, true);
    d.systemUnits.insert(u"ntpsec.service"_s, u"Network Time Service"_s);
    d.systemUnits.insert(u"wpa_supplicant.service"_s, u"WPA supplicant"_s);
    d.personalUnits.insert(u"mfruit-gpio-test.service"_s, u"[systemd-run] /usr/bin/mfruit-gpio"_s);
    return d;
}

ProcessSample process(int pid, const QString &name, const QString &group, quint64 ticks = 0, quint64 memory = 0,
                      quint64 start = 100)
{
    ProcessSample p;
    p.pid = pid;
    p.name = name;
    p.group = group;
    p.ticks = ticks;
    p.memory = memory;
    p.start = start;
    return p;
}

Snapshot look(const QList<ProcessSample> &processes, quint64 allTicks = 0, double uptime = 1000)
{
    Snapshot s;
    s.processes = processes;
    s.allTicks = allTicks;
    s.uptime = uptime;
    return s;
}

const Entry *named(const QList<Entry> &entries, const QString &name, const QString &who = {})
{
    for (const Entry &e : entries) {
        if (e.name == name && (who.isEmpty() || e.who == who))
            return &e;
    }
    return nullptr;
}

const QString chromium = Groups::personal(u"app-mfruit-chromium-1f.scope"_s);

} // namespace

class TestTally : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    // One line, however many processes.
    void anAppIsOneEntry()
    {
        Tally tally;
        const auto entries = tally.add(look({process(10, u"chromium"_s, chromium, 0, 100, 5000),
                                             process(11, u"chromium"_s, chromium, 0, 50, 6000),
                                             process(12, u"chromium"_s, chromium, 0, 7, 6000)}),
                                       directory());
        QCOMPARE(entries.size(), 1);
        const Entry &e = entries.first();
        QCOMPARE(e.name, u"Chromium"_s);
        QCOMPARE(e.icon, u"chromium"_s);
        QCOMPARE(e.kind, Entry::App);
        QCOMPARE(e.who, u"You"_s);
        QCOMPARE(e.appId, u"chromium.desktop"_s);
        QCOMPARE(e.memory, 157u);
        QCOMPARE(e.processes.size(), 3);
        QVERIFY(e.canQuit);
        QCOMPARE(e.units, QStringList{u"app-mfruit-chromium-1f.scope"_s});
        // Since its first process: 1000 seconds less 5000 ticks.
        QCOMPARE(e.running, 1000.0 - 5000.0 / 100.0);
    }

    // Started twice, it is one app still.
    void anAppStartedTwiceIsOneEntry()
    {
        Tally tally;
        const auto entries = tally.add(
            look({process(10, u"chromium"_s, chromium),
                  process(20, u"chromium"_s, Groups::personal(u"app-mfruit-chromium@2a.service"_s))}), directory());
        QCOMPARE(entries.size(), 1);
        QCOMPARE(entries.first().units,
                 (QStringList{u"app-mfruit-chromium-1f.scope"_s, u"app-mfruit-chromium@2a.service"_s}));
    }

    // What a program in the terminal starts is the terminal's.
    void whatRunsInTheTerminalIsTheTerminals()
    {
        Tally tally;
        const QString command = Groups::personal(u"app-mfruit-zutty-33.scope"_s);
        const auto entries = tally.add(look({process(5, u"zutty"_s, command), process(6, u"bash"_s, command),
                                             process(7, u"sudo"_s, command)}), directory());
        QCOMPARE(entries.size(), 1);
        QCOMPARE(entries.first().name, u"Command"_s);
    }

    void anotherPersonsAppCannotBeQuit()
    {
        Tally tally;
        const auto entries = tally.add(
            look({process(10, u"chromium"_s, chromium),
                  process(30, u"chromium"_s, Groups::personal(u"app-mfruit-chromium-9.scope"_s, u"app.slice"_s, 1001))}),
            directory());
        QCOMPARE(entries.size(), 2);
        const Entry *annas = named(entries, u"Chromium"_s, u"Anna"_s);
        QVERIFY(annas != nullptr);
        QVERIFY(!annas->canQuit);
        QVERIFY(annas->units.isEmpty());
        QVERIFY(named(entries, u"Chromium"_s, u"You"_s)->canQuit);
    }

    // rustdesk.service is RustDesk's: an app, but the system's.
    void aServiceOfAnAppIsAmongTheApps()
    {
        Tally tally;
        const auto entries = tally.add(look({process(10, u"rustdesk"_s, Groups::service(u"rustdesk.service"_s))}),
                                       directory());
        QCOMPARE(entries.size(), 1);
        const Entry &e = entries.first();
        QCOMPARE(e.kind, Entry::App);
        QCOMPARE(e.name, u"RustDesk"_s);
        QCOMPARE(e.icon, u"rustdesk"_s);
        QCOMPARE(e.who, u"System"_s);
        QVERIFY(!e.canQuit);
    }

    void aServiceHasAPlainName()
    {
        Tally tally;
        const auto entries = tally.add(
            look({process(10, u"wpa_supplicant"_s, Groups::service(u"wpa_supplicant.service"_s)),
                  process(11, u"ntpd"_s, Groups::service(u"ntpsec.service"_s)),
                  process(12, u"mfruit-gpio"_s, Groups::personal(u"mfruit-gpio-test.service"_s)),
                  process(13, u"oddd"_s, Groups::service(u"odd.service"_s))}), directory());
        QCOMPARE(entries.size(), 4);
        const Entry *wifi = named(entries, u"Wi-Fi"_s);
        QVERIFY(wifi != nullptr);
        QCOMPARE(wifi->kind, Entry::Background);
        QCOMPARE(wifi->glyph, u"wifi"_s);
        QCOMPARE(wifi->who, u"System"_s);
        QCOMPARE(wifi->about, u"WPA supplicant"_s);
        QVERIFY(!wifi->canQuit);
        // Not in the list: systemd's description.
        QVERIFY(named(entries, u"Network Time Service"_s) != nullptr);
        QVERIFY(named(entries, u"Network Time Service"_s)->about.isEmpty());
        // Plain, and not a letter as an app without an icon has.
        QCOMPARE(named(entries, u"Network Time Service"_s)->glyph, u"chip"_s);
        // One that says nothing: the program's name.
        QVERIFY(named(entries, u"mfruit-gpio"_s, u"You"_s) != nullptr);
        QVERIFY(!named(entries, u"mfruit-gpio"_s)->canQuit);
        // Not known yet: the unit's name, and it is asked for.
        QVERIFY(named(entries, u"odd"_s) != nullptr);
        QCOMPARE(tally.unknownSystemUnits(), QSet<QString>{u"odd.service"_s});
    }

    void theDesktopAndLogins()
    {
        Tally tally;
        const auto entries = tally.add(
            look({process(10, u"greetd"_s, Groups::login(74)), process(11, u"labwc"_s, Groups::login(74)),
                  process(20, u"sshd-session"_s, Groups::login(157)), process(21, u"bash"_s, Groups::login(157)),
                  process(30, u"login"_s, Groups::login(3, 1001)),
                  process(40, u"systemd"_s, Groups::personal(u"init.scope"_s, u"."_s).remove(u"/."_s)),
                  process(1, u"systemd"_s, u"/init.scope"_s)}), directory());
        QCOMPARE(entries.size(), 5);
        QVERIFY(named(entries, u"Window Manager"_s, u"You"_s) != nullptr);
        QVERIFY(!named(entries, u"Window Manager"_s)->canQuit);
        QVERIFY(named(entries, u"Remote Login"_s, u"You"_s) != nullptr);
        QVERIFY(named(entries, u"Text Login"_s, u"Anna"_s) != nullptr);
        QVERIFY(named(entries, u"Session Manager"_s, u"You"_s) != nullptr);
        QVERIFY(named(entries, u"System Manager"_s, u"System"_s) != nullptr);
        QVERIFY(tally.unknownSystemUnits().isEmpty());
        QVERIFY(tally.unknownPersonalUnits().isEmpty());
    }

    void theKernelIsOneEntry()
    {
        Tally tally;
        ProcessSample a = process(2, u"kthreadd"_s, u"/"_s);
        ProcessSample b = process(30, u"kworker"_s, u"/"_s);
        a.kernel = b.kernel = true;
        const auto entries = tally.add(look({a, b}), directory());
        QCOMPARE(entries.size(), 1);
        QCOMPARE(entries.first().name, u"Linux Kernel"_s);
        QCOMPARE(entries.first().who, u"System"_s);
        QCOMPARE(entries.first().kind, Entry::Background);
        QCOMPARE(entries.first().processes.size(), 2);
    }

    // An app whose desktop file mfruitos-core does not know, or not yet.
    void anUnknownAppHasTheNameInItsUnit()
    {
        Tally tally;
        const auto entries = tally.add(
            look({process(10, u"foo"_s, Groups::personal(u"app-mfruit-org.example.Foo-1f.scope"_s))}), directory());
        QCOMPARE(entries.size(), 1);
        QCOMPARE(entries.first().name, u"Foo"_s);
        QCOMPARE(entries.first().kind, Entry::App);
        QVERIFY(entries.first().canQuit);
        QCOMPARE(tally.unknownApps(), QSet<QString>{u"org.example.Foo.desktop"_s});
    }

    // The share of the whole computer: the entries add up to its use.
    void theProcessorIsAShareOfTheComputer()
    {
        Tally tally;
        const QString thonny = Groups::personal(u"app-mfruit-org.thonny.Thonny@1.service"_s);
        auto entries = tally.add(look({process(10, u"chromium"_s, chromium, 1000), process(11, u"chromium"_s, chromium, 500),
                                       process(20, u"thonny"_s, thonny, 40)}, 100000), directory());
        QVERIFY(!tally.primed());
        QCOMPARE(named(entries, u"Chromium"_s)->cpu, 0.0);

        // Two seconds of four cores: 800 ticks.
        entries = tally.add(look({process(10, u"chromium"_s, chromium, 1100), process(11, u"chromium"_s, chromium, 600),
                                  process(20, u"thonny"_s, thonny, 48)}, 100800), directory());
        QVERIFY(tally.primed());
        QCOMPARE(named(entries, u"Chromium"_s)->cpu, 25.0);
        QCOMPARE(named(entries, u"Chromium"_s)->processes.first().cpu, 12.5);
        QCOMPARE(named(entries, u"Thonny"_s)->cpu, 1.0);

        // Half of the way to what it is now.
        entries = tally.add(look({process(10, u"chromium"_s, chromium, 1100), process(11, u"chromium"_s, chromium, 600),
                                  process(20, u"thonny"_s, thonny, 72)}, 101600), directory());
        QCOMPARE(named(entries, u"Chromium"_s)->cpu, 12.5);
        QCOMPARE(named(entries, u"Thonny"_s)->cpu, 2.0);
    }

    // All that a new process used was since the last look.
    void aNewProcessCountsFromItsStart()
    {
        Tally tally;
        tally.add(look({process(10, u"chromium"_s, chromium, 1000)}, 100000), directory());
        const auto entries = tally.add(look({process(10, u"chromium"_s, chromium, 1000),
                                             process(12, u"chromium"_s, chromium, 80, 0, 99950)}, 100800), directory());
        QCOMPARE(entries.first().cpu, 10.0);
    }

    // A number that is used again is another process, not one that went back.
    void aNumberUsedAgainIsAnotherProcess()
    {
        Tally tally;
        tally.add(look({process(10, u"chromium"_s, chromium, 5000, 0, 100)}, 100000), directory());
        const auto entries = tally.add(look({process(10, u"chromium"_s, chromium, 8, 0, 99990)}, 100800), directory());
        QCOMPARE(entries.first().cpu, 1.0);
    }

    // After a pause the share since the last look says nothing about now.
    void aPauseStartsAgain()
    {
        Tally tally;
        tally.add(look({process(10, u"chromium"_s, chromium, 0)}, 100000), directory());
        tally.reset();
        const auto entries = tally.add(look({process(10, u"chromium"_s, chromium, 900)}, 900000), directory());
        QVERIFY(!tally.primed());
        QCOMPARE(entries.first().cpu, 0.0);
    }

    void whatHappenedBetweenTwoLooks()
    {
        Snapshot before;
        before.uptime = 100;
        before.busyTicks = 500;
        before.allTicks = 10000;
        before.received = 1000;
        before.sent = 9000;
        Snapshot now = before;
        now.uptime = 102;
        now.busyTicks = 900;
        now.allTicks = 10800;
        now.received = 2401000;
        now.sent = 81000;
        const Change change = changeBetween(before, now);
        QCOMPARE(change.seconds, 2.0);
        QCOMPARE(change.processor, 50.0);
        QCOMPARE(change.received, 1200000.0);
        QCOMPARE(change.sent, 36000.0);

        // An adapter that was plugged in again counts from nothing.
        now.received = 10;
        QCOMPARE(changeBetween(before, now).received, 0.0);
        // The same look twice.
        QCOMPARE(changeBetween(now, now).processor, 0.0);
        QCOMPARE(changeBetween(now, now).sent, 0.0);
    }

    void namesPeople()
    {
        const Directory d = directory();
        QCOMPARE(d.who(1000), u"You"_s);
        QCOMPARE(d.who(1001), u"Anna"_s);
        QCOMPARE(d.who(-1), u"System"_s);
        // The accounts of services, such as the login screen's.
        QCOMPARE(d.who(990), u"System"_s);
        // Somebody the list does not have.
        QCOMPARE(d.who(1234), u"Person 1234"_s);
        // The first one is always there, and no person.
        QCOMPARE(Directory::nameOf(0), QString());
    }
};

QTEST_GUILESS_MAIN(TestTally)
#include "tst_tally.moc"
