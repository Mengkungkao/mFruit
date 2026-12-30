// What the person chose to see, read and hear the desktop better
// (AccessChoices, desktop/common), against GNOME's settings in memory: what
// each choice writes, that a change made elsewhere is announced, and what
// values out of range become. And whether there is an on-screen keyboard to
// choose anything about.

// GLib's headers first: they use "signals" as a name, which Qt's headers make
// a keyword.
#include "gnomesettings.h"

#include "accesschoices.h"
#include "screenkeyboard.h"

#include <QDir>
#include <QFile>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>

using namespace Qt::StringLiterals;

class TestAccessibility : public QObject
{
    Q_OBJECT

private:
    GSettings *m_interface = nullptr;
    GSettings *m_contrast = nullptr;
    GSettings *m_magnifier = nullptr;
    GSettings *m_own = nullptr;

private Q_SLOTS:
    void initTestCase()
    {
        m_interface = g_settings_new("org.gnome.desktop.interface");
        m_contrast = g_settings_new("org.gnome.desktop.a11y.interface");
        m_magnifier = g_settings_new("org.gnome.desktop.a11y.magnifier");
        m_own = g_settings_new("org.mfruitos.desktop.a11y");
    }

    void init()
    {
        for (const char *key : {"text-scaling-factor", "cursor-size", "enable-animations"})
            g_settings_reset(m_interface, key);
        g_settings_reset(m_contrast, "high-contrast");
        g_settings_reset(m_magnifier, "lens-mode");
        g_settings_reset(m_own, "screen-keyboard-always");
    }

    void cleanupTestCase()
    {
        for (GSettings *settings : {m_interface, m_contrast, m_magnifier, m_own})
            g_object_unref(settings);
    }

    void atFirst()
    {
        const AccessChoices choices;
        QVERIFY(choices.available());
        QCOMPARE(choices.textScale(), 1.0);
        QCOMPARE(choices.pointerSize(), 24);
        QVERIFY(!choices.reduceMotion());
        QVERIFY(!choices.highContrast());
        QVERIFY(!choices.zoomLens());
        QVERIFY(!choices.keyboardAlways());
    }

    void writes()
    {
        AccessChoices choices;
        QSignalSpy changes(&choices, &AccessChoices::changed);
        choices.setTextScale(1.25);
        QCOMPARE(g_settings_get_double(m_interface, "text-scaling-factor"), 1.25);
        QCOMPARE(choices.textScale(), 1.25);
        choices.setPointerSize(48);
        QCOMPARE(g_settings_get_int(m_interface, "cursor-size"), 48);
        QCOMPARE(choices.pointerSize(), 48);
        // GNOME's key says the opposite.
        choices.setReduceMotion(true);
        QVERIFY(!g_settings_get_boolean(m_interface, "enable-animations"));
        QVERIFY(choices.reduceMotion());
        choices.setHighContrast(true);
        QVERIFY(g_settings_get_boolean(m_contrast, "high-contrast"));
        QVERIFY(choices.highContrast());
        choices.setZoomLens(true);
        QVERIFY(g_settings_get_boolean(m_magnifier, "lens-mode"));
        QVERIFY(choices.zoomLens());
        choices.setKeyboardAlways(true);
        QVERIFY(g_settings_get_boolean(m_own, "screen-keyboard-always"));
        QVERIFY(choices.keyboardAlways());
        QTRY_COMPARE(changes.count(), 6);
        // The same again is no change.
        choices.setPointerSize(48);
        choices.setHighContrast(true);
        QTest::qWait(20);
        QCOMPARE(changes.count(), 6);
        choices.setReduceMotion(false);
        QVERIFY(g_settings_get_boolean(m_interface, "enable-animations"));
    }

    // `gsettings set`, or another program.
    void followsOthers()
    {
        const AccessChoices choices;
        QSignalSpy changes(&choices, &AccessChoices::changed);
        g_settings_set_double(m_interface, "text-scaling-factor", 1.5);
        QTRY_COMPARE(changes.count(), 1);
        QCOMPARE(choices.textScale(), 1.5);
        g_settings_set_boolean(m_contrast, "high-contrast", TRUE);
        QTRY_COMPARE(changes.count(), 2);
        g_settings_set_boolean(m_magnifier, "lens-mode", TRUE);
        QTRY_COMPARE(changes.count(), 3);
        g_settings_set_boolean(m_own, "screen-keyboard-always", TRUE);
        QTRY_COMPARE(changes.count(), 4);
        // What it does not know is nothing to it.
        g_settings_set_string(m_interface, "gtk-theme", "Other");
        QTest::qWait(20);
        QCOMPARE(changes.count(), 4);
        g_settings_reset(m_interface, "gtk-theme");
    }

    // The apps are laid out for text from 100% to 150%, and a pointer of no
    // size could not be seen.
    void outOfRange()
    {
        AccessChoices choices;
        g_settings_set_double(m_interface, "text-scaling-factor", 3);
        QCOMPARE(choices.textScale(), 1.5);
        g_settings_set_double(m_interface, "text-scaling-factor", 0.75);
        QCOMPARE(choices.textScale(), 1.0);
        choices.setTextScale(9);
        QCOMPARE(g_settings_get_double(m_interface, "text-scaling-factor"), 1.5);
        g_settings_set_int(m_interface, "cursor-size", 0);
        QCOMPARE(choices.pointerSize(), 24);
        g_settings_set_int(m_interface, "cursor-size", 4000);
        QCOMPARE(choices.pointerSize(), 96);
        choices.setPointerSize(-1);
        QCOMPARE(g_settings_get_int(m_interface, "cursor-size"), 24);
    }

    // raspi-config takes the autostart file away to turn the keyboard off.
    void keyboardOffered()
    {
        QTemporaryDir dir;
        const QString autostart = dir.filePath(u"squeekboard.desktop"_s);
        const QString program = dir.filePath(u"squeekboard"_s);
        QVERIFY(!ScreenKeyboard::offered(autostart, program));
        for (const QString &path : {autostart, program}) {
            QFile file(path);
            QVERIFY(file.open(QIODevice::WriteOnly));
        }
        QVERIFY(!ScreenKeyboard::offered(autostart, program));
        QVERIFY(QFile::setPermissions(program, QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner));
        QVERIFY(ScreenKeyboard::offered(autostart, program));
        QVERIFY(QFile::remove(autostart));
        QVERIFY(!ScreenKeyboard::offered(autostart, program));
    }
};

int main(int argc, char *argv[])
{
    // Before anything reads a setting.
    qputenv("GSETTINGS_BACKEND", "memory");
    qputenv("GSETTINGS_SCHEMA_DIR", TEST_SCHEMAS);
    QCoreApplication app(argc, argv);
    TestAccessibility test;
    return QTest::qExec(&test, argc, argv);
}

#include "tst_accessibility.moc"
