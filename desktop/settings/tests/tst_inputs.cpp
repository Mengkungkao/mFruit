// What the person chose for the mouse, the trackpad and the keyboard
// (InputChoices, desktop/common), against GNOME's settings in memory: what
// each choice writes, what values out of range become, and that other
// programs' choices stay. And the list of keyboard layouts (KeyboardLayouts).

// GLib's headers first: they use "signals" as a name, which Qt's headers make
// a keyword.
#include "gnomesettings.h"

#include "inputchoices.h"
#include "keyboardlayouts.h"

#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>

using namespace Qt::StringLiterals;

class TestInputs : public QObject
{
    Q_OBJECT

private:
    GSettings *m_mouse = nullptr;
    GSettings *m_touchpad = nullptr;
    GSettings *m_keyboard = nullptr;
    GSettings *m_sources = nullptr;
    GSettings *m_own = nullptr;

    QString text(GSettings *settings, const char *key) const
    {
        GVariant *value = g_settings_get_value(settings, key);
        gchar *printed = g_variant_print(value, FALSE);
        const QString out = QString::fromUtf8(printed);
        g_free(printed);
        g_variant_unref(value);
        return out;
    }

    void write(GSettings *settings, const char *key, const char *value) const
    {
        GVariant *parsed = g_variant_parse(nullptr, value, nullptr, nullptr, nullptr);
        QVERIFY(parsed);
        QVERIFY(g_settings_set_value(settings, key, parsed));
    }

private Q_SLOTS:
    void initTestCase()
    {
        m_mouse = g_settings_new("org.gnome.desktop.peripherals.mouse");
        m_touchpad = g_settings_new("org.gnome.desktop.peripherals.touchpad");
        m_keyboard = g_settings_new("org.gnome.desktop.peripherals.keyboard");
        m_sources = g_settings_new("org.gnome.desktop.input-sources");
        m_own = g_settings_new("org.mfruitos.desktop.input");
    }

    void init()
    {
        for (const char *key : {"speed", "natural-scroll", "left-handed", "double-click"})
            g_settings_reset(m_mouse, key);
        for (const char *key : {"tap-to-click", "natural-scroll"})
            g_settings_reset(m_touchpad, key);
        for (const char *key : {"repeat", "repeat-interval", "delay"})
            g_settings_reset(m_keyboard, key);
        for (const char *key : {"sources", "xkb-options"})
            g_settings_reset(m_sources, key);
        g_settings_reset(m_own, "scroll-speed");
    }

    void cleanupTestCase()
    {
        for (GSettings *settings : {m_mouse, m_touchpad, m_keyboard, m_sources, m_own})
            g_object_unref(settings);
    }

    void atFirst()
    {
        const InputChoices choices;
        QVERIFY(choices.available());
        QVERIFY(choices.canScrollSpeed());
        QCOMPARE(choices.pointerSpeed(), 0.0);
        QCOMPARE(choices.scrollSpeed(), 1.0);
        QVERIFY(!choices.naturalScroll());
        QVERIFY(!choices.leftHanded());
        QCOMPARE(choices.doubleClick(), 400);
        QVERIFY(choices.tapToClick());
        QVERIFY(choices.touchpadNaturalScroll());
        QVERIFY(choices.repeats());
        QCOMPARE(choices.repeatInterval(), 30);
        QCOMPARE(choices.repeatDelay(), 500);
        QCOMPARE(choices.layout(), QString());
        QCOMPARE(choices.capsLock(), u"caps"_s);
        QVERIFY(!choices.swapControl());
        QVERIFY(!choices.customised());
        QVERIFY(!choices.mouseChosen() && !choices.doubleClickChosen() && !choices.touchpadChosen()
                && !choices.repeatChosen() && !choices.layoutChosen() && !choices.optionsChosen());
    }

    void writesTheMouse()
    {
        InputChoices choices;
        QSignalSpy changes(&choices, &InputChoices::changed);
        choices.setPointerSpeed(0.4);
        QCOMPARE(g_settings_get_double(m_mouse, "speed"), 0.4);
        choices.setScrollSpeed(2);
        QCOMPARE(g_settings_get_double(m_own, "scroll-speed"), 2.0);
        choices.setNaturalScroll(true);
        QVERIFY(g_settings_get_boolean(m_mouse, "natural-scroll"));
        choices.setLeftHanded(true);
        QVERIFY(g_settings_get_boolean(m_mouse, "left-handed"));
        QVERIFY(choices.mouseChosen() && !choices.doubleClickChosen() && !choices.touchpadChosen());
        choices.setDoubleClick(250);
        QCOMPARE(g_settings_get_int(m_mouse, "double-click"), 250);
        QVERIFY(choices.doubleClickChosen());
        QTRY_VERIFY(changes.count() >= 5);
        QVERIFY(choices.customised());
        // Out of range.
        choices.setPointerSpeed(-3);
        QCOMPARE(choices.pointerSpeed(), -1.0);
        choices.setScrollSpeed(50);
        QCOMPARE(choices.scrollSpeed(), 10.0);
        choices.setDoubleClick(5);
        QCOMPARE(choices.doubleClick(), 100);
    }

    void writesTheTouchpad()
    {
        InputChoices choices;
        choices.setTapToClick(false);
        QVERIFY(!g_settings_get_boolean(m_touchpad, "tap-to-click"));
        choices.setTouchpadNaturalScroll(false);
        QVERIFY(!g_settings_get_boolean(m_touchpad, "natural-scroll"));
        // The mouse's is another.
        QVERIFY(choices.touchpadChosen() && !choices.mouseChosen());
    }

    void writesTheRepeat()
    {
        InputChoices choices;
        choices.setRepeatInterval(15);
        QCOMPARE(g_settings_get_uint(m_keyboard, "repeat-interval"), 15u);
        choices.setRepeatDelay(250);
        QCOMPARE(g_settings_get_uint(m_keyboard, "delay"), 250u);
        QVERIFY(choices.repeatChosen());
        choices.setRepeatInterval(0);
        QCOMPARE(choices.repeatInterval(), 10);
        choices.setRepeatDelay(0);
        QCOMPARE(choices.repeatDelay(), 100);
        // Turned off elsewhere; choosing how fast turns it on again.
        g_settings_set_boolean(m_keyboard, "repeat", FALSE);
        QVERIFY(!choices.repeats());
        choices.setRepeatInterval(30);
        QVERIFY(choices.repeats());
    }

    void writesTheLayout()
    {
        InputChoices choices;
        choices.setLayout(u"us+dvorak"_s);
        QCOMPARE(text(m_sources, "sources"), u"[('xkb', 'us+dvorak')]"_s);
        QCOMPARE(choices.layout(), u"us+dvorak"_s);
        QVERIFY(choices.layoutChosen());
        // No layout at all is no choice.
        choices.setLayout(QString());
        QVERIFY(!choices.layoutChosen());
        QCOMPARE(choices.layout(), QString());
        // Two that another program set, and an input method, which is none.
        write(m_sources, "sources", "[('ibus', 'mozc-jp'), ('xkb', 'au'), ('xkb', 'de')]");
        QCOMPARE(choices.layout(), u"au"_s);
        QCOMPARE(choices.layouts(), QStringList({u"au"_s, u"de"_s}));
    }

    void writesCapsLockAndControl()
    {
        InputChoices choices;
        write(m_sources, "xkb-options", "['compose:ralt', 'ctrl:nocaps']");
        // By its other name.
        QCOMPARE(choices.capsLock(), u"control"_s);
        choices.setCapsLock(u"escape"_s);
        QCOMPARE(text(m_sources, "xkb-options"), u"['compose:ralt', 'caps:escape']"_s);
        QCOMPARE(choices.capsLock(), u"escape"_s);
        choices.setSwapControl(true);
        QCOMPARE(text(m_sources, "xkb-options"),
                 u"['compose:ralt', 'caps:escape', 'ctrl:swap_lwin_lctl', 'ctrl:swap_rwin_rctl']"_s);
        QVERIFY(choices.swapControl());
        choices.setCapsLock(u"none"_s);
        QVERIFY(choices.options().contains(u"caps:none"_s) && !choices.options().contains(u"caps:escape"_s));
        choices.setCapsLock(u"control"_s);
        QVERIFY(choices.options().contains(u"caps:ctrl_modifier"_s));
        choices.setCapsLock(u"what"_s);
        QCOMPARE(choices.capsLock(), u"control"_s);
        choices.setCapsLock(u"caps"_s);
        choices.setSwapControl(false);
        QCOMPARE(text(m_sources, "xkb-options"), u"['compose:ralt']"_s);
    }

    void restores()
    {
        InputChoices choices;
        choices.setPointerSpeed(1);
        choices.setScrollSpeed(3);
        choices.setNaturalScroll(true);
        choices.setLeftHanded(true);
        choices.setDoubleClick(200);
        choices.setTapToClick(false);
        choices.setTouchpadNaturalScroll(false);
        choices.setRepeatInterval(15);
        choices.setRepeatDelay(200);
        choices.setCapsLock(u"none"_s);
        choices.setSwapControl(true);
        choices.setLayout(u"gb"_s);
        write(m_sources, "xkb-options", "['compose:ralt', 'caps:none']");
        choices.restoreDefaults();
        QVERIFY(!choices.customised());
        QCOMPARE(choices.pointerSpeed(), 0.0);
        QCOMPARE(choices.scrollSpeed(), 1.0);
        QCOMPARE(choices.repeatInterval(), 30);
        QCOMPARE(choices.capsLock(), u"caps"_s);
        // What Settings has no row for, and the layout.
        QCOMPARE(choices.options(), QStringList(u"compose:ralt"_s));
        QCOMPARE(choices.layout(), u"gb"_s);
    }

    void followsOthers()
    {
        InputChoices choices;
        QSignalSpy changes(&choices, &InputChoices::changed);
        g_settings_set_boolean(m_touchpad, "tap-to-click", FALSE);
        QTRY_COMPARE(changes.count(), 1);
        write(m_sources, "sources", "[('xkb', 'fr')]");
        QTRY_COMPARE(changes.count(), 2);
    }

    void layoutList()
    {
        QTemporaryDir dir;
        const QString path = dir.filePath(u"evdev.lst"_s);
        QFile file(path);
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.write("! model\n  pc105           Generic 105-key PC\n\n"
                   "! layout\n  us              English (US)\n  au              English (Australian)\n"
                   "  fr              French\n  custom          A user-defined custom Layout\n\n"
                   "! variant\n  dvorak          us: English (Dvorak)\n  bepo            fr: French (BEPO)\n\n"
                   "! option\n  caps                 Caps Lock behavior\n  caps:none            Caps Lock is disabled\n");
        file.close();
        KeyboardLayouts layouts;
        layouts.setFile(path);
        const auto ids = [&layouts](const QString &query) {
            QStringList out;
            for (const QVariant &layout : layouts.matching(query))
                out << layout.toMap()[u"id"_s].toString();
            return out.join(u' ');
        };
        QCOMPARE(ids(QString()), u"au us+dvorak us fr fr+bepo"_s);
        QCOMPARE(ids(u"dvo"_s), u"us+dvorak"_s);
        QCOMPARE(ids(u"eng"_s), u"au us+dvorak us"_s);
        // By its code, too.
        QCOMPARE(ids(u"au"_s), u"au"_s);
        QCOMPARE(ids(u"zzz"_s), QString());
        QCOMPARE(layouts.name(u"us+dvorak"_s), u"English (Dvorak)"_s);
        QCOMPARE(layouts.name(u"au"_s), u"English (Australian)"_s);
        QCOMPARE(layouts.name(u"xx+yy"_s), u"xx+yy"_s);
        QCOMPARE(layouts.name(QString()), QString());
        layouts.setFile(dir.filePath(u"none"_s));
        QCOMPARE(ids(QString()), QString());
    }

    void installedLayouts()
    {
        if (!QFile::exists(u"/usr/share/X11/xkb/rules/evdev.lst"_s))
            QSKIP("xkb-data is not installed");
        const KeyboardLayouts layouts;
        QVERIFY(layouts.matching(QString()).size() > 300);
        // Its exact words change with xkb-data.
        QVERIFY(layouts.name(u"au"_s).startsWith(u"English (Austral"_s));
        // Passwords and commands need a to z.
        for (const QString &latin : {u"us"_s, u"au"_s, u"fr"_s, u"de"_s, u"us+dvorak"_s, u"tr"_s, u"pl"_s})
            QVERIFY2(KeyboardLayouts::typesLatin(latin), qPrintable(latin));
        for (const QString &other : {u"ru"_s, u"gr"_s, u"ara"_s, u"il"_s, u"th"_s, u"ua"_s})
            QVERIFY2(!KeyboardLayouts::typesLatin(other), qPrintable(other));
        // One there is not.
        QVERIFY(!KeyboardLayouts::typesLatin(u"nowhere"_s));
    }
};

int main(int argc, char **argv)
{
    // GNOME's settings as the tests have them, in memory: nobody's own.
    qputenv("GSETTINGS_SCHEMA_DIR", TEST_SCHEMAS);
    qputenv("GSETTINGS_BACKEND", "memory");
    QCoreApplication app(argc, argv);
    TestInputs test;
    return QTest::qExec(&test, argc, argv);
}

#include "tst_inputs.moc"
