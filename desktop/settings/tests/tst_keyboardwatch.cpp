// Whether the on-screen keyboard shows (KeyboardWatch), from a stand-in for
// squeekboard on a private bus; skipped without dbus-daemon and dbusmock.
#include "keyboardwatch.h"
#include "mockbus.h"

#include <QDBusConnection>
#include <QDBusMessage>
#include <QSignalSpy>
#include <QTest>

using namespace Qt::StringLiterals;

// squeekboard, as far as it says whether it shows.
class Squeekboard : public QObject
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "sm.puri.OSK0")
    Q_PROPERTY(bool Visible MEMBER m_visible)

public:
    explicit Squeekboard(const QDBusConnection &bus)
        : m_bus(bus)
    {
        m_bus.registerObject(u"/sm/puri/OSK0"_s, this, QDBusConnection::ExportAllProperties);
        m_bus.registerService(u"sm.puri.OSK0"_s);
    }
    ~Squeekboard() override
    {
        m_bus.unregisterService(u"sm.puri.OSK0"_s);
        m_bus.unregisterObject(u"/sm/puri/OSK0"_s);
    }
    void show(bool visible)
    {
        m_visible = visible;
        QDBusMessage changed = QDBusMessage::createSignal(u"/sm/puri/OSK0"_s, u"org.freedesktop.DBus.Properties"_s,
                                                          u"PropertiesChanged"_s);
        changed << u"sm.puri.OSK0"_s << QVariantMap{{u"Visible"_s, visible}} << QStringList();
        m_bus.send(changed);
    }

    bool m_visible = false;

private:
    QDBusConnection m_bus;
};

class TestKeyboardWatch : public QObject
{
    Q_OBJECT

private:
    MockBus m_mock;

private Q_SLOTS:
    void initTestCase()
    {
        if (!MockBus::available()) {
            MockBus::isolate();
            QSKIP("needs dbus-daemon and python3-dbusmock");
        }
        QVERIFY2(m_mock.start(), qPrintable(m_mock.why()));
    }

    void follows()
    {
        const QDBusConnection there =
            QDBusConnection::connectToBus(qEnvironmentVariable("DBUS_SESSION_BUS_ADDRESS"), u"squeekboard"_s);
        KeyboardWatch watch;
        QSignalSpy changes(&watch, &KeyboardWatch::shownChanged);
        QVERIFY(!watch.isShown());
        {
            Squeekboard keyboard(there);
            keyboard.show(true);
            QTRY_VERIFY(watch.isShown());
            keyboard.show(false);
            QTRY_VERIFY(!watch.isShown());
            keyboard.show(true);
            QTRY_VERIFY(watch.isShown());
            // One that is there already, and shows.
            KeyboardWatch late;
            QTRY_VERIFY(late.isShown());
        }
        // It is gone, and did not say so.
        QTRY_VERIFY(!watch.isShown());
        QCOMPARE(changes.count(), 4);
    }
};

QTEST_GUILESS_MAIN(TestKeyboardWatch)
#include "tst_keyboardwatch.moc"
