// The window driven with the keyboard and the mouse, off screen:
// tests/qml/tst_*.qml (Qt Quick Test). The module MFruit.Gpio is linked in, as
// in mfruit-gpio; MFruit comes from QML_IMPORT_PATH.
//
// The helper, both services and GNOME's settings are the tests' own
// (standins.h, in memory): nothing reaches the computer's pins. The tests get
// mockBoard and mockCore, which are null without dbus-daemon, and testBench,
// which makes Benches with a MockHelper.
#include "bench.h"
#include "standins.h"
#include "testbus.h"

#include <QClipboard>
#include <QGuiApplication>
#include <QQmlContext>
#include <QQmlEngine>
#include <QQmlExtensionPlugin>
#include <QTemporaryDir>
#include <QtQuickTest>

Q_IMPORT_QML_PLUGIN(MFruit_GpioPlugin)

class TestBench : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QObject *helper READ helper NOTIFY made)

public:
    using QObject::QObject;

    // The last one goes away. One that is not obedient only does what the
    // test says.
    Q_INVOKABLE Bench *make(bool obedient = true)
    {
        delete m_bench;
        Programs::folder = m_folder.path();
        m_helper = new MockHelper;
        m_helper->setObedient(obedient);
        m_bench = new Bench(m_helper, this);
        Q_EMIT made();
        return m_bench;
    }
    QObject *helper() const { return m_helper; }
    Q_INVOKABLE QString clipboard() const { return QGuiApplication::clipboard()->text(); }
    Q_INVOKABLE void setLook(bool dark, const QString &accent)
    {
        m_look.setDark(dark);
        m_look.setAccent(accent);
    }

Q_SIGNALS:
    void made();

private:
    QTemporaryDir m_folder;
    QPointer<Bench> m_bench;
    QPointer<MockHelper> m_helper;
    DesktopLook m_look;
};

class Setup : public QObject
{
    Q_OBJECT

public:
    Setup()
        : m_session(TestBus::Session)
    {
        TestBus::isolate();
        qputenv("GSETTINGS_BACKEND", "memory");
        qputenv("GSETTINGS_SCHEMA_DIR", TEST_SCHEMAS);
    }

public Q_SLOTS:
    void applicationAvailable()
    {
        m_bench = new TestBench(this);
        if (!m_session.start())
            return;
        m_board = new MockBoard(this);
        m_core = new MockCore(this);
        if (!m_board->start() || !m_core->start())
            qFatal("The stand-ins did not start");
    }

    void qmlEngineAvailable(QQmlEngine *engine)
    {
        engine->rootContext()->setContextProperty(QStringLiteral("mockBoard"), m_board);
        engine->rootContext()->setContextProperty(QStringLiteral("mockCore"), m_core);
        engine->rootContext()->setContextProperty(QStringLiteral("testBench"), m_bench);
    }

private:
    TestBus m_session;
    MockBoard *m_board = nullptr;
    MockCore *m_core = nullptr;
    TestBench *m_bench = nullptr;
};

QUICK_TEST_MAIN_WITH_SETUP(gpio, Setup)

#include "tst_qml.moc"
