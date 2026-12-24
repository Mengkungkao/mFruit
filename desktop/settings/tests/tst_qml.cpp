// The Settings window driven with the keyboard and the mouse, off screen:
// tests/qml/tst_*.qml (Qt Quick Test). The module MFruit.Settings is linked
// in, as in mfruit-settings; MFruit comes from QML_IMPORT_PATH.
//
// The system bus is a private one with stand-ins for NetworkManager and
// mfruitos-system (MockBus), given to the tests as mockBus; without
// dbus-daemon or python3-dbusmock it is null, the system bus points
// nowhere, and the tests that need the stand-ins skip. It points nowhere
// from the start, before the application is made, so that nothing can
// reach the computer's own NetworkManager.
#include "mockbus.h"

#include <QQmlContext>
#include <QQmlEngine>
#include <QQmlExtensionPlugin>
#include <QtQuickTest>

Q_IMPORT_QML_PLUGIN(MFruit_SettingsPlugin)

class Setup : public QObject
{
    Q_OBJECT

public:
    Setup() { MockBus::isolate(); }

public Q_SLOTS:
    void applicationAvailable()
    {
        if (!MockBus::available())
            return;
        m_bus = new MockBus(this);
        if (!m_bus->start())
            qFatal("The stand-in system bus did not start: %s", qPrintable(m_bus->why()));
    }

    void qmlEngineAvailable(QQmlEngine *engine)
    {
        engine->rootContext()->setContextProperty(QStringLiteral("mockBus"), m_bus);
    }

private:
    MockBus *m_bus = nullptr;
};

QUICK_TEST_MAIN_WITH_SETUP(settings, Setup)

#include "tst_qml.moc"
