// The program itself: what it opens, that there is one window, and that it
// finishes what was asked for when the window is closed. It is mfruit-store's
// main() with testprogram.cpp, on buses of the test's own with stand-ins for
// PackageKit and for the shell, which brings windows forward. Skipped without
// dbus-daemon.
#include "mockpackages.h"
#include "testbus.h"
#include "testcatalogue.h"

#include <QDBusConnection>
#include <QDBusConnectionInterface>
#include <QProcess>
#include <QTest>

#include <memory>

using namespace Qt::StringLiterals;

// The shell's ShowApp, as desktop/shell/src/shellservice.h has it.
class MockShell : public QObject
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.mfruitos.Shell")

public:
    QStringList shown;

public Q_SLOTS:
    Q_SCRIPTABLE bool ShowApp(const QString &id)
    {
        shown.append(id);
        return true;
    }
};

class TestProgram : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void initTestCase()
    {
        TestBus::isolate();
        TestCatalogue::isolate();
        if (!m_system.start() || !m_session.start())
            QSKIP(qPrintable(m_system.why() + m_session.why()));
        m_kit = std::make_unique<MockPackages>();
        QVERIFY(m_kit->start());
        m_bus = std::make_unique<QDBusConnection>(QDBusConnection::connectToBus(m_session.address(), u"test"_s));
        QVERIFY(m_bus->registerObject(u"/org/mfruitos/Shell"_s, &m_shell, QDBusConnection::ExportScriptableSlots));
        QVERIFY(m_bus->registerService(u"org.mfruitos.Shell"_s));
    }

    void cleanupTestCase()
    {
        m_kit.reset();
        m_bus.reset();
        QDBusConnection::disconnectFromBus(u"test"_s);
    }

    void init()
    {
        m_shell.shown.clear();
        m_kit->reset();
        m_kit->addPackage(u"vlc"_s, u"1:3.0.24-0+deb13u1"_s);
        m_kit->addPackage(u"thonny"_s, u"4.1.7-1"_s);
    }

    void cleanup()
    {
        if (m_bus)
            QTRY_VERIFY(!m_bus->interface()->isServiceRegistered(u"org.mfruitos.Store"_s).value());
    }

    void opensTheList()
    {
        const auto store = start({});
        QTRY_COMPARE_WITH_TIMEOUT(look(*store), u"window: shown mFruit Store"_s, 15000);
        quit(*store);
    }

    void opensAnAppOrASearch_data()
    {
        QTest::addColumn<QStringList>("arguments");
        QTest::addColumn<QString>("window");
        QTest::newRow("package") << QStringList{u"vlc"_s} << u"window: shown VLC"_s;
        QTest::newRow("ID") << QStringList{u"org.videolan.vlc"_s} << u"window: shown VLC"_s;
        QTest::newRow("words") << QStringList{u"music"_s, u"player"_s} << u"window: shown mFruit Store"_s;
    }
    void opensAnAppOrASearch()
    {
        QFETCH(QStringList, arguments);
        QFETCH(QString, window);
        const auto store = start(arguments);
        QTRY_COMPARE_WITH_TIMEOUT(look(*store), window, 15000);
        quit(*store);
    }

    // The second start hands over its app, and ends.
    void aSecondStartOpensItsAppInTheFirst()
    {
        const auto first = start({});
        QTRY_COMPARE_WITH_TIMEOUT(look(*first), u"window: shown mFruit Store"_s, 15000);
        const auto second = start({u"thonny"_s});
        QTRY_COMPARE_WITH_TIMEOUT(second->state(), QProcess::NotRunning, 15000);
        QCOMPARE(second->exitCode(), 0);
        QTRY_COMPARE(look(*first), u"window: shown Thonny"_s);
        QTRY_COMPARE(m_shell.shown, QStringList{u"org.mfruitos.Store.desktop"_s});
        quit(*first);
    }

    void closedItEnds()
    {
        const auto store = start({u"vlc"_s});
        QTRY_COMPARE_WITH_TIMEOUT(look(*store), u"window: shown VLC"_s, 15000);
        store->write("close\n");
        QTRY_COMPARE_WITH_TIMEOUT(store->state(), QProcess::NotRunning, 5000);
        QCOMPARE(store->exitCode(), 0);
    }

    // It installs with the window closed, and then ends.
    void closedWhileItWorksItFinishesFirst()
    {
        const auto store = installing();
        store->write("close\n");
        QTRY_COMPARE(look(*store), u"window: hidden VLC"_s);
        QTest::qWait(300);
        QCOMPARE(store->state(), QProcess::Running);
        QCOMPARE(m_kit->installed(u"vlc"_s), QString());
        m_kit->finish();
        QTRY_COMPARE_WITH_TIMEOUT(store->state(), QProcess::NotRunning, 5000);
        QCOMPARE(store->exitCode(), 0);
        QCOMPARE(m_kit->installed(u"vlc"_s), u"1:3.0.24-0+deb13u1"_s);
        QVERIFY(!m_kit->calls().contains(u"Cancel"_s));
    }

    // Updating everything is finished too.
    void closedWhileItUpdatesAllItFinishesFirst()
    {
        m_kit->setInstalled(u"thonny"_s, u"4.0"_s);
        m_kit->setInstalled(u"bash"_s, u"5.1"_s);
        m_kit->addPackage(u"bash"_s, u"5.2"_s);
        m_kit->hold(u"UpdatePackages"_s);
        const auto store = start({});
        press(*store, "nav-updates");
        QTRY_VERIFY_WITH_TIMEOUT(m_kit->calls().contains(u"simulate UpdatePackages bash thonny"_s), 15000);
        QTRY_VERIFY_WITH_TIMEOUT((ask(*store, "press updateAll"), m_kit->holding()), 15000);
        store->write("close\n");
        QTRY_COMPARE(look(*store), u"window: hidden mFruit Store"_s);
        QTest::qWait(300);
        QCOMPARE(store->state(), QProcess::Running);
        m_kit->finish();
        QTRY_COMPARE_WITH_TIMEOUT(store->state(), QProcess::NotRunning, 5000);
        QCOMPARE(m_kit->installed(u"thonny"_s), u"4.1.7-1"_s);
        QCOMPARE(m_kit->installed(u"bash"_s), u"5.2"_s);
        QVERIFY(!m_kit->calls().contains(u"Cancel"_s));
    }

    // So does one that waits for another installation.
    void closedWhileItWaitsItGoesOn()
    {
        m_kit->fail(u"InstallPackages"_s, 26,
                   u"E: Could not get lock /var/lib/dpkg/lock-frontend. It is held by process 9 (apt)\n"_s);
        const auto store = start({u"vlc"_s});
        press(*store, "getButton");
        QTRY_VERIFY_WITH_TIMEOUT(m_kit->actions().size() >= 2, 15000);
        store->write("close\n");
        QTRY_COMPARE(look(*store), u"window: hidden VLC"_s);
        m_kit->fail(u"InstallPackages"_s, 0);
        QTRY_COMPARE_WITH_TIMEOUT(store->state(), QProcess::NotRunning, 5000);
        QCOMPARE(m_kit->installed(u"vlc"_s), u"1:3.0.24-0+deb13u1"_s);
    }

    // Opened meanwhile, the same window comes back, and stays.
    void openedAgainWhileItWorks()
    {
        const auto store = installing();
        store->write("close\n");
        QTRY_COMPARE(look(*store), u"window: hidden VLC"_s);
        const auto second = start({});
        QTRY_COMPARE_WITH_TIMEOUT(second->state(), QProcess::NotRunning, 15000);
        QCOMPARE(second->exitCode(), 0);
        QTRY_COMPARE(look(*store), u"window: shown VLC"_s);
        m_kit->finish();
        QTRY_COMPARE(m_kit->installed(u"vlc"_s), u"1:3.0.24-0+deb13u1"_s);
        QTest::qWait(300);
        QCOMPARE(look(*store), u"window: shown VLC"_s);
        quit(*store);
    }

private:
    // mFruit Store, off screen and away from the computer's own services.
    std::unique_ptr<QProcess> start(const QStringList &arguments)
    {
        QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
        for (const QString &name : {u"WAYLAND_DISPLAY"_s, u"DISPLAY"_s, u"XDG_ACTIVATION_TOKEN"_s})
            env.remove(name);
        env.insert(u"MFRUIT_TEST_FOLDER"_s, TestCatalogue::path());
        env.insert(u"MFRUIT_ICON_THEME"_s, u"none"_s);
        env.insert(u"GSETTINGS_BACKEND"_s, u"memory"_s);
        env.insert(u"QT_QPA_PLATFORM"_s, u"offscreen"_s);
        env.insert(u"QT_QUICK_BACKEND"_s, u"software"_s);
        auto process = std::make_unique<QProcess>();
        process->setProcessEnvironment(env);
        process->setProcessChannelMode(QProcess::ForwardedErrorChannel);
        process->start(QStringLiteral(STORE_PROGRAM), arguments);
        process->waitForStarted();
        return process;
    }

    // The last line it answers a command with, or "".
    QString ask(QProcess &process, const QByteArray &command)
    {
        process.readAllStandardOutput();
        process.write(command + '\n');
        QByteArray answer;
        const bool answered = QTest::qWaitFor([&] {
            answer += process.readAllStandardOutput();
            return answer.endsWith('\n') || process.state() == QProcess::NotRunning;
        }, 1000);
        if (!answered)
            return {};
        return QString::fromUtf8(answer).trimmed().section(u'\n', -1);
    }

    QString look(QProcess &process) { return ask(process, "look"); }

    void press(QProcess &process, const QByteArray &button)
    {
        QTRY_COMPARE_WITH_TIMEOUT(ask(process, "press " + button), u"pressed"_s, 15000);
    }

    // mFruit Store, in the middle of installing VLC.
    std::unique_ptr<QProcess> installing()
    {
        m_kit->hold(u"InstallPackages"_s);
        auto store = start({u"vlc"_s});
        press(*store, "getButton");
        [this] { QTRY_VERIFY_WITH_TIMEOUT(m_kit->holding(), 15000); }();
        m_kit->step(9, 40, false, u"vlc"_s);
        return store;
    }

    void quit(QProcess &process)
    {
        process.terminate();
        if (!process.waitForFinished(5000))
            process.kill();
        process.waitForFinished(1000);
    }

    TestBus m_system{TestBus::System};
    TestBus m_session{TestBus::Session};
    std::unique_ptr<MockPackages> m_kit;
    MockShell m_shell;
    std::unique_ptr<QDBusConnection> m_bus;
};

QTEST_GUILESS_MAIN(TestProgram)
#include "tst_program.moc"
