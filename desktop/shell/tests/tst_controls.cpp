// Light and dark, the accent and the wallpaper (Appearance): that the shell
// follows GNOME's settings and has GTK's theme and labwc's follow them, with
// labwc's rc.xml with the theme named. The order of the app switcher
// (recentOrder): windows by when they were last active. The event that lifts rfkill's block on Bluetooth. The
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
#include "labwcfile.h"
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

    // GNOME's settings as they are at first, in memory (GSETTINGS_BACKEND),
    // with a configuration folder of its own for labwc's rc.xml.
    class Look
    {
    public:
        Look()
        {
            qputenv("XDG_CONFIG_HOME", QFile::encodeName(m_config.path()));
            QDir(m_config.path()).mkpath(u"labwc"_s);
            for (const char *key : {"color-scheme", "accent-color", "gtk-theme"})
                g_settings_reset(m_interface, key);
            for (const char *key : {"picture-options", "picture-uri", "picture-uri-dark"})
                g_settings_reset(m_background, key);
            g_settings_reset(m_interface, "cursor-size");
            g_settings_reset(m_contrast, "high-contrast");
            g_settings_reset(m_magnifier, "lens-mode");
        }
        ~Look()
        {
            g_object_unref(m_interface);
            g_object_unref(m_background);
            g_object_unref(m_contrast);
            g_object_unref(m_magnifier);
            qunsetenv("XCURSOR_SIZE");
        }
        Q_DISABLE_COPY_MOVE(Look)

        QString interface(const char *key) const
        {
            gchar *value = g_settings_get_string(m_interface, key);
            const QString out = QString::fromUtf8(value);
            g_free(value);
            return out;
        }
        void setInterface(const char *key, const char *value) const
        {
            QVERIFY(g_settings_set_string(m_interface, key, value));
        }
        void setBackground(const char *key, const char *value) const
        {
            QVERIFY(g_settings_set_string(m_background, key, value));
        }
        void setPointer(int size) const { QVERIFY(g_settings_set_int(m_interface, "cursor-size", size)); }
        void setContrast(bool on) const { QVERIFY(g_settings_set_boolean(m_contrast, "high-contrast", on)); }
        void setLens(bool on) const { QVERIFY(g_settings_set_boolean(m_magnifier, "lens-mode", on)); }
        QString environmentFile() const { return m_config.filePath(u"labwc/environment"_s); }
        QByteArray environment() const
        {
            QFile file(environmentFile());
            return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
        }
        QString rcXml() const { return m_config.filePath(u"labwc/rc.xml"_s); }
        QByteArray rc() const
        {
            QFile file(rcXml());
            return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
        }

    private:
        QTemporaryDir m_config;
        GSettings *m_interface = g_settings_new("org.gnome.desktop.interface");
        GSettings *m_background = g_settings_new("org.gnome.desktop.background");
        GSettings *m_contrast = g_settings_new("org.gnome.desktop.a11y.interface");
        GSettings *m_magnifier = g_settings_new("org.gnome.desktop.a11y.magnifier");
    };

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
        // GNOME's settings are the test's own, in memory, and no compositor
        // is told to read its configuration again.
        qputenv("GSETTINGS_BACKEND", "memory");
        qputenv("GSETTINGS_SCHEMA_DIR", TEST_SCHEMAS);
        qunsetenv("LABWC_PID");
    }

    // The themes' names, which generate.py (desktop/themes/system) gives them.
    void themeNames()
    {
        QCOMPARE(Appearance::themeName(u"orange"_s, false), u"mFruit"_s);
        QCOMPARE(Appearance::themeName(u"orange"_s, true), u"mFruit-Dark"_s);
        QCOMPARE(Appearance::themeName(u"blue"_s, false), u"mFruit-Blue"_s);
        QCOMPARE(Appearance::themeName(u"slate"_s, true), u"mFruit-Slate-Dark"_s);
        QCOMPARE(Appearance::themeName(u"orange"_s, false, true), u"mFruit-Contrast"_s);
        QCOMPARE(Appearance::themeName(u"blue"_s, true, true), u"mFruit-Blue-Contrast-Dark"_s);
        // Settings with no accent colour, as before GNOME 47: orange.
        QCOMPARE(Appearance::themeName(QString(), true), u"mFruit-Dark"_s);
    }

    void gtkTheme()
    {
        QCOMPARE(Appearance::gtkThemeFor(u"mFruit"_s, u"mFruit-Dark"_s), u"mFruit-Dark"_s);
        QCOMPARE(Appearance::gtkThemeFor(u"mFruit-Dark"_s, u"mFruit"_s), u"mFruit"_s);
        QCOMPARE(Appearance::gtkThemeFor(u"mFruit-Blue-Dark"_s, u"mFruit-Pink"_s), u"mFruit-Pink"_s);
        QCOMPARE(Appearance::gtkThemeFor(QString(), u"mFruit-Dark"_s), u"mFruit-Dark"_s);
        QCOMPARE(Appearance::gtkThemeFor(u"mFruit-Blue-Contrast-Dark"_s, u"mFruit"_s), u"mFruit"_s);
        // A theme the person chose stays, whatever its name begins with.
        QCOMPARE(Appearance::gtkThemeFor(u"Adwaita"_s, u"mFruit-Dark"_s), u"Adwaita"_s);
        QCOMPARE(Appearance::gtkThemeFor(u"mFruitier"_s, u"mFruit-Dark"_s), u"mFruitier"_s);
    }

    void followsDarkMode()
    {
        const Look look;
        Appearance appearance;
        QVERIFY(appearance.available());
        QVERIFY(!appearance.dark());
        QCOMPARE(appearance.accent(), u"orange"_s);
        // Nothing chosen: nothing written.
        QVERIFY(!QFile::exists(look.rcXml()));

        QSignalSpy changes(&appearance, &Appearance::darkChanged);
        appearance.setDark(true);
        QVERIFY(appearance.dark());
        QCOMPARE(changes.count(), 1);
        QCOMPARE(look.interface("color-scheme"), u"prefer-dark"_s);
        QCOMPARE(look.interface("gtk-theme"), u"mFruit-Dark"_s);
        QVERIFY(look.rc().contains("<name>mFruit-Dark</name>"));

        // Changed elsewhere, by Settings or gsettings, only GNOME's own
        // setting: the rest follows.
        look.setInterface("color-scheme", "default");
        QTRY_VERIFY(!appearance.dark());
        QCOMPARE(changes.count(), 2);
        QCOMPARE(look.interface("gtk-theme"), u"mFruit"_s);
        QVERIFY(look.rc().contains("<name>mFruit</name>"));
    }

    void followsTheAccent()
    {
        const Look look;
        Appearance appearance;
        QSignalSpy changes(&appearance, &Appearance::accentChanged);
        look.setInterface("accent-color", "blue");
        QTRY_COMPARE(appearance.accent(), u"blue"_s);
        QCOMPARE(changes.count(), 1);
        QCOMPARE(look.interface("gtk-theme"), u"mFruit-Blue"_s);
        QVERIFY(look.rc().contains("<name>mFruit-Blue</name>"));
        appearance.setDark(true);
        QCOMPARE(appearance.accent(), u"blue"_s);
        QCOMPARE(look.interface("gtk-theme"), u"mFruit-Blue-Dark"_s);
        QVERIFY(look.rc().contains("<name>mFruit-Blue-Dark</name>"));
        look.setInterface("accent-color", "orange");
        QTRY_COMPARE(look.interface("gtk-theme"), u"mFruit-Dark"_s);
        QVERIFY(look.rc().contains("<name>mFruit-Dark</name>"));
    }

    void leavesAnotherGtkThemeAlone()
    {
        const Look look;
        look.setInterface("gtk-theme", "Adwaita");
        Appearance appearance;
        look.setInterface("accent-color", "green");
        QTRY_COMPARE(appearance.accent(), u"green"_s);
        appearance.setDark(true);
        QCOMPARE(look.interface("gtk-theme"), u"Adwaita"_s);
        // labwc's is a choice of its own.
        QVERIFY(look.rc().contains("<name>mFruit-Green-Dark</name>"));
    }

    void followsMoreContrast()
    {
        const Look look;
        const Appearance appearance;
        look.setContrast(true);
        QTRY_COMPARE(look.interface("gtk-theme"), u"mFruit-Contrast"_s);
        QVERIFY(look.rc().contains("<name>mFruit-Contrast</name>"));
        look.setInterface("color-scheme", "prefer-dark");
        QTRY_COMPARE(look.interface("gtk-theme"), u"mFruit-Contrast-Dark"_s);
        look.setContrast(false);
        QTRY_COMPARE(look.interface("gtk-theme"), u"mFruit-Dark"_s);
        QVERIFY(look.rc().contains("<name>mFruit-Dark</name>"));
    }

    void followsTheZoomLens()
    {
        const Look look;
        const Appearance appearance;
        look.setLens(true);
        QTRY_VERIFY(look.rc().contains("<width>480</width>"));
        QVERIFY(look.rc().contains("<height>480</height>"));
        QCOMPARE(look.rc().count("<magnifier>"), 1);
        look.setLens(false);
        QTRY_VERIFY(look.rc().contains("<width>-1</width>"));
        QVERIFY(look.rc().contains("<height>-1</height>"));
        // Beside a theme of the person's own, which stays.
        write(look.rcXml(), "<labwc_config><theme><name>Nightmare</name></theme></labwc_config>");
        look.setLens(true);
        QTRY_VERIFY(look.rc().contains("<width>480</width>"));
        QVERIFY(look.rc().contains("<name>Nightmare</name>"));
    }

    void zoomLensLeavesTheRest()
    {
        // Nothing to say: nothing written.
        const QByteArray plain = "<labwc_config></labwc_config>";
        QCOMPARE(Appearance::withZoomLens(plain, false), plain);
        QVERIFY(Appearance::withZoomLens(QByteArray(), false).isNull());
        // A size of the person's own, and what is not XML.
        const QByteArray own = "<labwc_config><magnifier><width>300</width></magnifier></labwc_config>";
        QCOMPARE(Appearance::withZoomLens(own, true), own);
        QCOMPARE(Appearance::withZoomLens(own, false), own);
        QCOMPARE(Appearance::withZoomLens("<labwc_config>", true), QByteArray("<labwc_config>"));
        const QByteArray out = Appearance::withZoomLens(
            "<labwc_config><!-- Mine --><magnifier><increment>0.5</increment></magnifier></labwc_config>", true);
        QVERIFY2(out.contains("<increment>0.5</increment>") && out.contains("<!-- Mine -->")
                     && out.contains("<width>480</width>") && out.contains("<height>480</height>"),
                 out.constData());
    }

    void followsThePointerSize()
    {
        const Look look;
        write(look.environmentFile(), "XKB_DEFAULT_LAYOUT=gb\n# mine");
        const Appearance appearance;
        QCOMPARE(look.environment(), QByteArray("XKB_DEFAULT_LAYOUT=gb\n# mine\n"));
        look.setPointer(48);
        QTRY_COMPARE(look.environment(), QByteArray("XKB_DEFAULT_LAYOUT=gb\n# mine\nXCURSOR_SIZE=48\n"));
        // For the apps it starts.
        QCOMPARE(qgetenv("XCURSOR_SIZE"), QByteArray("48"));
        look.setPointer(24);
        QTRY_COMPARE(look.environment(), QByteArray("XKB_DEFAULT_LAYOUT=gb\n# mine\nXCURSOR_SIZE=24\n"));
        QCOMPARE(qgetenv("XCURSOR_SIZE"), QByteArray("24"));
    }

    void pointerSizeWhenItStarts()
    {
        const Look look;
        // Written by the person, and nothing chosen in Settings.
        write(look.environmentFile(), "XCURSOR_SIZE=30");
        {
            const Appearance appearance;
            QCOMPARE(look.environment(), QByteArray("XCURSOR_SIZE=30\n"));
        }
        // Chosen while the shell did not run.
        look.setPointer(72);
        const Appearance appearance;
        QCOMPARE(look.environment(), QByteArray("XCURSOR_SIZE=72\n"));
    }

    void environmentLines()
    {
        QCOMPARE(LabwcFile::variable("A=1\nXCURSOR_SIZE=30\n XCURSOR_SIZE=36 \n", "XCURSOR_SIZE"), u"36"_s);
        QCOMPARE(LabwcFile::variable("#XCURSOR_SIZE=30\nMY_XCURSOR_SIZE=1", "XCURSOR_SIZE"), QString());
        QCOMPARE(LabwcFile::withVariable(QByteArray(), "XCURSOR_SIZE", "36"), QByteArray("XCURSOR_SIZE=36\n"));
        QCOMPARE(LabwcFile::withVariable("XCURSOR_SIZE=30\nA=1\n", "XCURSOR_SIZE", "36"),
                 QByteArray("XCURSOR_SIZE=36\nA=1\n"));
    }

    void catchesUpWhenItStarts()
    {
        // Chosen while the shell did not run.
        const Look look;
        look.setInterface("color-scheme", "prefer-dark");
        look.setInterface("accent-color", "purple");
        const Appearance appearance;
        QVERIFY(appearance.dark());
        QCOMPARE(appearance.accent(), u"purple"_s);
        QCOMPARE(look.interface("gtk-theme"), u"mFruit-Purple-Dark"_s);
        QVERIFY(look.rc().contains("<name>mFruit-Purple-Dark</name>"));
    }

    void followsTheWallpaper()
    {
        const Look look;
        Appearance appearance;
        QCOMPARE(appearance.wallpaper(), QUrl());
        QVERIFY(!appearance.ownPicture());
        QSignalSpy changes(&appearance, &Appearance::wallpaperChanged);

        // A drawing: one picture for light, one for dark.
        look.setBackground("picture-uri", "file:///usr/share/backgrounds/mfruitos/dusk-light.svg");
        look.setBackground("picture-uri-dark", "file:///usr/share/backgrounds/mfruitos/dusk-dark.svg");
        QTRY_COMPARE(appearance.wallpaper(), QUrl(u"file:///usr/share/backgrounds/mfruitos/dusk-light.svg"_s));
        QVERIFY(!appearance.ownPicture());
        changes.clear();
        appearance.setDark(true);
        QCOMPARE(appearance.wallpaper(), QUrl(u"file:///usr/share/backgrounds/mfruitos/dusk-dark.svg"_s));
        QCOMPARE(changes.count(), 1);

        // The person's own: the same for both.
        look.setBackground("picture-uri", "file:///home/a/My%20cat.jpg");
        look.setBackground("picture-uri-dark", "file:///home/a/My%20cat.jpg");
        QTRY_COMPARE(appearance.wallpaper(), QUrl(u"file:///home/a/My%20cat.jpg"_s));
        QCOMPARE(appearance.wallpaper().toLocalFile(), u"/home/a/My cat.jpg"_s);
        QTRY_VERIFY(appearance.ownPicture());

        // Turned off, or from somewhere that is not a file here: none.
        look.setBackground("picture-options", "none");
        QTRY_COMPARE(appearance.wallpaper(), QUrl());
        QVERIFY(!appearance.ownPicture());
        look.setBackground("picture-options", "zoom");
        look.setBackground("picture-uri-dark", "https://example.org/cat.jpg");
        QTRY_COMPARE(appearance.wallpaper(), QUrl());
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
        // Any of mFruit OS's own changes places with any other.
        QVERIFY(themed("<labwc_config><theme><name>mFruit-Teal-Dark</name></theme></labwc_config>", u"mFruit"_s)
                    .contains("<name>mFruit</name>"));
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
        // One that a program makes, as RustDesk does for the keys that come
        // over the network: nobody has it under their hands. A Bluetooth
        // keyboard is made by bluetoothd, and is real.
        QVERIFY(!KeyboardDevices::counts(true, "0003", "7", "/sys/devices/virtual/input/input15/event14"));
        QVERIFY(KeyboardDevices::counts(true, "0005", "1f",
                                        "/sys/devices/virtual/misc/uhid/0005:046D:B342.0006/input/input20/event12"));
        QVERIFY(KeyboardDevices::counts(true, "0003", "1f",
                                        "/sys/devices/platform/scb/usb1/1-1/0003:320F:511C.0001/input/input0/event0"));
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

    void touchScreensFollowed()
    {
        // For the passcode's number buttons. It is no keyboard.
        OnScreen files;
        KeyboardDevices devices;
        QVERIFY(!devices.touchScreen());
        QSignalSpy changed(&devices, &KeyboardDevices::touchScreenChanged);
        const QString screen = qEnvironmentVariable("MFRUIT_KEYBOARDS") + u"/touchscreen"_s;
        QFile file(screen);
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.close();
        QTRY_VERIFY_WITH_TIMEOUT(devices.touchScreen(), 2000);
        QVERIFY(!devices.connected());
        QVERIFY(file.remove());
        QTRY_VERIFY_WITH_TIMEOUT(!devices.touchScreen(), 2000);
        QCOMPARE(changed.count(), 2);
    }

    void touchpadsFollowed()
    {
        // For Settings' Keyboard & Mouse page. It is no keyboard.
        OnScreen files;
        KeyboardDevices devices;
        QVERIFY(!devices.touchpad());
        QSignalSpy changed(&devices, &KeyboardDevices::touchpadChanged);
        QFile file(qEnvironmentVariable("MFRUIT_KEYBOARDS") + u"/touchpad"_s);
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.close();
        QTRY_VERIFY_WITH_TIMEOUT(devices.touchpad(), 2000);
        QVERIFY(!devices.connected() && !devices.touchScreen());
        QVERIFY(file.remove());
        QTRY_VERIFY_WITH_TIMEOUT(!devices.touchpad(), 2000);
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

    void keyboardAlwaysOpensByItself()
    {
        // Chosen on Settings' Accessibility page: with a keyboard too.
        GSettings *own = g_settings_new("org.mfruitos.desktop.a11y");
        const auto tidy = qScopeGuard([own] {
            g_settings_reset(own, "screen-keyboard-always");
            g_object_unref(own);
        });
        OnScreen files(0);
        files.plugIn();
        Keyboard keyboard;
        QVERIFY(!opensByItself());
        QTest::qWait(50);
        QCOMPARE(files.startCount(), 0);
        g_settings_set_boolean(own, "screen-keyboard-always", TRUE);
        QTRY_VERIFY(opensByItself());
        // And it is there to open.
        QTRY_COMPARE_WITH_TIMEOUT(files.startCount(), 1, 3000);
        g_settings_set_boolean(own, "screen-keyboard-always", FALSE);
        QTRY_VERIFY(!opensByItself());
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
