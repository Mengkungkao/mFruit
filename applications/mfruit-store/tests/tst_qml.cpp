// mFruit Store's window driven with the keyboard and the mouse, off screen:
// tests/qml/tst_*.qml (Qt Quick Test). The module MFruit.Store is linked in,
// as in mfruit-store; MFruit comes from QML_IMPORT_PATH.
//
// The catalogue, dpkg's file, both buses, PackageKit, mfruitos-core,
// mfruitos-system and GNOME's settings are the tests' own (testcatalogue.h,
// testbus.h, mockpackages.h, mockcore.h, mocksystem.h, in memory), and so is what is on the internet (testpictures.h):
// nothing reaches the computer's. The tests get them as mockPackages, mockCore and mockSystem, which are null without
// dbus-daemon, and testStore, which makes Stores.
#include "fileicons.h"
#include "iconprovider.h"
#include "mockcore.h"
#include "mockpackages.h"
#include "mockpolkit.h"
#include "mocksystem.h"
#include "packagekit.h"
#include "pictures.h"
#include "store.h"
#include "testbus.h"
#include "testcatalogue.h"
#include "testmfruitapps.h"
#include "testpiapps.h"
#include "testpictures.h"
#include "wheel.h"

#include <QFile>
#include <QImage>
#include <QQmlContext>
#include <QQmlEngine>
#include <QQmlExtensionPlugin>
#include <QtQuickTest>

Q_IMPORT_QML_PLUGIN(MFruit_StorePlugin)

class TestStore : public QObject
{
    Q_OBJECT

public:
    using QObject::QObject;

    // The last one goes away.
    Q_INVOKABLE Store *make()
    {
        delete m_store;
        m_store = new Store(this);
        return m_store;
    }
    Q_INVOKABLE void setCatalogue(bool there, bool icons)
    {
        TestCatalogue::setEmpty(!there);
        TestCatalogue::setIcons(icons);
    }
    // For Stores made from now on.
    Q_INVOKABLE void setDiscover(bool there) { TestCatalogue::setDiscover(there); }
    // An icon that no test has read before: Qt keeps the pictures it has read,
    // for the tests that follow too, and has them at once.
    Q_INVOKABLE QUrl newIcon()
    {
        const QString file = TestCatalogue::path() + QStringLiteral("/new-icon-%1.png").arg(++m_icons);
        QImage picture(64, 64, QImage::Format_ARGB32);
        picture.fill(Qt::darkGreen);
        picture.save(file);
        return FileIcons::url(file);
    }
    Q_INVOKABLE void setLook(bool dark, const QString &accent)
    {
        m_look.setDark(dark);
        m_look.setAccent(accent);
    }

    // Whether Stores made from now on ask which updates there are.
    Q_INVOKABLE void setAsksForUpdates(bool asks) { Store::updatesMs = asks ? 10 : -1; }

    // No update waits for a restart.
    Q_INVOKABLE void forgetRestart() { QFile::remove(TestCatalogue::path() + QStringLiteral("/note")); }

    // See testpiapps.h.
    Q_INVOKABLE void addPiApps() { TestPiApps::add(); }
    Q_INVOKABLE void takePiAppsAway() { TestPiApps::takeAway(); }
    Q_INVOKABLE void releasePiApps() { TestPiApps::release(); }

    // See testmfruitapps.h.
    Q_INVOKABLE void addMFruitApps() { TestMFruitApps::add(); }
    Q_INVOKABLE void takeMFruitAppsAway() { TestMFruitApps::takeAway(); }
    Q_INVOKABLE void setMFruitApp(const QString &id, const QString &here, const QString &there)
    {
        TestMFruitApps::setInstalled(id, here);
        TestMFruitApps::setVersion(there);
    }
    Q_INVOKABLE void setMFruitAppBefore(const QString &version) { TestMFruitApps::setBefore(version); }
    Q_INVOKABLE void releaseMFruitApps() { TestMFruitApps::release(); }

    // The pictures of VLC on the server, and what was asked of it since the
    // last question. See testpictures.h.
    Q_INVOKABLE void addPictures(bool broken = false)
    {
        TestPictures::add(broken, QStringLiteral("n3w%1").arg(++m_folders));
    }
    Q_INVOKABLE void takePicturesAway() { TestPictures::takeAway(); }
    Q_INVOKABLE QStringList picturesAsked() { return TestPictures::asked(); }

private:
    int m_icons = 0;
    QPointer<Store> m_store;
    DesktopLook m_look;
    int m_folders = 0;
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
        TestCatalogue::isolate();
        TestPictures::takeAway();
        qputenv("GSETTINGS_BACKEND", "memory");
        qputenv("GSETTINGS_SCHEMA_DIR", TEST_SCHEMAS);
        // No theme's icons: which ones there are is the computer's.
        qputenv("MFRUIT_ICON_THEME", "none");
        Store::updatesMs = -1;
        PackageKitTransaction::retryMs = 50;
        PackageKitTransaction::queuedMs = 80;
    }

public Q_SLOTS:
    void applicationAvailable()
    {
        wheel::setUp();
        m_store = new TestStore(this);
        if (!m_system.start() || !m_session.start())
            return;
        m_kit = new MockPackages(this);
        m_polkit = new MockPolkit(this);
        m_core = new MockCore(this);
        m_computer = new MockSystem(this);
        if (!m_kit->start() || !m_polkit->start() || !m_core->start() || !m_computer->start())
            qFatal("The stand-ins did not start");
    }

    void qmlEngineAvailable(QQmlEngine *engine)
    {
        engine->addImageProvider(QStringLiteral("mfruiticon"), new IconProvider);
        engine->addImageProvider(QStringLiteral("mfruitfile"), new FileIcons);
        engine->setNetworkAccessManagerFactory(&m_network);
        engine->rootContext()->setContextProperty(QStringLiteral("mockPackages"), m_kit);
        engine->rootContext()->setContextProperty(QStringLiteral("mockCore"), m_core);
        engine->rootContext()->setContextProperty(QStringLiteral("mockSystem"), m_computer);
        engine->rootContext()->setContextProperty(QStringLiteral("testStore"), m_store);
    }

private:
    TestBus m_system;
    TestBus m_session;
    MockPackages *m_kit = nullptr;
    MockPolkit *m_polkit = nullptr;
    MockCore *m_core = nullptr;
    MockSystem *m_computer = nullptr;
    TestStore *m_store = nullptr;
    PictureNetwork m_network;
};

QUICK_TEST_MAIN_WITH_SETUP(store, Setup)

#include "tst_qml.moc"
