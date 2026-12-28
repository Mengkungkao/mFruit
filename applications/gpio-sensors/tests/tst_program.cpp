// The program itself, with the real helper on GPIO Zero's mock pins: the page
// it opens, that there is one window, and that the helper goes, and the pins
// with it, however the program ends. It is mfruit-gpio's main() with
// testprogram.cpp, on a bus of the test's own. Skipped without dbus-daemon,
// and where Python has no GPIO Zero.
#include "standins.h"
#include "testbus.h"

#include <QFile>
#include <QProcess>
#include <QTemporaryDir>
#include <QTest>

#include <csignal>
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
        if (!m_session.start())
            QSKIP(qPrintable(m_session.why()));
        const QString python = qEnvironmentVariable("MFRUIT_TEST_PYTHON", u"/usr/bin/python3"_s);
        if (QProcess::execute(python, {u"-c"_s, u"import gpiozero, smbus2, bme280"_s}) != 0)
            QSKIP("needs GPIO Zero, smbus2 and bme280");
        QVERIFY(m_board.start());
        QDBusConnection bus = QDBusConnection::connectToBus(m_session.address(), u"test"_s);
        QVERIFY(bus.registerObject(u"/org/mfruitos/Shell"_s, &m_shell, QDBusConnection::ExportScriptableSlots));
        QVERIFY(bus.registerService(u"org.mfruitos.Shell"_s));
        QFile tool(m_folder.filePath(u"pinctrl"_s));
        QVERIFY(tool.open(QIODevice::WriteOnly));
        tool.write("#!/bin/sh\necho '17: ip    pd | lo // GPIO17 = input'\n");
        tool.setPermissions(QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
    }

    void opensAPage_data()
    {
        QTest::addColumn<QStringList>("arguments");
        QTest::addColumn<QString>("page");
        QTest::newRow("none") << QStringList() << u"pins"_s;
        QTest::newRow("sensors") << QStringList{u"sensors"_s} << u"sensors"_s;
    }
    void opensAPage()
    {
        QFETCH(QStringList, arguments);
        QFETCH(QString, page);
        const auto gpio = start(arguments);
        ready(*gpio, page);
        // Closed, it ends, and the helper before it.
        const qint64 helper = helperOf(*gpio);
        gpio->write("close\n");
        QTRY_COMPARE_WITH_TIMEOUT(gpio->state(), QProcess::NotRunning, 5000);
        QCOMPARE(gpio->exitCode(), 0);
        QVERIFY(!runs(helper));
    }

    void aPageThereIsNot()
    {
        const auto gpio = start({u"nonsense"_s});
        QTRY_COMPARE_WITH_TIMEOUT(gpio->state(), QProcess::NotRunning, 5000);
        QCOMPARE(gpio->exitCode(), 2);
    }

    void aSecondStartOpensItsPageInTheFirst()
    {
        const auto first = start({});
        ready(*first, u"pins"_s);
        const auto second = start({u"sensors"_s});
        QTRY_COMPARE_WITH_TIMEOUT(second->state(), QProcess::NotRunning, 15000);
        QCOMPARE(second->exitCode(), 0);
        QTRY_VERIFY(look(*first).startsWith(u"sensors "_s));
        QTRY_COMPARE(m_shell.shown, QStringList{u"org.mfruitos.Gpio.desktop"_s});
        first->terminate();
        first->waitForFinished(5000);
    }

    // Killed with a pin on: the helper hears that nobody is there any more.
    void killedItTakesTheHelperAlong()
    {
        const auto gpio = start({});
        ready(*gpio, u"pins"_s);
        gpio->write("output 17\n");
        QTRY_VERIFY(look(*gpio).contains(u"[17]"_s));
        const qint64 helper = helperOf(*gpio);
        QVERIFY(runs(helper));
        gpio->kill();
        QVERIFY(gpio->waitForFinished(5000));
        QTRY_VERIFY(!runs(helper));
    }

    // The helper is killed: there is another, and the pin is not on any more.
    void aHelperThatIsKilledComesBack()
    {
        const auto gpio = start({});
        ready(*gpio, u"pins"_s);
        gpio->write("output 17\n");
        QTRY_VERIFY(look(*gpio).contains(u"[17]"_s));
        const qint64 helper = helperOf(*gpio);
        ::kill(pid_t(helper), SIGKILL);
        QTRY_VERIFY_WITH_TIMEOUT(look(*gpio).startsWith(u"pins 1 [] "_s) && helperOf(*gpio) != helper, 20000);
        gpio->terminate();
        gpio->waitForFinished(5000);
    }

private:
    std::unique_ptr<QProcess> start(const QStringList &arguments)
    {
        QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
        for (const QString &name : {u"WAYLAND_DISPLAY"_s, u"DISPLAY"_s, u"XDG_ACTIVATION_TOKEN"_s})
            env.remove(name);
        env.insert(u"MFRUIT_TEST_HELPER"_s, QStringLiteral(HELPER));
        env.insert(u"MFRUIT_GPIO_TOOLS"_s, m_folder.path());
        env.insert(u"GPIOZERO_PIN_FACTORY"_s, u"mock"_s);
        env.insert(u"PYTHONDONTWRITEBYTECODE"_s, u"1"_s);
        env.insert(u"XDG_RUNTIME_DIR"_s, m_folder.path());
        env.insert(u"GSETTINGS_BACKEND"_s, u"memory"_s);
        env.insert(u"QT_QPA_PLATFORM"_s, u"offscreen"_s);
        env.insert(u"QT_QUICK_BACKEND"_s, u"software"_s);
        auto process = std::make_unique<QProcess>();
        process->setProcessEnvironment(env);
        process->setProcessChannelMode(QProcess::ForwardedErrorChannel);
        process->start(QStringLiteral(GPIO_PROGRAM), arguments);
        process->waitForStarted();
        return process;
    }

    // Its answer to "look", or "".
    QString look(QProcess &process)
    {
        process.readAllStandardOutput();
        process.write("look\n");
        QByteArray answer;
        const bool answered = QTest::qWaitFor([&] {
            answer += process.readAllStandardOutput();
            return answer.endsWith('\n') || process.state() == QProcess::NotRunning;
        }, 1000);
        return answered ? QString::fromUtf8(answer).trimmed().section(u'\n', -1) : QString();
    }

    void ready(QProcess &process, const QString &page)
    {
        QTRY_VERIFY_WITH_TIMEOUT(look(process).startsWith(page + u" 1 "_s), 20000);
    }

    qint64 helperOf(QProcess &process) { return look(process).section(u' ', -1).toLongLong(); }
    static bool runs(qint64 pid) { return pid > 0 && ::kill(pid_t(pid), 0) == 0; }

    TestBus m_session{TestBus::Session};
    MockBoard m_board;
    MockShell m_shell;
    QTemporaryDir m_folder;
};

QTEST_GUILESS_MAIN(TestProgram)
#include "tst_program.moc"
