// What the shell does of the choices on Settings' Keyboard & Mouse page
// (InputSettings): labwc's own files for the person, rc.xml and environment,
// against GNOME's settings in memory. And a device's values in rc.xml
// (LabwcFile::withDevice), with everything else in it left as it is.

// GLib's headers first: they use "signals" as a name, which Qt's headers make
// a keyword.
#include "gnomesettings.h"

#include "inputchoices.h"
#include "inputsettings.h"
#include "labwcfile.h"

#include <QDir>
#include <QFile>
#include <QTemporaryDir>
#include <QTest>

using namespace Qt::StringLiterals;

class TestInputSettings : public QObject
{
    Q_OBJECT

private:
    std::unique_ptr<QTemporaryDir> m_config;
    InputChoices *m_choices = nullptr;

    QString path(const char *name) const { return m_config->filePath(u"labwc/"_s + QLatin1StringView(name)); }
    QByteArray file(const char *name) const
    {
        QFile file(path(name));
        return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
    }
    void write(const char *name, const QByteArray &text) const
    {
        QFile file(path(name));
        QVERIFY(file.open(QIODevice::WriteOnly | QIODevice::Truncate));
        file.write(text);
    }
    // Long enough for the shell to have followed.
    static void settle() { QTest::qWait(InputSettings::settleMs + 80); }

private Q_SLOTS:
    void init()
    {
        m_config = std::make_unique<QTemporaryDir>();
        qputenv("XDG_CONFIG_HOME", QFile::encodeName(m_config->path()));
        QDir(m_config->path()).mkpath(u"labwc"_s);
        qunsetenv("XKB_DEFAULT_OPTIONS");
        m_choices = new InputChoices(this);
        m_choices->restoreDefaults();
        GSettings *sources = g_settings_new("org.gnome.desktop.input-sources");
        g_settings_reset(sources, "sources");
        g_settings_reset(sources, "xkb-options");
        g_object_unref(sources);
    }

    void cleanup() { delete std::exchange(m_choices, nullptr); }

    void nothingChosenNothingWritten()
    {
        const InputSettings settings;
        settle();
        QVERIFY(!QFile::exists(path("rc.xml")));
        QVERIFY(!QFile::exists(path("environment")));
    }

    void theMouse()
    {
        const InputSettings settings;
        m_choices->setPointerSpeed(0.4);
        QTRY_VERIFY(file("rc.xml").contains("<pointerSpeed>0.4</pointerSpeed>"));
        // labwc takes a category whole, so all of it is there.
        const QByteArray rc = file("rc.xml");
        QVERIFY2(rc.contains("<device category=\"non-touch\">") && rc.contains("<naturalScroll>no</naturalScroll>")
                     && rc.contains("<leftHanded>no</leftHanded>") && rc.contains("<scrollFactor>1</scrollFactor>"),
                 rc.constData());
        QVERIFY(!rc.contains("touchpad") && !rc.contains("repeatRate") && !rc.contains("doubleClickTime"));
        m_choices->setNaturalScroll(true);
        m_choices->setScrollSpeed(1.5);
        QTRY_VERIFY(file("rc.xml").contains("<scrollFactor>1.5</scrollFactor>"));
        QVERIFY(file("rc.xml").contains("<naturalScroll>yes</naturalScroll>"));
        QCOMPARE(file("rc.xml").count("<device"), 1);
        m_choices->setDoubleClick(250);
        QTRY_VERIFY(file("rc.xml").contains("<doubleClickTime>250</doubleClickTime>"));
    }

    void theTouchpad()
    {
        const InputSettings settings;
        m_choices->setTapToClick(false);
        QTRY_VERIFY(file("rc.xml").contains("<tap>no</tap>"));
        const QByteArray rc = file("rc.xml");
        QVERIFY2(rc.contains("<device category=\"touchpad\">") && rc.contains("<naturalScroll>yes</naturalScroll>"),
                 rc.constData());
        QVERIFY(!rc.contains("non-touch"));
        // The main button is the trackpad's too.
        m_choices->setLeftHanded(true);
        QTRY_COMPARE(file("rc.xml").count("<leftHanded>yes</leftHanded>"), 2);
        QCOMPARE(file("rc.xml").count("<device"), 2);
    }

    void theRepeat()
    {
        const InputSettings settings;
        m_choices->setRepeatInterval(15);
        QTRY_VERIFY(file("rc.xml").contains("<repeatRate>67</repeatRate>"));
        QVERIFY(file("rc.xml").contains("<repeatDelay>500</repeatDelay>"));
        m_choices->setRepeatDelay(250);
        QTRY_VERIFY(file("rc.xml").contains("<repeatDelay>250</repeatDelay>"));
        GSettings *keyboard = g_settings_new("org.gnome.desktop.peripherals.keyboard");
        g_settings_set_boolean(keyboard, "repeat", FALSE);
        QTRY_VERIFY(file("rc.xml").contains("<repeatRate>0</repeatRate>"));
        g_object_unref(keyboard);
    }

    void theLayout()
    {
        write("environment", "XKB_DEFAULT_MODEL=pc105\nXKB_DEFAULT_LAYOUT=au\nXKB_DEFAULT_VARIANT=\n"
                             "XKB_DEFAULT_OPTIONS=compose:ralt\nXCURSOR_SIZE=24\n");
        const InputSettings settings;
        m_choices->setLayout(u"us+dvorak"_s);
        // What else is there stays.
        QTRY_COMPARE(file("environment"),
                     QByteArray("XKB_DEFAULT_MODEL=pc105\nXKB_DEFAULT_LAYOUT=us\nXKB_DEFAULT_VARIANT=dvorak\n"
                                "XKB_DEFAULT_OPTIONS=compose:ralt\nXCURSOR_SIZE=24\n"));
        m_choices->setLayout(u"gb"_s);
        QTRY_VERIFY(file("environment").contains("XKB_DEFAULT_LAYOUT=gb\nXKB_DEFAULT_VARIANT=\n"));
        QVERIFY(!QFile::exists(path("rc.xml")));
    }

    // Commands and most passwords need a to z: English beside it, with Super
    // and Space.
    void aLayoutWithoutLatinLetters()
    {
        const InputSettings settings;
        m_choices->setLayout(u"ru"_s);
        QTRY_COMPARE(file("environment"), QByteArray("XKB_DEFAULT_LAYOUT=ru,us\nXKB_DEFAULT_VARIANT=,\n"
                                                     "XKB_DEFAULT_OPTIONS=grp:win_space_toggle\n"));
        m_choices->setCapsLock(u"escape"_s);
        QTRY_VERIFY(file("environment").contains("XKB_DEFAULT_OPTIONS=caps:escape,grp:win_space_toggle\n"));
        m_choices->setLayout(u"de"_s);
        QTRY_COMPARE(file("environment"), QByteArray("XKB_DEFAULT_LAYOUT=de\nXKB_DEFAULT_VARIANT=\n"
                                                     "XKB_DEFAULT_OPTIONS=caps:escape\n"));
    }

    // Set by another program: its own affair how they are switched.
    void severalLayouts()
    {
        const InputSettings settings;
        GSettings *sources = g_settings_new("org.gnome.desktop.input-sources");
        GVariant *two = g_variant_parse(nullptr, "[('xkb', 'us+intl'), ('xkb', 'gr')]", nullptr, nullptr, nullptr);
        QVERIFY(g_settings_set_value(sources, "sources", two));
        QTRY_VERIFY(file("environment").contains("XKB_DEFAULT_LAYOUT=us,gr\nXKB_DEFAULT_VARIANT=intl,\n"));
        g_object_unref(sources);
    }

    // Only the options: the layout stays whose it was.
    void theOptions()
    {
        // What the system says of Caps Lock gives way: the page says it is plain.
        qputenv("XKB_DEFAULT_OPTIONS", "terminate:ctrl_alt_bksp,ctrl:nocaps");
        write("environment", "XKB_DEFAULT_LAYOUT=au\n");
        const InputSettings settings;
        m_choices->setSwapControl(true);
        QTRY_COMPARE(file("environment"), QByteArray("XKB_DEFAULT_LAYOUT=au\nXKB_DEFAULT_OPTIONS=terminate:ctrl_alt_bksp,"
                                                     "ctrl:swap_lwin_lctl,ctrl:swap_rwin_rctl\n"));
        // And off again: what the system says is left.
        m_choices->setSwapControl(false);
        QTRY_COMPARE(file("environment"),
                     QByteArray("XKB_DEFAULT_LAYOUT=au\nXKB_DEFAULT_OPTIONS=terminate:ctrl_alt_bksp\n"));
    }

    void whenItStarts()
    {
        // The person's own file, and nothing chosen: theirs.
        const QByteArray own = "<labwc_config><libinput><device category=\"non-touch\">"
                               "<pointerSpeed>-0.7</pointerSpeed></device></libinput></labwc_config>\n";
        write("rc.xml", own);
        {
            const InputSettings settings;
            settle();
            QCOMPARE(file("rc.xml"), own);
            // Something else chosen does not touch it either.
            m_choices->setRepeatDelay(250);
            QTRY_VERIFY(file("rc.xml").contains("<repeatDelay>250</repeatDelay>"));
            QVERIFY(file("rc.xml").contains("<pointerSpeed>-0.7</pointerSpeed>"));
        }
        // Chosen while the shell did not run.
        m_choices->setPointerSpeed(1);
        const InputSettings settings;
        QVERIFY(file("rc.xml").contains("<pointerSpeed>1</pointerSpeed>"));
        QCOMPARE(file("rc.xml").count("<pointerSpeed>"), 1);
    }

    void restored()
    {
        const InputSettings settings;
        m_choices->setPointerSpeed(1);
        m_choices->setTapToClick(false);
        m_choices->setRepeatInterval(120);
        m_choices->setDoubleClick(900);
        QTRY_VERIFY(file("rc.xml").contains("<doubleClickTime>900</doubleClickTime>"));
        m_choices->restoreDefaults();
        QTRY_VERIFY(file("rc.xml").contains("<doubleClickTime>400</doubleClickTime>"));
        const QByteArray rc = file("rc.xml");
        QVERIFY2(rc.contains("<pointerSpeed>0</pointerSpeed>") && rc.contains("<tap>yes</tap>")
                     && rc.contains("<repeatRate>33</repeatRate>"),
                 rc.constData());
    }

    void whatIsNotXmlStays()
    {
        write("rc.xml", "<labwc_config>");
        const InputSettings settings;
        m_choices->setPointerSpeed(1);
        m_choices->setLayout(u"de"_s);
        QTRY_VERIFY(file("environment").contains("XKB_DEFAULT_LAYOUT=de"));
        QCOMPARE(file("rc.xml"), QByteArray("<labwc_config>"));
    }

    void deviceInTheFile_data()
    {
        QTest::addColumn<QByteArray>("before");
        QTest::addColumn<QByteArray>("after");
        const QByteArray ours = "<device category=\"touchpad\">\n      <tap>no</tap>\n    </device>";
        QTest::newRow("no libinput") << QByteArray("<labwc_config>\n  <core/>\n</labwc_config>\n")
                                     << QByteArray("<labwc_config>\n  <core/>\n  <libinput>\n    " + ours
                                                   + "\n  </libinput>\n</labwc_config>\n");
        QTest::newRow("another device")
            << QByteArray("<labwc_config>\n  <libinput>\n    <device category=\"touch\"/>\n  </libinput>\n</labwc_config>\n")
            << QByteArray("<labwc_config>\n  <libinput>\n    <device category=\"touch\"/>\n    " + ours
                          + "\n  </libinput>\n</labwc_config>\n");
        QTest::newRow("empty libinput") << QByteArray("<labwc_config><libinput/></labwc_config>")
                                        << QByteArray("<labwc_config><libinput>\n    " + ours
                                                      + "\n  </libinput></labwc_config>");
        QTest::newRow("its value changed")
            << QByteArray("<labwc_config><!-- Mine --><libinput><device category=\"TouchPad\"><dragLock>yes</dragLock>"
                          "<tap>yes</tap><!-- é --></device></libinput></labwc_config>")
            << QByteArray("<labwc_config><!-- Mine --><libinput><device category=\"TouchPad\"><dragLock>yes</dragLock>"
                          "<tap>no</tap><!-- é --></device></libinput></labwc_config>");
        QTest::newRow("its value missing")
            << QByteArray("<labwc_config><libinput><device category=\"touchpad\"><dragLock>yes</dragLock></device>"
                          "</libinput></labwc_config>")
            << QByteArray("<labwc_config><libinput><device category=\"touchpad\"><dragLock>yes</dragLock>"
                          "<tap>no</tap></device></libinput></labwc_config>");
        QTest::newRow("the last one counts")
            << QByteArray("<labwc_config><libinput><device category=\"touchpad\"><tap>yes</tap></device>"
                          "<device category=\"touchpad\"><tap>yes</tap></device></libinput></labwc_config>")
            << QByteArray("<labwc_config><libinput><device category=\"touchpad\"><tap>yes</tap></device>"
                          "<device category=\"touchpad\"><tap>no</tap></device></libinput></labwc_config>");
        const QByteArray same = "<labwc_config><libinput><device category=\"touchpad\"><tap>no</tap></device></libinput>"
                                "</labwc_config>";
        QTest::newRow("so already") << same << same;
    }

    void deviceInTheFile()
    {
        QFETCH(const QByteArray, before);
        QFETCH(const QByteArray, after);
        const std::optional<QByteArray> out = LabwcFile::withDevice(before, u"touchpad"_s, {{u"tap"_s, u"no"_s}});
        QVERIFY(out.has_value());
        QCOMPARE(*out, after);
        // And it is read back.
        QCOMPARE(*LabwcFile::withDevice(*out, u"touchpad"_s, {{u"tap"_s, u"no"_s}}), after);
    }

    void deviceInANewFile()
    {
        const std::optional<QByteArray> out =
            LabwcFile::withDevice(QByteArray(), u"touchpad"_s, {{u"tap"_s, u"no"_s}, {u"naturalScroll"_s, u"yes"_s}});
        QVERIFY(out && out->startsWith("<?xml"));
        QVERIFY2(out->contains("<device category=\"touchpad\">\n      <tap>no</tap>\n      "
                               "<naturalScroll>yes</naturalScroll>\n    </device>"),
                 out->constData());
        QCOMPARE(LabwcFile::withDevice("<labwc_config/>", u"touchpad"_s, {{u"tap"_s, u"no"_s}}),
                 LabwcFile::withDevice(QByteArray(), u"touchpad"_s, {{u"tap"_s, u"no"_s}}));
        QVERIFY(!LabwcFile::withDevice("<labwc_config>", u"touchpad"_s, {{u"tap"_s, u"no"_s}}));
    }
};

int main(int argc, char **argv)
{
    qputenv("GSETTINGS_SCHEMA_DIR", TEST_SCHEMAS);
    qputenv("GSETTINGS_BACKEND", "memory");
    // Nobody's compositor is asked to read anything.
    qunsetenv("LABWC_PID");
    QCoreApplication app(argc, argv);
    TestInputSettings test;
    return QTest::qExec(&test, argc, argv);
}

#include "tst_inputsettings.moc"
