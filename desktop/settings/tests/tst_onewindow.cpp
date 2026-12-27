// Only one Settings window: the program itself, started more than once on a
// session bus of the test's own, with a stand-in for the shell, which brings
// windows forward. Skipped without dbus-daemon.
#include "listening.h"

#include <QDBusConnection>
#include <QDBusConnectionInterface>
#include <QDBusMessage>
#include <QProcess>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QTest>

#include <algorithm>
#include <csignal>
#include <memory>
#include <vector>

using namespace Qt::StringLiterals;

namespace {
const QString settingsName = u"org.mfruitos.Settings"_s;
const QString shellName = u"org.mfruitos.Shell"_s;
const char *busConfig =
    "<busconfig>"
    "<type>session</type>"
    "<listen>unix:path=%1</listen>"
    "<auth>EXTERNAL</auth>"
    "<policy context='default'><allow user='*'/><allow own='*'/>"
    "<allow send_destination='*' eavesdrop='true'/><allow eavesdrop='true'/></policy>"
    "</busconfig>";
} // namespace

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

class TestOneWindow : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void initTestCase()
    {
        const QString daemon = QStandardPaths::findExecutable(u"dbus-daemon"_s);
        if (daemon.isEmpty())
            QSKIP("dbus-daemon is not installed");
        QVERIFY(m_dir.isValid());
        const QString socket = m_dir.filePath(u"bus"_s);
        QFile config(m_dir.filePath(u"bus.conf"_s));
        QVERIFY(config.open(QIODevice::WriteOnly));
        config.write(QString::fromUtf8(busConfig).arg(socket).toUtf8());
        config.close();
        m_daemon.start(daemon, {u"--nofork"_s, u"--config-file="_s + config.fileName()});
        QVERIFY(m_daemon.waitForStarted());
        QVERIFY(waitForListening(socket));
        m_address = u"unix:path="_s + socket;
        m_bus = std::make_unique<QDBusConnection>(QDBusConnection::connectToBus(m_address, u"test"_s));
        QVERIFY(m_bus->isConnected());
    }

    void cleanupTestCase()
    {
        m_bus.reset();
        QDBusConnection::disconnectFromBus(u"test"_s);
        if (m_daemon.state() != QProcess::NotRunning) {
            m_daemon.terminate();
            m_daemon.waitForFinished(3000);
        }
    }

    void init()
    {
        m_shell.shown.clear();
        QVERIFY(m_bus->registerObject(u"/org/mfruitos/Shell"_s, &m_shell, QDBusConnection::ExportScriptableSlots));
        QVERIFY(m_bus->registerService(shellName));
    }

    void cleanup()
    {
        m_bus->unregisterService(shellName);
        m_bus->unregisterObject(u"/org/mfruitos/Shell"_s);
        QTRY_VERIFY(!owned());
    }

    // The second start brings the first's window forward and ends.
    void aSecondStartShowsTheFirst()
    {
        const auto first = start({});
        QTRY_VERIFY_WITH_TIMEOUT(owned(), 15000);
        QVERIFY(m_shell.shown.isEmpty());

        const auto second = start({});
        QTRY_COMPARE_WITH_TIMEOUT(second->state(), QProcess::NotRunning, 15000);
        QCOMPARE(second->exitCode(), 0);
        QCOMPARE(first->state(), QProcess::Running);
        QTRY_COMPARE(m_shell.shown, QStringList{u"org.mfruitos.Settings.desktop"_s});
        // It stays on the page it was on.
        QVERIFY2(!output(*first).contains("showing"), m_output.constData());
        quit(*first);
    }

    // With a page, the first goes there.
    void aSecondStartOpensItsPageInTheFirst()
    {
        const auto first = start({u"about"_s});
        QTRY_VERIFY_WITH_TIMEOUT(output(*first).contains("showing about"), 15000);

        const auto second = start({u"raspberry-pi/i2c"_s});
        QTRY_COMPARE_WITH_TIMEOUT(second->state(), QProcess::NotRunning, 15000);
        QCOMPARE(second->exitCode(), 0);
        QTRY_VERIFY2(output(*first).contains("showing raspberry-pi at i2c"), m_output.constData());
        QTRY_COMPARE(m_shell.shown.size(), 1);
        quit(*first);
    }

    // Started twice at once, as with a double tap: still one.
    void startedTogetherOneStays()
    {
        std::vector<std::unique_ptr<QProcess>> all;
        for (int i = 0; i < 4; ++i)
            all.push_back(start({}));
        const auto running = [&all] {
            return std::count_if(all.begin(), all.end(),
                                 [](const auto &p) { return p->state() == QProcess::Running; });
        };
        QTRY_COMPARE_WITH_TIMEOUT(running(), 1, 30000);
        QTest::qWait(500);
        QCOMPARE(running(), 1);
        for (const auto &process : all) {
            if (process->state() == QProcess::Running)
                quit(*process);
            else
                QCOMPARE(process->exitCode(), 0);
        }
    }

    // Closed, the next start opens a window again.
    void opensAgainAfterItWasClosed()
    {
        for (int i = 0; i < 2; ++i) {
            const auto process = start({u"about"_s});
            QTRY_VERIFY_WITH_TIMEOUT(output(*process).contains("showing about"), 15000);
            quit(*process);
            QTRY_VERIFY(!owned());
        }
        QVERIFY(m_shell.shown.isEmpty());
    }

    // One that hangs: no second window, and it says why.
    void saysSoWhenTheFirstDoesNotAnswer()
    {
        const auto first = start({});
        QTRY_VERIFY_WITH_TIMEOUT(owned(), 15000);
        ::kill(pid_t(first->processId()), SIGSTOP);
        const auto second = start({});
        const bool ended = QTest::qWaitFor([&second] { return second->state() == QProcess::NotRunning; }, 15000);
        ::kill(pid_t(first->processId()), SIGCONT);
        QVERIFY(ended);
        QCOMPARE(second->exitCode(), 1);
        QVERIFY2(output(*second).contains("does not answer"), m_output.constData());
        quit(*first);
    }

    // Without a session bus there is nobody to ask: it opens.
    void opensWithoutASessionBus()
    {
        const auto process = start({u"about"_s}, {{u"DBUS_SESSION_BUS_ADDRESS"_s, u"unix:path=/nonexistent/bus"_s}});
        QTRY_VERIFY_WITH_TIMEOUT(output(*process).contains("showing about"), 15000);
        QCOMPARE(process->state(), QProcess::Running);
        quit(*process);
    }

private:
    bool owned() const { return m_bus->interface()->isServiceRegistered(settingsName).value(); }

    // Settings, off screen and away from the computer's own services.
    std::unique_ptr<QProcess> start(const QStringList &arguments, const QMap<QString, QString> &extra = {})
    {
        QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
        for (const QString &name : {u"WAYLAND_DISPLAY"_s, u"DISPLAY"_s, u"XDG_ACTIVATION_TOKEN"_s})
            env.remove(name);
        env.insert(u"DBUS_SESSION_BUS_ADDRESS"_s, m_address);
        env.insert(u"DBUS_SYSTEM_BUS_ADDRESS"_s, u"unix:path=/nonexistent/mfruit-settings-test-bus"_s);
        env.insert(u"PULSE_SERVER"_s, u"unix:/nonexistent/pulse"_s);
        env.insert(u"GSETTINGS_BACKEND"_s, u"memory"_s);
        env.insert(u"XDG_CONFIG_HOME"_s, m_dir.path());
        env.insert(u"XDG_DATA_HOME"_s, m_dir.path());
        env.insert(u"QT_QPA_PLATFORM"_s, u"offscreen"_s);
        env.insert(u"QT_QUICK_BACKEND"_s, u"software"_s);
        env.insert(u"QT_LOGGING_RULES"_s, u"mfruit.settings.debug=true"_s);
        env.insert(u"QT_FORCE_STDERR_LOGGING"_s, u"1"_s);
        for (auto it = extra.cbegin(); it != extra.cend(); ++it)
            env.insert(it.key(), it.value());
        auto process = std::make_unique<QProcess>();
        process->setProcessEnvironment(env);
        process->setProcessChannelMode(QProcess::MergedChannels);
        process->start(QStringLiteral(SETTINGS_PROGRAM), arguments);
        process->waitForStarted();
        return process;
    }

    // What it has said so far.
    QByteArray output(QProcess &process)
    {
        QByteArray all = process.property("said").toByteArray() + process.readAll();
        process.setProperty("said", all);
        m_output = all;
        return all;
    }

    void quit(QProcess &process)
    {
        process.terminate();
        if (!process.waitForFinished(5000))
            process.kill();
        process.waitForFinished(1000);
    }

    QTemporaryDir m_dir;
    QProcess m_daemon;
    QString m_address;
    QByteArray m_output;
    std::unique_ptr<QDBusConnection> m_bus;
    MockShell m_shell;
};

QTEST_GUILESS_MAIN(TestOneWindow)
#include "tst_onewindow.moc"
