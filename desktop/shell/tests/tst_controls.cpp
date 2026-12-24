// The rules behind Control Centre's Dark Mode (Appearance) and the order of
// the app switcher (recentOrder): which settings mean dark, the GTK theme
// for each, labwc's rc.xml with the theme named, and windows by when they
// were last active. The event that lifts rfkill's block on Bluetooth. The
// screen's backlight for Control Centre's brightness: which one, its scale,
// and what follows a change. The on-screen keyboard: when it can be had,
// what starts it, what is left when it goes, and that it opens by itself
// only with no keyboard connected. Which devices are keyboards. The names of
// the connected Bluetooth devices.

// GLib's headers first: they use "signals" as a name, which Qt's headers make
// a keyword.
#include <gio/gio.h>

#include "appearance.h"
#include "bluetooth.h"
#include "brightness.h"
#include "keyboard.h"
#include "keyboarddevices.h"
#include "recency.h"
#include "rfkill.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QRegularExpression>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>
#include <QTimer>

using namespace Qt::StringLiterals;

class TestControls : public QObject
{
    Q_OBJECT

private:
    QTemporaryDir m_runtime;

    static QByteArray themed(const QByteArray &rcxml, const QString &theme)
    {
        const std::optional<QByteArray> out = Appearance::withLabwcTheme(rcxml, theme);
        return out ? *out : QByteArray("(left alone)");
    }

    static void write(const QString &path, const QByteArray &text)
    {
        QFile file(path);
        QVERIFY(file.open(QIODevice::WriteOnly | QIODevice::Truncate));
        file.write(text + '\n');
    }

    // A made-up backlight in the class directory: its type, its maximum and
    // where it is now.
    static void backlight(const QDir &root, const QString &name, const QByteArray &type, const QByteArray &max,
                          const QByteArray &now)
    {
        QVERIFY(root.mkpath(name));
        const QDir dir(root.filePath(name));
        write(dir.filePath(u"type"_s), type);
        if (!max.isNull())
            write(dir.filePath(u"max_brightness"_s), max);
        write(dir.filePath(u"brightness"_s), now);
        write(dir.filePath(u"actual_brightness"_s), now);
    }

    // An on-screen keyboard that can be had, in a folder of its own: its
    // autostart file, a stand-in for squeekboard that notes each start, and
    // the folder that stands for the keyboards connected.
    struct OnScreen
    {
        QTemporaryDir dir;
        QString autostart = dir.filePath(u"autostart/squeekboard.desktop"_s);
        QString starts = dir.filePath(u"starts"_s);
        QString keyboards = dir.filePath(u"keyboards"_s);

        explicit OnScreen(int graceMs = 60000)
        {
            const QDir root(dir.path());
            root.mkpath(u"autostart"_s);
            root.mkpath(u"keyboards"_s);
            const QString squeekboard = dir.filePath(u"squeekboard"_s);
            write(autostart, "[Desktop Entry]\nExec=/usr/bin/sbtest");
            write(squeekboard, "#!/bin/sh\necho started >> " + QFile::encodeName(starts));
            QFile::setPermissions(squeekboard, QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
            qputenv("MFRUIT_SHELL_OSK_AUTOSTART", QFile::encodeName(autostart));
            qputenv("MFRUIT_SHELL_OSK_SBOUT", QFile::encodeName(dir.filePath(u"sbout"_s)));
            qputenv("MFRUIT_SHELL_OSK_SQUEEKBOARD", QFile::encodeName(squeekboard));
            qputenv("MFRUIT_SHELL_OSK_GRACE", QByteArray::number(graceMs));
            qputenv("MFRUIT_KEYBOARDS", QFile::encodeName(keyboards));
        }
        ~OnScreen()
        {
            for (const char *name : {"MFRUIT_SHELL_OSK_AUTOSTART", "MFRUIT_SHELL_OSK_SBOUT",
                                     "MFRUIT_SHELL_OSK_SQUEEKBOARD", "MFRUIT_SHELL_OSK_GRACE",
                                     "MFRUIT_KEYBOARDS"})
                qunsetenv(name);
        }
        void plugIn() const { write(QDir(keyboards).filePath(u"usb"_s), "a keyboard"); }
        void unplug() const { QVERIFY(QFile::remove(QDir(keyboards).filePath(u"usb"_s))); }
        int startCount() const
        {
            QFile file(starts);
            return file.open(QIODevice::ReadOnly) ? int(file.readAll().count("started")) : 0;
        }
    };

    // What squeekboard follows: whether it opens by itself for a text field.
    static bool opensByItself()
    {
        return g_settings_get_boolean(a11y(), "screen-keyboard-enabled");
    }
    static void setOpensByItself(bool on)
    {
        g_settings_set_boolean(a11y(), "screen-keyboard-enabled", on);
    }
    static GSettings *a11y()
    {
        static GSettings *settings = g_settings_new("org.gnome.desktop.a11y.applications");
        return settings;
    }

    // What the bus would say.
    static void onTheBus(Keyboard &keyboard, bool there)
    {
        const QString owner = there ? u":1.5"_s : QString();
        QVERIFY(QMetaObject::invokeMethod(&keyboard, "ownerChanged", Q_ARG(QString, u"sm.puri.OSK0"_s),
                                          Q_ARG(QString, there ? QString() : u":1.5"_s), Q_ARG(QString, owner)));
    }
    // The 15 seconds it has to come up are over.
    static void giveUp(Keyboard &keyboard)
    {
        for (QTimer *timer : keyboard.findChildren<QTimer *>()) {
            if (timer->isActive() && timer->interval() == 15000) {
                QTest::ignoreMessage(QtWarningMsg, "the keyboard did not come up");
                timer->setInterval(0);
                QTRY_VERIFY(!timer->isActive());
                return;
            }
        }
        QFAIL("it is not waiting for the keyboard");
    }

    static void shows(Keyboard &keyboard, bool visible)
    {
        QVERIFY(QMetaObject::invokeMethod(&keyboard, "visibleRead", Q_ARG(bool, visible)));
    }

private Q_SLOTS:
    void initTestCase()
    {
        // Settings of the test's own, in memory: never the person's.
        qputenv("GSETTINGS_BACKEND", "memory");
        // Apps start as they are, not through the person's systemd.
        QVERIFY(m_runtime.isValid());
        qputenv("XDG_RUNTIME_DIR", QFile::encodeName(m_runtime.path()));
        // No logind here: every SetBrightness is refused.
        qputenv("DBUS_SYSTEM_BUS_ADDRESS", "unix:path=/nonexistent/mfruit-test-bus");
        // No session bus either: no on-screen keyboard runs.
        qputenv("DBUS_SESSION_BUS_ADDRESS", "unix:path=/nonexistent/mfruit-test-session-bus");
    }

    void dark()
    {
        QVERIFY(Appearance::isDark(u"prefer-dark"_s, u"mFruit"_s));
        QVERIFY(Appearance::isDark(u"default"_s, u"mFruit-Dark"_s));
        QVERIFY(!Appearance::isDark(u"default"_s, u"mFruit"_s));
        QVERIFY(!Appearance::isDark(u"prefer-light"_s, u"Adwaita"_s));
    }

    void gtkTheme()
    {
        QCOMPARE(Appearance::gtkThemeFor(u"mFruit"_s, true), u"mFruit-Dark"_s);
        QCOMPARE(Appearance::gtkThemeFor(u"mFruit-Dark"_s, false), u"mFruit"_s);
        QCOMPARE(Appearance::gtkThemeFor(u"mFruit"_s, false), u"mFruit"_s);
        QCOMPARE(Appearance::gtkThemeFor(QString(), true), u"mFruit-Dark"_s);
        // A theme the person chose stays.
        QCOMPARE(Appearance::gtkThemeFor(u"Adwaita"_s, true), u"Adwaita"_s);
    }

    void labwcNewFile()
    {
        const QByteArray out = themed(QByteArray(), u"mFruit-Dark"_s);
        QVERIFY(out.startsWith("<?xml"));
        QVERIFY(out.contains("<labwc_config>\n  <theme>\n    <name>mFruit-Dark</name>\n  </theme>\n</labwc_config>\n"));
    }

    void labwcNameReplaced()
    {
        const QByteArray in = "<?xml version=\"1.0\"?>\n"
                              "<!-- Mine -->\n"
                              "<labwc_config>\n"
                              "  <core><gap>4</gap></core>\n"
                              "  <theme>\n"
                              "    <name>mFruit</name>\n"
                              "    <cornerRadius>8</cornerRadius>\n"
                              "  </theme>\n"
                              "  <keyboard><keybind key=\"W-t\"><action name=\"Execute\" command=\"a &amp;&amp; b\"/>"
                              "</keybind></keyboard>\n"
                              "</labwc_config>\n";
        const QByteArray out = themed(in, u"mFruit-Dark"_s);
        QVERIFY2(out.contains("<name>mFruit-Dark</name>"), out.constData());
        QVERIFY(!out.contains("<name>mFruit</name>"));
        // The rest stays: comments, other settings, escaped text.
        QVERIFY(out.contains("<!-- Mine -->"));
        QVERIFY(out.contains("<gap>4</gap>"));
        QVERIFY(out.contains("<cornerRadius>8</cornerRadius>"));
        QVERIFY2(out.contains("command=\"a &amp;&amp; b\""), out.constData());
        // And back.
        QVERIFY(themed(out, u"mFruit"_s).contains("<name>mFruit</name>"));
        // Already so: the very same bytes.
        QCOMPARE(themed(in, u"mFruit"_s), in);
    }

    void labwcThemeAdded()
    {
        // No theme yet: one goes first in the file.
        QByteArray out = themed("<labwc_config>\n  <core><gap>4</gap></core>\n</labwc_config>\n", u"mFruit-Dark"_s);
        QVERIFY2(out.contains("<labwc_config>\n  <theme>\n    <name>mFruit-Dark</name>\n  </theme>\n  <core>"),
                 out.constData());
        // A theme with no name: the name goes in it.
        out = themed("<labwc_config><theme><cornerRadius>8</cornerRadius></theme></labwc_config>", u"mFruit-Dark"_s);
        QVERIFY2(out.contains("<theme><cornerRadius>8</cornerRadius><name>mFruit-Dark</name></theme>"),
                 out.constData());
        // The name as an attribute.
        out = themed("<labwc_config><theme name=\"mFruit\"/></labwc_config>", u"mFruit-Dark"_s);
        QVERIFY2(out.contains("<theme name=\"mFruit-Dark\"/>"), out.constData());
    }

    void labwcLeftAlone()
    {
        // Another theme, chosen by the person.
        QCOMPARE(themed("<labwc_config><theme><name>Nightmare</name></theme></labwc_config>", u"mFruit-Dark"_s),
                 QByteArray("(left alone)"));
        QCOMPARE(themed("<labwc_config><theme name=\"Nightmare\"/></labwc_config>", u"mFruit"_s),
                 QByteArray("(left alone)"));
        // Not XML.
        QCOMPARE(themed("<labwc_config><theme>", u"mFruit-Dark"_s), QByteArray("(left alone)"));
    }

    void labwcPath()
    {
        QTemporaryDir dir;
        qputenv("XDG_CONFIG_HOME", dir.path().toUtf8());
        QCOMPARE(Appearance::labwcConfigPath(), dir.path() + u"/labwc/rc.xml"_s);
    }

    void rfkillUnblock()
    {
        QTemporaryDir dir;
        const QString path = dir.filePath(u"rfkill"_s);
        QFile device(path);
        QVERIFY(device.open(QIODevice::WriteOnly));
        device.close();
        qputenv("MFRUIT_RFKILL_DEVICE", QFile::encodeName(path));
        QCOMPARE(rfkill::devicePath(), path);
        QCOMPARE(rfkill::unblock(rfkill::Bluetooth), QString());
        QVERIFY(device.open(QIODevice::ReadOnly));
        // Index 0, Bluetooth (2), every radio of the type (3), soft block
        // off, hard block 0: struct rfkill_event as the first kernels had it.
        QCOMPARE(device.readAll(), QByteArray("\0\0\0\0\x02\x03\0\0", 8));
        // A device that cannot be opened: the path and why.
        const QString missing = dir.filePath(u"none/rfkill"_s);
        qputenv("MFRUIT_RFKILL_DEVICE", QFile::encodeName(missing));
        const QString error = rfkill::unblock(rfkill::Bluetooth);
        QVERIFY2(error.startsWith(missing + u": "_s), qPrintable(error));
        qunsetenv("MFRUIT_RFKILL_DEVICE");
        QCOMPARE(rfkill::devicePath(), u"/dev/rfkill"_s);
    }

    void pickPrefersFirmware()
    {
        QTemporaryDir dir;
        const QDir root(dir.path());
        backlight(root, u"a"_s, "raw", "255", "100");
        backlight(root, u"b"_s, "firmware", "100", "50");
        backlight(root, u"c"_s, "platform", "100", "50");
        QCOMPARE(Brightness::pick(dir.path()), u"b"_s);
        QVERIFY(QDir(dir.path() + u"/b"_s).removeRecursively());
        QCOMPARE(Brightness::pick(dir.path()), u"c"_s);
    }

    void noUsableBacklight()
    {
        QTemporaryDir dir;
        const QDir root(dir.path());
        QCOMPARE(Brightness::pick(dir.path()), QString());
        QCOMPARE(Brightness::pick(dir.filePath(u"missing"_s)), QString());
        backlight(root, u"zero"_s, "raw", "0", "0");
        backlight(root, u"nomax"_s, "raw", QByteArray(), "10");
        QCOMPARE(Brightness::pick(dir.path()), QString());
        qputenv("MFRUIT_SHELL_BACKLIGHT", QFile::encodeName(dir.path()));
        Brightness brightness;
        QVERIFY(!brightness.available());
        qunsetenv("MFRUIT_SHELL_BACKLIGHT");
    }

    void scale()
    {
        // The lowest is 5% of the maximum, never off.
        QCOMPARE(Brightness::toRaw(0, 255), 13);
        QCOMPARE(Brightness::toRaw(1, 255), 255);
        QCOMPARE(Brightness::toRaw(-1, 255), 13);
        QCOMPARE(Brightness::toRaw(2, 255), 255);
        QCOMPARE(Brightness::fromRaw(13, 255), 0.0);
        QCOMPARE(Brightness::fromRaw(255, 255), 1.0);
        QCOMPARE(Brightness::fromRaw(5, 255), 0.0);
        QCOMPARE(Brightness::toRaw(0, 1), 1);
        QCOMPARE(Brightness::fromRaw(1, 1), 1.0);
    }

    void followsFile()
    {
        QTemporaryDir dir;
        const QDir root(dir.path());
        backlight(root, u"panel"_s, "raw", "255", "255");
        qputenv("MFRUIT_SHELL_BACKLIGHT", QFile::encodeName(dir.path()));
        Brightness brightness;
        QVERIFY(brightness.available());
        QCOMPARE(brightness.brightness(), 1.0);
        write(root.filePath(u"panel/actual_brightness"_s), "13");
        QTRY_COMPARE(brightness.brightness(), 0.0);
        qunsetenv("MFRUIT_SHELL_BACKLIGHT");
    }

    void rescan()
    {
        QTemporaryDir dir;
        const QDir root(dir.path());
        qputenv("MFRUIT_SHELL_BACKLIGHT", QFile::encodeName(dir.path()));
        Brightness brightness;
        QVERIFY(!brightness.available());
        backlight(root, u"dsi"_s, "raw", "255", "255");
        brightness.rescan();
        QVERIFY(brightness.available());
        QCOMPARE(brightness.brightness(), 1.0);
        qunsetenv("MFRUIT_SHELL_BACKLIGHT");
    }

    void refusedGoesBack()
    {
        QTemporaryDir dir;
        const QDir root(dir.path());
        backlight(root, u"panel"_s, "raw", "255", "255");
        qputenv("MFRUIT_SHELL_BACKLIGHT", QFile::encodeName(dir.path()));
        Brightness brightness;
        brightness.setBrightness(0.5);
        // Shown as asked at once, then back to the backlight's own value
        // when logind refuses.
        QCOMPARE(brightness.brightness(), Brightness::fromRaw(Brightness::toRaw(0.5, 255), 255));
        QTRY_COMPARE_WITH_TIMEOUT(brightness.brightness(), 1.0, 3000);
        qunsetenv("MFRUIT_SHELL_BACKLIGHT");
    }

    void oneCallInFlight()
    {
        QTemporaryDir dir;
        const QDir root(dir.path());
        backlight(root, u"panel"_s, "raw", "255", "255");
        qputenv("MFRUIT_SHELL_BACKLIGHT", QFile::encodeName(dir.path()));
        Brightness brightness;
        brightness.setBrightness(0.2);
        brightness.setBrightness(0.4);
        brightness.setBrightness(0.6);
        QCOMPARE(brightness.calls(), 1);
        // The last asked for goes once the first is answered.
        QTRY_COMPARE(brightness.calls(), 2);
        QTest::qWait(200);
        QCOMPARE(brightness.calls(), 2);
        qunsetenv("MFRUIT_SHELL_BACKLIGHT");
    }

    void keyboardStartCommand()
    {
        QTemporaryDir dir;
        const QString sbout = dir.filePath(u"sbout"_s);
        const QString squeekboard = dir.filePath(u"squeekboard"_s);
        QCOMPARE(Keyboard::startCommand(sbout, squeekboard), QStringList());
        // Not executable: does not count.
        write(squeekboard, "#!/bin/sh");
        QCOMPARE(Keyboard::startCommand(sbout, squeekboard), QStringList());
        QVERIFY(QFile::setPermissions(squeekboard, QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner));
        QCOMPARE(Keyboard::startCommand(sbout, squeekboard), QStringList{squeekboard});
        // Raspberry Pi's script, which picks the screen, first.
        write(sbout, "#!/bin/sh");
        QVERIFY(QFile::setPermissions(sbout, QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner));
        QCOMPARE(Keyboard::startCommand(sbout, squeekboard), QStringList{sbout});
    }

    void keyboardAvailable()
    {
        QTemporaryDir dir;
        QVERIFY(QDir(dir.path()).mkpath(u"autostart"_s));
        const QString autostart = dir.filePath(u"autostart/squeekboard.desktop"_s);
        const QString squeekboard = dir.filePath(u"squeekboard"_s);
        write(squeekboard, "#!/bin/sh");
        QVERIFY(QFile::setPermissions(squeekboard, QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner));
        write(autostart, "[Desktop Entry]\nExec=/usr/bin/sbtest");
        qputenv("MFRUIT_SHELL_OSK_AUTOSTART", autostart.toUtf8());
        qputenv("MFRUIT_SHELL_OSK_SBOUT", dir.filePath(u"sbout"_s).toUtf8());
        qputenv("MFRUIT_SHELL_OSK_SQUEEKBOARD", squeekboard.toUtf8());
        Keyboard keyboard;
        QVERIFY(keyboard.available());
        QVERIFY(!keyboard.running());
        QVERIFY(!keyboard.visible());
        QSignalSpy changed(&keyboard, &Keyboard::changed);
        // raspi-config's Always Off takes the autostart file away.
        QVERIFY(QFile::remove(autostart));
        QTRY_VERIFY_WITH_TIMEOUT(!keyboard.available(), 2000);
        QVERIFY(changed.count() > 0);
        write(autostart, "[Desktop Entry]\nExec=/usr/bin/sbout");
        QTRY_VERIFY_WITH_TIMEOUT(keyboard.available(), 2000);
        // Without squeekboard there is none to show.
        QVERIFY(QFile::remove(squeekboard));
        keyboard.recheck();
        QVERIFY(!keyboard.available());
        qunsetenv("MFRUIT_SHELL_OSK_AUTOSTART");
        qunsetenv("MFRUIT_SHELL_OSK_SBOUT");
        qunsetenv("MFRUIT_SHELL_OSK_SQUEEKBOARD");
    }

    void keyboardGoneClearsVisible()
    {
        Keyboard keyboard;
        QVERIFY(QMetaObject::invokeMethod(&keyboard, "ownerChanged", Q_ARG(QString, u"sm.puri.OSK0"_s),
                                          Q_ARG(QString, QString()), Q_ARG(QString, u":1.5"_s)));
        QVERIFY(keyboard.running());
        QVERIFY(QMetaObject::invokeMethod(&keyboard, "visibleRead", Q_ARG(bool, true)));
        QVERIFY(keyboard.visible());
        QVERIFY(QMetaObject::invokeMethod(&keyboard, "ownerChanged", Q_ARG(QString, u"sm.puri.OSK0"_s),
                                          Q_ARG(QString, u":1.5"_s), Q_ARG(QString, QString())));
        QVERIFY(!keyboard.running());
        QVERIFY(!keyboard.visible());
    }

    void keyboardDevicesThatCount()
    {
        // A USB keyboard has lights for Caps Lock and the others; a mouse's
        // receiver that says it is a keyboard too has none.
        QVERIFY(KeyboardDevices::counts(true, "0003", "1f"));
        QVERIFY(!KeyboardDevices::counts(true, "0003", "0"));
        QVERIFY(KeyboardDevices::counts(true, "0003", "1 0"));
        QVERIFY(!KeyboardDevices::counts(true, "0003", QByteArray()));
        // Bluetooth, and one built in: as udev says.
        QVERIFY(KeyboardDevices::counts(true, "0005", "0"));
        QVERIFY(KeyboardDevices::counts(true, "0011", "0"));
        // Not a keyboard to udev: volume keys, a TV's remote over HDMI.
        QVERIFY(!KeyboardDevices::counts(false, "0003", "1f"));
        QVERIFY(!KeyboardDevices::counts(false, "0005", "0"));
    }

    void keyboardDevicesFollowed()
    {
        OnScreen files;
        KeyboardDevices devices;
        QVERIFY(!devices.connected());
        QSignalSpy changed(&devices, &KeyboardDevices::connectedChanged);
        files.plugIn();
        QTRY_VERIFY_WITH_TIMEOUT(devices.connected(), 2000);
        files.unplug();
        QTRY_VERIFY_WITH_TIMEOUT(!devices.connected(), 2000);
        QCOMPARE(changed.count(), 2);
    }

    void keyboardOpensByItselfOnlyWithNoneConnected()
    {
        OnScreen files;
        files.plugIn();
        setOpensByItself(true);
        Keyboard keyboard;
        QVERIFY(!opensByItself());
        files.unplug();
        QTRY_VERIFY_WITH_TIMEOUT(opensByItself(), 2000);
        files.plugIn();
        QTRY_VERIFY_WITH_TIMEOUT(!opensByItself(), 2000);
    }

    void keyboardOffLeavesTheSettingAlone()
    {
        OnScreen files;
        files.plugIn();
        // raspi-config's Always Off.
        QVERIFY(QFile::remove(files.autostart));
        setOpensByItself(true);
        Keyboard keyboard;
        QVERIFY(!keyboard.available());
        QTest::qWait(50);
        QVERIFY(opensByItself());
        // Turned on again: the rule holds from then.
        write(files.autostart, "[Desktop Entry]\nExec=/usr/bin/sbout");
        QTRY_VERIFY_WITH_TIMEOUT(!opensByItself(), 2000);
    }

    void keyboardFromTheButtonStaysForTextFields()
    {
        // squeekboard forgets the button when a text field is entered or
        // left, and then goes by the setting: on for as long as the one the
        // button opened shows.
        OnScreen files;
        files.plugIn();
        Keyboard keyboard;
        onTheBus(keyboard, true);
        QVERIFY(!opensByItself());
        keyboard.toggle();
        QVERIFY(opensByItself());
        shows(keyboard, true);
        // With no bus the call is refused, but it shows: that is what counts.
        QTest::ignoreMessage(QtWarningMsg, QRegularExpression(u"the keyboard refused"_s));
        QTest::qWait(50);
        QVERIFY(opensByItself());
        // Gone, by the button or because the text field was left.
        shows(keyboard, false);
        QVERIFY(!opensByItself());
    }

    void keyboardRefusedIsForgotten()
    {
        // There is no bus here, so showing it fails.
        OnScreen files;
        files.plugIn();
        Keyboard keyboard;
        onTheBus(keyboard, true);
        QTest::ignoreMessage(QtWarningMsg, QRegularExpression(u"the keyboard refused"_s));
        keyboard.toggle();
        QTRY_VERIFY_WITH_TIMEOUT(!opensByItself(), 2000);
    }

    void keyboardThatDoesNotOpenSaysSo()
    {
        // Asked for with the button, and refused: the person is told, once.
        {
            OnScreen files;
            files.plugIn();
            Keyboard keyboard;
            QSignalSpy failed(&keyboard, &Keyboard::failed);
            onTheBus(keyboard, true);
            QTest::ignoreMessage(QtWarningMsg, QRegularExpression(u"the keyboard refused"_s));
            keyboard.toggle();
            QTRY_COMPARE_WITH_TIMEOUT(failed.count(), 1, 2000);
        }
        // Started by the button, and never on the bus.
        {
            OnScreen files;
            files.plugIn();
            Keyboard keyboard;
            QSignalSpy failed(&keyboard, &Keyboard::failed);
            keyboard.toggle();
            QTRY_COMPARE_WITH_TIMEOUT(files.startCount(), 1, 5000);
            QCOMPARE(failed.count(), 0);
            giveUp(keyboard);
            QCOMPARE(failed.count(), 1);
        }
        // Started only to be ready, which nobody asked for: the log is enough.
        {
            OnScreen files(100);
            Keyboard keyboard;
            QSignalSpy failed(&keyboard, &Keyboard::failed);
            QTRY_COMPARE_WITH_TIMEOUT(files.startCount(), 1, 5000);
            giveUp(keyboard);
            QCOMPARE(failed.count(), 0);
        }
    }

    void keyboardPluggedInHidesTheButtons()
    {
        OnScreen files;
        Keyboard keyboard;
        onTheBus(keyboard, true);
        // With no bus each call is refused, which the log says: one for
        // showing it, one for hiding it (the test fails without them).
        QTest::ignoreMessage(QtWarningMsg, QRegularExpression(u"the keyboard refused"_s));
        QTest::ignoreMessage(QtWarningMsg, QRegularExpression(u"the keyboard refused"_s));
        keyboard.toggle();
        shows(keyboard, true);
        files.plugIn();
        QTest::qWait(500);
        shows(keyboard, false);
        QVERIFY(!opensByItself());
    }

    void keyboardPluggedInLeavesTheRestToTheSetting()
    {
        // One that opened by itself goes with the setting. Told to hide, it
        // would not come back for the same text field once unplugged.
        QTest::failOnWarning(QRegularExpression(u"the keyboard refused"_s));
        OnScreen files;
        Keyboard keyboard;
        onTheBus(keyboard, true);
        shows(keyboard, true);
        files.plugIn();
        QTRY_VERIFY_WITH_TIMEOUT(!opensByItself(), 2000);
        QTest::qWait(50);
    }

    void keyboardReadyWhenNoneIsConnected()
    {
        // raspi-config's own check starts it only with a touch screen: with
        // no keyboard connected, the shell does, after the session's time to.
        OnScreen files(100);
        Keyboard keyboard;
        QCOMPARE(files.startCount(), 0);
        QTRY_COMPARE_WITH_TIMEOUT(files.startCount(), 1, 5000);
        // It is on its way: the button does not start another.
        keyboard.toggle();
        keyboard.toggle();
        QTest::qWait(300);
        QCOMPARE(files.startCount(), 1);
    }

    void keyboardNotStartedWithOneConnected()
    {
        OnScreen files(100);
        files.plugIn();
        Keyboard keyboard;
        QTest::qWait(400);
        QCOMPARE(files.startCount(), 0);
        // Unplugged: ready for the next text field.
        files.unplug();
        QTRY_COMPARE_WITH_TIMEOUT(files.startCount(), 1, 5000);
    }

    void keyboardAlreadyRunningIsNotStarted()
    {
        OnScreen files(100);
        Keyboard keyboard;
        onTheBus(keyboard, true);
        QTest::qWait(400);
        QCOMPARE(files.startCount(), 0);
    }

    void bluetoothDeviceNames()
    {
        QHash<QString, QVariantMap> devices;
        devices.insert(u"/org/bluez/hci0/dev_AA"_s, {{u"Connected"_s, true}, {u"Alias"_s, u"Keyboard"_s},
                                                     {u"Name"_s, u"KB-123"_s}});
        devices.insert(u"/org/bluez/hci0/dev_BB"_s, {{u"Connected"_s, true}, {u"Name"_s, u"Mouse"_s}});
        devices.insert(u"/org/bluez/hci0/dev_CC"_s, {{u"Connected"_s, false}, {u"Alias"_s, u"Phone"_s}});
        devices.insert(u"/org/bluez/hci0/dev_DD"_s, {{u"Connected"_s, true}});
        QCOMPARE(Bluetooth::deviceNames(devices), (QStringList{u"dev_DD"_s, u"Keyboard"_s, u"Mouse"_s}));
        QCOMPARE(Bluetooth::deviceNames({}), QStringList());
    }

    void switcherOrder()
    {
        // Most recently active first, then those never seen active, newest
        // first.
        QCOMPARE(recentOrder({{1, 0}, {2, 5}, {3, 9}, {4, 0}, {5, 2}}), (QList<int>{3, 2, 5, 4, 1}));
        QCOMPARE(recentOrder({}), QList<int>());
        QCOMPARE(recentOrder({{7, 0}}), QList<int>{7});
    }
};

QTEST_GUILESS_MAIN(TestControls)
#include "tst_controls.moc"
