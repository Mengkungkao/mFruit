// The Settings window driven with the keyboard and the mouse, off screen:
// tests/qml/tst_*.qml (Qt Quick Test). The module MFruit.Settings is linked
// in, as in mfruit-settings; MFruit comes from QML_IMPORT_PATH.
//
// The system bus is a private one with stand-ins for NetworkManager and
// mfruitos-system (MockBus), its People and AccountsService (MockPeople, given
// as mockPeople), for BlueZ (MockBluez) and for PackageKit
// (MockPackageKit) and for UDisks (MockUDisks), given to the tests as
// mockBus, mockBluez, mockPackageKit and mockDisks; without dbus-daemon or
// python3-dbusmock they are null, the system bus points nowhere, and the
// tests that need the stand-ins skip. It points nowhere from the start, before the application
// is made, so that nothing can reach the computer's own NetworkManager or
// BlueZ. The sound server is one of the tests' own too (MockSound, given as
// mockSound), or nowhere without pulseaudio. So is the compositor that sets
// the screens (MockScreens, given as mockScreens), and the folder that what
// is kept is saved in. And so are GNOME's settings and the folders with the
// wallpapers (MockLook, given as mockLook), the files that say what computer
// this is (MockComputer, given as mockComputer), and the folders that Storage
// counts, and empties, with the Bin in them (MockPlaces, given as mockPlaces).
#include "iconprovider.h"
#include "lockchoices.h"
#include "mockbluez.h"
#include "mockbus.h"
#include "mockcomputer.h"
#include "mocklook.h"
#include "mockpackagekit.h"
#include "mockpeople.h"
#include "mockplaces.h"
#include "mockscreens.h"
#include "mocksound.h"
#include "mockudisks.h"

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
        MockPlaces::isolate();
        // No keyboard is connected; a test may put one in.
        m_keyboards.isValid();
        qputenv("MFRUIT_KEYBOARDS", m_keyboards.path().toLocal8Bit());
        // Whether this computer's person has a password is not asked.
        LockChoices::askPassword = [this] { return m_password; };
        LockChoices::askAutomatic = [] { return false; };
    }

    Q_INVOKABLE void setPassword(bool has) { m_password = has; }
    Q_INVOKABLE void connectKeyboard(bool connected)
    {
        QFile file(m_keyboards.filePath(QStringLiteral("0")));
        if (connected)
            file.open(QIODevice::WriteOnly);
        else
            file.remove();
    }

    Q_INVOKABLE void connectTrackpad(bool connected)
    {
        QFile file(m_keyboards.filePath(QStringLiteral("touchpad")));
        if (connected)
            file.open(QIODevice::WriteOnly);
        else
            file.remove();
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
        m_places = new MockPlaces(this);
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
        m_disks = new MockUDisks(this);
        if (!m_disks->start())
            qFatal("The stand-in for UDisks did not start");
        m_people = new MockPeople(this);
        if (!m_people->start())
            qFatal("The stand-in for AccountsService did not start");
    }

    void qmlEngineAvailable(QQmlEngine *engine)
    {
        engine->addImageProvider(QStringLiteral("mfruiticon"), new IconProvider);
        engine->rootContext()->setContextProperty(QStringLiteral("mockBus"), m_bus);
        engine->rootContext()->setContextProperty(QStringLiteral("mockBluez"), m_bluez);
        engine->rootContext()->setContextProperty(QStringLiteral("mockPackageKit"), m_kit);
        engine->rootContext()->setContextProperty(QStringLiteral("mockDisks"), m_disks);
        engine->rootContext()->setContextProperty(QStringLiteral("mockPeople"), m_people);
        engine->rootContext()->setContextProperty(QStringLiteral("mockPlaces"), m_places);
        engine->rootContext()->setContextProperty(QStringLiteral("mockSound"), m_sound);
        engine->rootContext()->setContextProperty(QStringLiteral("mockScreens"), m_screens);
        engine->rootContext()->setContextProperty(QStringLiteral("mockLook"), m_look);
        engine->rootContext()->setContextProperty(QStringLiteral("mockAccount"), this);
        engine->rootContext()->setContextProperty(QStringLiteral("mockComputer"), &m_computer);
    }

private:
    QTemporaryDir m_keyboards;
    bool m_password = true;
    MockBus *m_bus = nullptr;
    MockBluez *m_bluez = nullptr;
    MockPackageKit *m_kit = nullptr;
    MockUDisks *m_disks = nullptr;
    MockPeople *m_people = nullptr;
    MockPlaces *m_places = nullptr;
    MockSound *m_sound = nullptr;
    MockScreens *m_screens = nullptr;
    MockLook *m_look = nullptr;
    MockComputer m_computer;
};

QUICK_TEST_MAIN_WITH_SETUP(settings, Setup)

#include "tst_qml.moc"
