// Which screens are built in, and when an app opens in full screen by itself.
#include "builtinscreen.h"

#include <QTest>

using namespace Qt::StringLiterals;

class TestBuiltInScreen : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void names()
    {
        for (const QString &name : {u"DSI-1"_s, u"DSI-2"_s, u"eDP-1"_s, u"LVDS-1"_s})
            QVERIFY2(isBuiltInScreen(name), qPrintable(name));
        for (const QString &name : {u"HDMI-A-1"_s, u"DP-1"_s, u"HEADLESS-1"_s, u"NOOP-1"_s, QString()})
            QVERIFY2(!isBuiltInScreen(name), qPrintable(name));
    }
    // With a monitor too, the app cannot know on which one its window will be.
    void onlyBuiltIn()
    {
        QVERIFY(onlyBuiltInScreens({u"DSI-1"_s}));
        QVERIFY(onlyBuiltInScreens({u"DSI-1"_s, u"DSI-2"_s}));
        QVERIFY(!onlyBuiltInScreens({u"HDMI-A-1"_s}));
        QVERIFY(!onlyBuiltInScreens({u"DSI-1"_s, u"HDMI-A-1"_s}));
        QVERIFY(!onlyBuiltInScreens({}));
    }
};

QTEST_GUILESS_MAIN(TestBuiltInScreen)
#include "tst_builtinscreen.moc"
