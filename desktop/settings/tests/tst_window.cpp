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
        QTest::newRow("1080 lines") << QSize(1920, 1080) << QSize(760, 810);
        QTest::newRow("720 lines") << QSize(1280, 720) << QSize(760, 540);
        QTest::newRow("768 lines") << QSize(1024, 768) << QSize(640, 576);
        QTest::newRow("1440 lines: no taller than a page needs") << QSize(2560, 1440) << QSize(760, 860);
        QTest::newRow("4K at 100%") << QSize(3840, 2160) << QSize(760, 860);
        QTest::newRow("a screen on its side") << QSize(1080, 1920) << QSize(648, 860);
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
        QCOMPARE(window.size(), QSize(760, 810));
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
        QCOMPARE(window.size(), QSize(760, 648));
        settings.fit(QSize(960, 540));
        QVERIFY(window.windowStates().testFlag(Qt::WindowMaximized));
        settings.fit(QSize(1920, 1080));
        QCOMPARE(window.windowStates(), Qt::WindowNoState);
        QCOMPARE(window.size(), QSize(760, 810));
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
};

QTEST_MAIN(TestWindow)
#include "tst_window.moc"
