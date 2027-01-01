// The size of the Settings window, and what it does when the screen changes
// under it.
#include "settingswindow.h"

#include <QSignalSpy>
#include <QTest>
#include <QWindow>

using namespace Qt::StringLiterals;

class TestWindow : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void opensAtASizeForTheScreen_data()
    {
        QTest::addColumn<QSize>("screen");
        QTest::addColumn<QSize>("size");
        QTest::newRow("1080 lines") << QSize(1920, 1080) << QSize(980, 810);
        QTest::newRow("720 lines") << QSize(1280, 720) << QSize(960, 540);
        QTest::newRow("768 lines") << QSize(1024, 768) << QSize(768, 576);
        QTest::newRow("1440 lines: no taller than a page needs") << QSize(2560, 1440) << QSize(980, 860);
        QTest::newRow("4K at 100%") << QSize(3840, 2160) << QSize(980, 860);
        QTest::newRow("a screen on its side") << QSize(1080, 1920) << QSize(810, 860);
        // Too small for a window with anything around it: it fills the screen.
        QTest::newRow("the 7-inch touch screen") << QSize(800, 480) << QSize();
        QTest::newRow("600 lines") << QSize(1024, 600) << QSize();
        QTest::newRow("1080 lines at 200%") << QSize(960, 540) << QSize();
        QTest::newRow("a phone's") << QSize(720, 1280) << QSize();
        QTest::newRow("no screen") << QSize() << QSize();
    }

    void opensAtASizeForTheScreen()
    {
        QFETCH(QSize, screen);
        QFETCH(QSize, size);
        QCOMPARE(SettingsWindow::openingSize(screen).isEmpty(), size.isEmpty());
        if (!size.isEmpty())
            QCOMPARE(SettingsWindow::openingSize(screen), size);
    }

    void opensAsAWindow()
    {
        QWindow window;
        SettingsWindow settings(&window);
        settings.open(QSize(1920, 1080));
        QVERIFY(window.isVisible());
        QCOMPARE(window.windowStates(), Qt::WindowNoState);
        QCOMPARE(window.size(), QSize(980, 810));
    }

    void fillsASmallScreen()
    {
        QWindow window;
        SettingsWindow settings(&window);
        settings.open(QSize(800, 480));
        QVERIFY(window.isVisible());
        QVERIFY(window.windowStates().testFlag(Qt::WindowMaximized));
    }

    // The scale set to 200% on the Display page, and back.
    void followsTheScreen()
    {
        QWindow window;
        SettingsWindow settings(&window);
        settings.open(QSize(1920, 1080));
        settings.fit(QSize(1536, 864));
        QCOMPARE(window.size(), QSize(980, 648));
        settings.fit(QSize(960, 540));
        QVERIFY(window.windowStates().testFlag(Qt::WindowMaximized));
        settings.fit(QSize(1920, 1080));
        QCOMPARE(window.windowStates(), Qt::WindowNoState);
        QCOMPARE(window.size(), QSize(980, 810));
    }

    // A size somebody gave it stays, as long as it fits.
    void keepsAPersonsSize()
    {
        QWindow window;
        SettingsWindow settings(&window);
        settings.open(QSize(1920, 1080));
        window.resize(500, 600);
        settings.fit(QSize(2560, 1440));
        QCOMPARE(window.size(), QSize(500, 600));
        settings.fit(QSize(1280, 720));
        QCOMPARE(window.size(), QSize(500, 540));
    }

    void leavesAWindowMaximisedByAPerson()
    {
        QWindow window;
        SettingsWindow settings(&window);
        settings.open(QSize(1920, 1080));
        window.showMaximized();
        settings.fit(QSize(1280, 720));
        QVERIFY(window.windowStates().testFlag(Qt::WindowMaximized));
        settings.fit(QSize(960, 540));
        settings.fit(QSize(1920, 1080));
        QVERIFY(window.windowStates().testFlag(Qt::WindowMaximized));
    }

    // The on-screen keyboard shows: the window takes the room left, where
    // the compositor puts it over the keyboard, and goes back after.
    void makesRoomForTheKeyboard()
    {
        QWindow window;
        SettingsWindow settings(&window);
        settings.open(QSize(1920, 1080));
        window.resize(700, 600);
        window.requestActivate();
        QTRY_VERIFY(window.isActive());
        settings.setKeyboardShown(true);
        QVERIFY(window.windowStates().testFlag(Qt::WindowMaximized));
        settings.setKeyboardShown(false);
        QCOMPARE(window.windowStates(), Qt::WindowNoState);
        QCOMPARE(window.size(), QSize(700, 600));
    }

    // The keyboard is for another app's window, until this one is used.
    void leavesTheKeyboardToOthers()
    {
        QWindow other;
        QWindow window;
        SettingsWindow settings(&window);
        settings.open(QSize(1920, 1080));
        other.show();
        other.requestActivate();
        QTRY_VERIFY(other.isActive());
        settings.setKeyboardShown(true);
        QCOMPARE(window.windowStates(), Qt::WindowNoState);
        window.requestActivate();
        QTRY_VERIFY(window.windowStates().testFlag(Qt::WindowMaximized));
    }

    // One that fills the screen stays so, and so does one a person made
    // smaller while the keyboard showed.
    void keyboardChangesNothingElse()
    {
        QWindow window;
        SettingsWindow settings(&window);
        settings.open(QSize(480, 640));
        window.requestActivate();
        QTRY_VERIFY(window.isActive());
        settings.setKeyboardShown(true);
        settings.setKeyboardShown(false);
        QVERIFY(window.windowStates().testFlag(Qt::WindowMaximized));

        settings.fit(QSize(1920, 1080));
        settings.setKeyboardShown(true);
        window.showNormal();
        window.resize(640, 480);
        settings.setKeyboardShown(false);
        QCOMPARE(window.size(), QSize(640, 480));
    }

    // The screen changed while the keyboard showed.
    void screenChangesUnderTheKeyboard()
    {
        QWindow window;
        SettingsWindow settings(&window);
        settings.open(QSize(1920, 1080));
        window.requestActivate();
        QTRY_VERIFY(window.isActive());
        settings.setKeyboardShown(true);
        settings.fit(QSize(1280, 720));
        QVERIFY(window.windowStates().testFlag(Qt::WindowMaximized));
        settings.setKeyboardShown(false);
        QCOMPARE(window.size(), QSize(960, 540));

        settings.setKeyboardShown(true);
        settings.fit(QSize(480, 640));
        settings.setKeyboardShown(false);
        QVERIFY(window.windowStates().testFlag(Qt::WindowMaximized));
    }
};

QTEST_MAIN(TestWindow)
#include "tst_window.moc"
