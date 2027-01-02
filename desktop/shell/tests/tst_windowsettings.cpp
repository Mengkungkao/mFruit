// What the shell does of the windows' choices on Settings' Desktop & Dock
// page (WindowSettings): labwc's rc.xml for the person, with everything else
// in it left as it is, against the settings in memory.

// GLib's headers first: they use "signals" as a name, which Qt's headers make
// a keyword.
#include "gnomesettings.h"

#include "deskchoices.h"
#include "windowsettings.h"

#include <QDir>
#include <QFile>
#include <QGuiApplication>
#include <QRegularExpression>
#include <QTemporaryDir>
#include <QTest>
#include <QXmlStreamReader>

using namespace Qt::StringLiterals;

class TestWindowSettings : public QObject
{
    Q_OBJECT

private:
    std::unique_ptr<QTemporaryDir> m_config;
    const QByteArray m_minimise = "<context name=\"Title\"><mousebind button=\"Left\" action=\"DoubleClick\">"
                                  "<action name=\"Iconify\"/></mousebind></context>";

    QString path() const { return m_config->filePath(u"labwc/rc.xml"_s); }
    QByteArray file() const
    {
        QFile file(path());
        return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
    }
    static bool isXml(const QByteArray &text)
    {
        QXmlStreamReader reader(text);
        while (!reader.atEnd())
            reader.readNext();
        return !reader.hasError();
    }
    static void settle() { QTest::qWait(WindowSettings::settleMs + 80); }

private Q_SLOTS:
    void init()
    {
        m_config = std::make_unique<QTemporaryDir>();
        qputenv("XDG_CONFIG_HOME", QFile::encodeName(m_config->path()));
        GSettings *own = g_settings_new("org.mfruitos.desktop.dock");
        g_settings_reset(own, "edge-split");
        g_object_unref(own);
        GSettings *windows = g_settings_new("org.gnome.desktop.wm.preferences");
        g_settings_reset(windows, "action-double-click-titlebar");
        g_object_unref(windows);
    }

    void nothingChosenNothingWritten()
    {
        const WindowSettings settings;
        DeskChoices choices;
        // The dock's are not labwc's.
        choices.setDockSize(1.3);
        settle();
        QVERIFY(!QFile::exists(path()));
        choices.restoreDock();
    }

    void follows()
    {
        const WindowSettings settings;
        DeskChoices choices;
        choices.setDoubleClick(u"minimise"_s);
        QTRY_VERIFY(file().contains(m_minimise));
        QVERIFY(!file().contains("snapping"));
        choices.setEdgeSplit(false);
        QTRY_VERIFY(file().contains("<range inner=\"0\" outer=\"0\"/>"));
        QVERIFY(file().contains(m_minimise));
        choices.setEdgeSplit(true);
        QTRY_VERIFY(file().contains("<range inner=\"10\" outer=\"10\"/>"));
        QCOMPARE(file().count("<range"), 1);
        choices.setDoubleClick(u"nothing"_s);
        QTRY_VERIFY(file().contains("<action name=\"None\"/>"));
        choices.setDoubleClick(u"full-screen"_s);
        QTRY_VERIFY(file().contains("<action name=\"ToggleMaximize\"/>"));
        QCOMPARE(file().count("<context"), 1);
        QVERIFY2(isXml(file()), file().constData());
    }

    void chosenBeforeItRan()
    {
        DeskChoices choices;
        choices.setEdgeSplit(false);
        const WindowSettings settings;
        QVERIFY(file().contains("<range inner=\"0\" outer=\"0\"/>"));
        QVERIFY(!file().contains("<context"));
    }

    // The person's own rules stay, and ours comes after them, so it wins.
    void besideThePersonsOwn()
    {
        const QByteArray mine = "<?xml version=\"1.0\"?>\n<!-- mine -->\n<labwc_config>\n  <mouse>\n"
                                "    <context name=\"Title\">\n      <mousebind button=\"Middle\" action=\"Click\">"
                                "<action name=\"Lower\"/></mousebind>\n    </context>\n"
                                "  </mouse>\n  <theme><name>Mine</name></theme>\n</labwc_config>\n";
        const QByteArray next = WindowSettings::withDoubleClick(mine, u"minimise"_s).value();
        QVERIFY2(isXml(next), next.constData());
        QVERIFY(next.indexOf(m_minimise) > next.indexOf("Lower"));
        QByteArray without = next;
        without.replace("    " + m_minimise + "\n", "");
        QCOMPARE(without, mine);
        // Again is the very same, and back leaves one.
        QCOMPARE(WindowSettings::withDoubleClick(next, u"minimise"_s).value(), next);
        QCOMPARE(WindowSettings::withDoubleClick(next, u"nothing"_s).value().count("DoubleClick"), 1);
        const QByteArray split = WindowSettings::withEdgeSplit(next, false).value();
        QVERIFY2(isXml(split), split.constData());
        QVERIFY(split.contains("<snapping>") && split.contains("<name>Mine</name>"));
    }

    void ranges_data()
    {
        QTest::addColumn<QByteArray>("before");
        QTest::newRow("no file") << QByteArray();
        QTest::newRow("nothing in it") << QByteArray("<labwc_config/>\n");
        QTest::newRow("an empty section") << QByteArray("<labwc_config><snapping/></labwc_config>\n");
        QTest::newRow("elements") << QByteArray("<labwc_config><snapping><range><inner>5</inner><outer>7</outer></range>"
                                                "<topMaximize>no</topMaximize></snapping></labwc_config>\n");
        QTest::newRow("a number") << QByteArray("<labwc_config>\n<snapping>\n<range>20</range>\n</snapping>\n</labwc_config>");
    }
    void ranges()
    {
        QFETCH(QByteArray, before);
        const QByteArray after = WindowSettings::withEdgeSplit(before, false).value();
        QVERIFY2(isXml(after), after.constData());
        QCOMPARE(after.count("<range"), 1);
        QCOMPARE(after.count("<snapping"), 1);
        QVERIFY2(after.contains("<range inner=\"0\" outer=\"0\"/>"), after.constData());
        QCOMPARE(after.contains("topMaximize"), before.contains("topMaximize"));
    }

    void notXml()
    {
        QDir().mkpath(m_config->filePath(u"labwc"_s));
        QFile out(path());
        QVERIFY(out.open(QIODevice::WriteOnly));
        out.write("<labwc_config><mouse>");
        out.close();
        DeskChoices choices;
        choices.setDoubleClick(u"nothing"_s);
        QTest::ignoreMessage(QtWarningMsg, QRegularExpression(u"it is not XML"_s));
        const WindowSettings settings;
        QCOMPARE(file(), QByteArray("<labwc_config><mouse>"));
    }
};

int main(int argc, char **argv)
{
    qputenv("GSETTINGS_BACKEND", "memory");
    qputenv("GSETTINGS_SCHEMA_DIR", TEST_SCHEMAS);
    // No compositor to tell.
    qunsetenv("LABWC_PID");
    QGuiApplication app(argc, argv);
    TestWindowSettings test;
    return QTest::qExec(&test, argc, argv);
}

#include "tst_windowsettings.moc"
