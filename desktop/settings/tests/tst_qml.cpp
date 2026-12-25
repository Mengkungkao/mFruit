// The Settings window driven with the keyboard and the mouse, off screen:
// tests/qml/tst_*.qml (Qt Quick Test). The module MFruit.Settings is linked
// in, as in mfruit-settings; MFruit comes from QML_IMPORT_PATH.
//
// The system bus is a private one with stand-ins for NetworkManager and
// mfruitos-system (MockBus), for BlueZ (MockBluez) and for PackageKit
// (MockPackageKit), given to the tests as mockBus, mockBluez and
// mockPackageKit; without dbus-daemon or python3-dbusmock they are null, the system bus points nowhere, and the tests that need the
// stand-ins skip. It points nowhere from the start, before the application
// is made, so that nothing can reach the computer's own NetworkManager or
// BlueZ. The sound server is one of the tests' own too (MockSound, given as
// mockSound), or nowhere without pulseaudio. So is the compositor that sets
// the screens (MockScreens, given as mockScreens), and the folder that what
// is kept is saved in. And so are GNOME's settings and the folders with the
// wallpapers (MockLook, given as mockLook), and the files that say what
// computer this is (MockComputer, given as mockComputer).
#include "mockbluez.h"
#include "mockbus.h"
#include "mockcomputer.h"
#include "mocklook.h"
#include "mockpackagekit.h"
#include "mockscreens.h"
#include "mocksound.h"

#include <QQmlContext>
#include <QQmlEngine>
#include <QQmlExtensionPlugin>
#include <QtQuickTest>

Q_IMPORT_QML_PLUGIN(MFruit_SettingsPlugin)

class Setup : public QObject
{
    Q_OBJECT

public:
    Setup()
    {
        MockBus::isolate();
        MockSound::isolate();
        MockScreens::isolate();
        MockLook::isolate(qEnvironmentVariable("XDG_CONFIG_HOME"));
        MockPackageKit::isolate();
    }

public Q_SLOTS:
    void applicationAvailable()
    {
        if (MockSound::available()) {
            m_sound = new MockSound(this);
            if (!m_sound->start())
                qFatal("The tests' sound server did not start: %s", qPrintable(m_sound->why()));
        }
        m_look = new MockLook(this);
        m_screens = new MockScreens(this);
        if (!m_screens->start())
            qFatal("The tests' compositor did not start: %s", qPrintable(m_screens->why()));
        if (!MockBus::available())
            return;
        m_bus = new MockBus(this);
        if (!m_bus->start())
            qFatal("The stand-in system bus did not start: %s", qPrintable(m_bus->why()));
        m_bluez = new MockBluez(m_bus->bus(), this);
        m_kit = new MockPackageKit(this);
    }

    void qmlEngineAvailable(QQmlEngine *engine)
    {
        engine->rootContext()->setContextProperty(QStringLiteral("mockBus"), m_bus);
        engine->rootContext()->setContextProperty(QStringLiteral("mockBluez"), m_bluez);
        engine->rootContext()->setContextProperty(QStringLiteral("mockPackageKit"), m_kit);
        engine->rootContext()->setContextProperty(QStringLiteral("mockSound"), m_sound);
        engine->rootContext()->setContextProperty(QStringLiteral("mockScreens"), m_screens);
        engine->rootContext()->setContextProperty(QStringLiteral("mockLook"), m_look);
        engine->rootContext()->setContextProperty(QStringLiteral("mockComputer"), &m_computer);
    }

private:
    MockBus *m_bus = nullptr;
    MockBluez *m_bluez = nullptr;
    MockPackageKit *m_kit = nullptr;
    MockSound *m_sound = nullptr;
    MockScreens *m_screens = nullptr;
    MockLook *m_look = nullptr;
    MockComputer m_computer;
};

QUICK_TEST_MAIN_WITH_SETUP(settings, Setup)

#include "tst_qml.moc"
