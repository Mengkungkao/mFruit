// The password window of the plugin for Pi-Apps: what it says and gives sudo.
#include "passwordwindow.h"
#include "testbus.h"
#include "testcatalogue.h"

#include <QQmlExtensionPlugin>
#include <QQuickItem>
#include <QSignalSpy>
#include <QTest>

Q_IMPORT_QML_PLUGIN(MFruit_StorePasswordPlugin)

using namespace Qt::StringLiterals;

class TestPassword : public QObject
{
    Q_OBJECT

    static QObject *part(const PasswordWindow &window, const char *name)
    {
        return window.window()->findChild<QObject *>(QLatin1StringView(name));
    }

private Q_SLOTS:
    void initTestCase()
    {
        TestBus::isolate();
        TestCatalogue::isolate();
        qputenv("GSETTINGS_BACKEND", "memory");
    }

    void givesWhatWasTyped()
    {
        PasswordWindow window(u"Obsidian"_s, true, false);
        QVERIFY(window.window() != nullptr);
        QVERIFY(QTest::qWaitForWindowExposed(window.window()));
        QVERIFY(part(window, "message")->property("text").toString().contains(u"Obsidian"_s));
        QVERIFY(part(window, "message")->property("text").toString().contains(u"full control"_s));
        QVERIFY(!part(window, "problem")->property("visible").toBool());
        // The password that sudo takes is this person's.
        QVERIFY(!part(window, "personName")->property("text").toString().isEmpty());
        // Dots, and no memory of it in an input method.
        QCOMPARE(part(window, "field")->property("echoMode").toInt(), 2);
        QSignalSpy answered(&window, &PasswordWindow::answered);
        // Nothing typed is no answer.
        QTest::keyClick(window.window(), Qt::Key_Return);
        QCOMPARE(answered.count(), 0);
        for (const char key : {'p', 'a', ' ', 's'})
            QTest::keyClick(window.window(), key);
        QTest::keyClick(window.window(), Qt::Key_Return);
        QCOMPARE(answered.count(), 1);
        QCOMPARE(answered.first().first().toString(), u"pa s"_s);
        QCOMPARE(part(window, "field")->property("text").toString(), QString());
    }

    // It once came out 40 pixels high, with all but a line cut off.
    void allOfItShows_data()
    {
        QTest::addColumn<bool>("again");
        QTest::addColumn<QSize>("size");
        QTest::newRow("first") << false << QSize();
        QTest::newRow("again") << true << QSize();
        QTest::newRow("on a screen") << true << QSize(1920, 1080);
        QTest::newRow("on a small one") << true << QSize(480, 320);
    }
    void allOfItShows()
    {
        QFETCH(bool, again);
        QFETCH(QSize, size);
        PasswordWindow window(u"Visual Studio Code"_s, true, again);
        QVERIFY(QTest::qWaitForWindowExposed(window.window()));
        if (size.isValid())
            window.window()->resize(size);
        QTRY_VERIFY(!size.isValid() || window.window()->size() == size);
        const QRectF all(QPointF(), QSizeF(window.window()->size()));
        for (const char *name : {"title", "message", "field", "cancel", "allow", again ? "problem" : "field"}) {
            const auto *item = qobject_cast<QQuickItem *>(part(window, name));
            QVERIFY2(item != nullptr, name);
            const auto place = [item] { return item->mapRectToScene(QRectF(0, 0, item->width(), item->height())); };
            QTRY_VERIFY2(item->isVisible() && item->height() > 10 && all.contains(place()), name);
        }
    }

    void saysThatItWasWrong()
    {
        PasswordWindow window(u"Obsidian"_s, false, true);
        QVERIFY(QTest::qWaitForWindowExposed(window.window()));
        QVERIFY(part(window, "problem")->property("visible").toBool());
        QVERIFY(part(window, "message")->property("text").toString().contains(u"remove"_s));
    }

    void isPutAway_data()
    {
        QTest::addColumn<QString>("how");
        QTest::newRow("Escape") << u"key"_s;
        QTest::newRow("Cancel") << u"cancel"_s;
        QTest::newRow("closed") << u"close"_s;
    }
    void isPutAway()
    {
        QFETCH(QString, how);
        PasswordWindow window(u"Obsidian"_s, true, false);
        QVERIFY(QTest::qWaitForWindowExposed(window.window()));
        QSignalSpy cancelled(&window, &PasswordWindow::cancelled);
        if (how == u"key"_s)
            QTest::keyClick(window.window(), Qt::Key_Escape);
        else if (how == u"cancel"_s)
            QMetaObject::invokeMethod(part(window, "cancel"), "clicked");
        else
            window.window()->close();
        QTRY_COMPARE(cancelled.count(), 1);
    }
};

QTEST_MAIN(TestPassword)

#include "tst_password.moc"
