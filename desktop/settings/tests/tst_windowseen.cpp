// Whether a window can be seen (WindowSeen, desktop/common): not for the
// moment that a busy computer takes, and at once when it is back.
#include "windowseen.h"

#include <QSignalSpy>
#include <QTest>

class TestWindowSeen : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void follows()
    {
        QQuickWindow window;
        WindowSeen eyes;
        QVERIFY(eyes.seen());
        eyes.setWindow(&window);
        QVERIFY(eyes.seen());
        QSignalSpy changes(&eyes, &WindowSeen::seenChanged);
        window.show();
        QVERIFY(QTest::qWaitForWindowExposed(&window));

        // For a moment only.
        window.hide();
        QTest::qWait(WindowSeen::patience / 4);
        QVERIFY(!window.isExposed() && eyes.seen());
        window.show();
        QVERIFY(QTest::qWaitForWindowExposed(&window));
        QTest::qWait(WindowSeen::patience + 200);
        QVERIFY(eyes.seen());
        QCOMPARE(changes.count(), 0);

        window.hide();
        QTRY_VERIFY_WITH_TIMEOUT(!eyes.seen(), WindowSeen::patience + 1000);
        window.show();
        QTRY_VERIFY_WITH_TIMEOUT(eyes.seen(), 500);
        QCOMPARE(changes.count(), 2);
    }
};

QTEST_MAIN(TestWindowSeen)

#include "tst_windowseen.moc"
