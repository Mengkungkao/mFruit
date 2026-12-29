// Processing's window driven with the keyboard and the mouse, off screen:
// tests/qml/tst_*.qml (Qt Quick Test). The module MFruit.Processing is linked
// in, as in mfruit-processing; MFruit comes from QML_IMPORT_PATH.
//
// The computer it shows, both buses, systemd, mfruitos-core, the open windows
// and GNOME's settings are the tests' own (testcomputer.h, testbus.h,
// mocks.h): nothing reaches the computer's. The tests get them as computer,
// systemd, core and windows; testProcessing is null without dbus-daemon.
#include "activity.h"
#include "desktoplook.h"
#include "iconprovider.h"
#include "mocks.h"
#include "testbus.h"
#include "testcomputer.h"

#include <QQmlContext>
#include <QQmlEngine>
#include <QQmlExtensionPlugin>
#include <QtQuickTest>

#include <memory>

Q_IMPORT_QML_PLUGIN(MFruit_ProcessingPlugin)

class TestProcessing : public QObject
{
    Q_OBJECT

public:
    explicit TestProcessing(FakeWindows *windows, QObject *parent)
        : QObject(parent)
        , m_windows(windows)
    {
    }

    // The last one goes away, with its computer.
    Q_INVOKABLE void reset()
    {
        delete m_activity;
        m_computer = std::make_unique<TestComputer>();
        m_computer->setTicks(1000, 0, 9000);
        m_computer->setMemory(3981312, 3000000);
        m_ticks = 10000;
    }
    Q_INVOKABLE Activity *make()
    {
        delete m_activity;
        m_activity = new Activity(m_computer->root(), 1000, m_windows, this);
        return m_activity;
    }
    // A process of an app that the person, or somebody else, opened.
    Q_INVOKABLE void addApp(int pid, const QString &id, const QString &name, int megabytes, int user = 1000)
    {
        TestProcess p;
        p.pid = pid;
        p.name = name;
        p.group = Groups::personal(QStringLiteral("app-mfruit-%1-1f.scope").arg(id), QStringLiteral("app.slice"), user);
        p.resident = quint64(megabytes) * 256;
        m_computer->setProcess(p);
        m_processes.insert(pid, p);
    }
    Q_INVOKABLE void addService(int pid, const QString &unit, const QString &name, int megabytes)
    {
        TestProcess p;
        p.pid = pid;
        p.name = name;
        p.group = Groups::service(unit);
        p.resident = quint64(megabytes) * 256;
        m_computer->setProcess(p);
        m_processes.insert(pid, p);
    }
    Q_INVOKABLE void end(int pid) { m_computer->endProcess(pid); }
    // The process uses this much of the whole computer from now to the next
    // call of tick().
    Q_INVOKABLE void work(int pid, int percent)
    {
        TestProcess &p = m_processes[pid];
        p.user += quint64(percent) * 10;
        m_computer->setProcess(p);
    }
    Q_INVOKABLE void tick(int percent)
    {
        m_ticks += 1000;
        m_busy += quint64(percent) * 10;
        m_computer->setTicks(1000 + m_busy, 0, m_ticks - 1000 - m_busy);
    }
    Q_INVOKABLE void setTemperature(int degrees)
    {
        m_computer->setTemperature(0, QStringLiteral("cpu-thermal"), degrees * 1000);
    }
    Q_INVOKABLE void setLook(bool dark, const QString &accent)
    {
        m_look.setDark(dark);
        m_look.setAccent(accent);
    }

private:
    FakeWindows *m_windows;
    DesktopLook m_look;
    QPointer<Activity> m_activity;
    std::unique_ptr<TestComputer> m_computer;
    QMap<int, TestProcess> m_processes;
    quint64 m_ticks = 0;
    quint64 m_busy = 0;
};

class Setup : public QObject
{
    Q_OBJECT

public:
    Setup()
        : m_system(TestBus::System)
        , m_session(TestBus::Session)
    {
        TestBus::isolate();
        qputenv("GSETTINGS_SCHEMA_DIR", TEST_SCHEMAS);
        // No theme's icons: which ones there are is the computer's.
        qputenv("MFRUIT_ICON_THEME", "none");
        Activity::everyMs = 80;
        Activity::firstMs = 30;
    }

public Q_SLOTS:
    void applicationAvailable()
    {
        m_windows = new FakeWindows(this);
        if (!m_system.start() || !m_session.start())
            return;
        m_systemd = new MockSystemd(this);
        m_systemSystemd = new MockSystemd(this);
        m_core = new MockCore(this);
        if (!m_systemd->start(m_session.address(), QStringLiteral("personalsystemd"))
            || !m_systemSystemd->start(m_system.address(), QStringLiteral("systemsystemd"))
            || !m_core->start(m_session.address()))
            qFatal("The stand-ins did not start");
        m_test = new TestProcessing(m_windows, this);
    }

    void qmlEngineAvailable(QQmlEngine *engine)
    {
        engine->addImageProvider(QStringLiteral("mfruiticon"), new IconProvider);
        engine->rootContext()->setContextProperty(QStringLiteral("testProcessing"), m_test);
        engine->rootContext()->setContextProperty(QStringLiteral("systemd"), m_systemd);
        engine->rootContext()->setContextProperty(QStringLiteral("core"), m_core);
        engine->rootContext()->setContextProperty(QStringLiteral("windows"), m_windows);
    }

private:
    TestBus m_system;
    TestBus m_session;
    MockSystemd *m_systemd = nullptr;
    MockSystemd *m_systemSystemd = nullptr;
    MockCore *m_core = nullptr;
    FakeWindows *m_windows = nullptr;
    TestProcessing *m_test = nullptr;
};

QUICK_TEST_MAIN_WITH_SETUP(processing, Setup)

#include "tst_qml.moc"
