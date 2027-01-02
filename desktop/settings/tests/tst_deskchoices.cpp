// What the person chose for the dock, the home screen and the windows
// (DeskChoices, desktop/common), against the settings in memory: what each
// choice writes, and what is not taken.

// GLib's headers first: they use "signals" as a name, which Qt's headers make
// a keyword.
#include "gnomesettings.h"

#include "deskchoices.h"

#include <QSignalSpy>
#include <QTest>

using namespace Qt::StringLiterals;

class TestDeskChoices : public QObject
{
    Q_OBJECT

private:
    GSettings *m_own = nullptr;
    GSettings *m_windows = nullptr;

    static QString text(GSettings *settings, const char *key)
    {
        gchar *value = g_settings_get_string(settings, key);
        const QString out = QString::fromUtf8(value);
        g_free(value);
        return out;
    }

private Q_SLOTS:
    void initTestCase()
    {
        m_own = g_settings_new("org.mfruitos.desktop.dock");
        m_windows = g_settings_new("org.gnome.desktop.wm.preferences");
    }

    void init()
    {
        for (const char *key : {"size", "magnification", "with-windows", "running-apps", "home-icon-size", "edge-split"})
            g_settings_reset(m_own, key);
        g_settings_reset(m_windows, "action-double-click-titlebar");
    }

    void cleanupTestCase()
    {
        g_object_unref(m_own);
        g_object_unref(m_windows);
    }

    // As the desktop was before there was a page.
    void asItCame()
    {
        const DeskChoices choices;
        QVERIFY(choices.available());
        QVERIFY(choices.canDoubleClick());
        QCOMPARE(choices.dockSize(), 1.0);
        QCOMPARE(choices.magnification(), 1.5);
        QCOMPARE(choices.withWindows(), u"behind"_s);
        QCOMPARE(choices.runningApps(), true);
        QCOMPARE(choices.homeIconSize(), u"medium"_s);
        QCOMPARE(choices.homeIconScale(), 1.0);
        QCOMPARE(choices.doubleClick(), u"full-screen"_s);
        QCOMPARE(choices.edgeSplit(), true);
        QVERIFY(!choices.doubleClickChosen());
        QVERIFY(!choices.edgeSplitChosen());
    }

    void writes()
    {
        DeskChoices choices;
        DeskChoices other; // as the shell has it
        QSignalSpy changed(&other, &DeskChoices::changed);
        choices.setDockSize(1.3);
        choices.setMagnification(1);
        choices.setWithWindows(u"hidden"_s);
        choices.setRunningApps(false);
        choices.setHomeIconSize(u"large"_s);
        choices.setEdgeSplit(false);
        choices.setDoubleClick(u"minimise"_s);
        QTRY_COMPARE(changed.count(), 7);
        QCOMPARE(other.dockSize(), 1.3);
        QCOMPARE(other.magnification(), 1.0);
        QCOMPARE(text(m_own, "with-windows"), u"hidden"_s);
        QCOMPARE(other.runningApps(), false);
        QCOMPARE(other.homeIconScale(), 1.25);
        QVERIFY(other.edgeSplitChosen() && !other.edgeSplit());
        QCOMPARE(text(m_windows, "action-double-click-titlebar"), u"minimize"_s);
        QCOMPARE(other.doubleClick(), u"minimise"_s);
        QVERIFY(other.doubleClickChosen());
        choices.setDoubleClick(u"nothing"_s);
        QCOMPARE(text(m_windows, "action-double-click-titlebar"), u"none"_s);
        choices.setHomeIconSize(u"small"_s);
        QCOMPARE(choices.homeIconScale(), 0.8);
    }

    void notTaken()
    {
        DeskChoices choices;
        choices.setDockSize(9);
        QCOMPARE(choices.dockSize(), 2.0);
        choices.setDockSize(0);
        QCOMPARE(choices.dockSize(), 0.5);
        choices.setMagnification(0);
        QCOMPARE(choices.magnification(), 1.0);
        choices.setWithWindows(u"sideways"_s);
        QCOMPARE(choices.withWindows(), u"behind"_s);
        choices.setHomeIconSize(u"huge"_s);
        QCOMPARE(choices.homeIconSize(), u"medium"_s);
        choices.setDoubleClick(u"explode"_s);
        QCOMPARE(choices.doubleClick(), u"full-screen"_s);
        // Another program's choice that labwc has no rule of ours for.
        g_settings_set_string(m_windows, "action-double-click-titlebar", "lower");
        QCOMPARE(choices.doubleClick(), u"full-screen"_s);
    }

    void restores()
    {
        DeskChoices choices;
        choices.setDockSize(2);
        choices.setMagnification(1);
        choices.setWithWindows(u"visible"_s);
        choices.setRunningApps(false);
        choices.setHomeIconSize(u"large"_s);
        choices.setEdgeSplit(false);
        choices.restoreDock();
        QCOMPARE(choices.dockSize(), 1.0);
        QCOMPARE(choices.magnification(), 1.5);
        QCOMPARE(choices.withWindows(), u"behind"_s);
        QCOMPARE(choices.runningApps(), true);
        // The others are not the dock's.
        QCOMPARE(choices.homeIconSize(), u"large"_s);
        choices.restoreHome();
        QCOMPARE(choices.homeIconSize(), u"medium"_s);
        QCOMPARE(choices.edgeSplit(), false);
    }
};

int main(int argc, char *argv[])
{
    qputenv("GSETTINGS_BACKEND", "memory");
    qputenv("GSETTINGS_SCHEMA_DIR", TEST_SCHEMAS);
    QCoreApplication app(argc, argv);
    TestDeskChoices test;
    return QTest::qExec(&test, argc, argv);
}

#include "tst_deskchoices.moc"
