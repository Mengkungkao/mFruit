// Touches on a built-in panel, moved to where the finger is.
#include "paneltouch.h"

#include <QPointingDevice>
#include <QQmlComponent>
#include <QQmlEngine>
#include <QQuickItem>
#include <QQuickWindow>
#include <QTest>

using namespace Qt::StringLiterals;

class TestPanelTouch : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void corners_data();
    void corners();
    void aTapOnTheButton_data();
    void aTapOnTheButton();
};

// A turned picture's top left corner, seen on the panel as it is made.
void TestPanelTouch::corners_data()
{
    QTest::addColumn<int>("turns");
    QTest::addColumn<QPointF>("touched");
    QTest::newRow("standard") << 0 << QPointF(0, 0);
    QTest::newRow("90") << 1 << QPointF(0, 1);
    QTest::newRow("180") << 2 << QPointF(1, 1);
    QTest::newRow("270") << 3 << QPointF(1, 0);
}

void TestPanelTouch::corners()
{
    QFETCH(int, turns);
    QFETCH(QPointF, touched);
    QCOMPARE(PanelTouch::turned(touched, turns), QPointF(0, 0));
    QCOMPARE(PanelTouch::turned({0.5, 0.5}, turns), QPointF(0.5, 0.5));
}

void TestPanelTouch::aTapOnTheButton_data()
{
    QTest::addColumn<int>("turns");
    QTest::addColumn<QRectF>("place");
    QTest::addColumn<QPointF>("panel"); // 0 to 1, of the panel as it is made
    // The button is in the middle of the top left quarter of the picture.
    const QRectF beside(600, 100, 200, 160);
    QTest::newRow("standard") << 0 << beside << QPointF(0.25, 0.25);
    QTest::newRow("90") << 1 << beside << QPointF(0.25, 0.75);
    QTest::newRow("180") << 2 << beside << QPointF(0.75, 0.75);
    QTest::newRow("270") << 3 << beside << QPointF(0.75, 0.25);
    QTest::newRow("alone") << 3 << QRectF(0, 0, 800, 600) << QPointF(0.75, 0.25);
}

void TestPanelTouch::aTapOnTheButton()
{
    QFETCH(int, turns);
    QFETCH(QRectF, place);
    QFETCH(QPointF, panel);
    QQmlEngine engine;
    QQmlComponent component(&engine);
    component.setData("import QtQuick\n"
                      "Window { id: w; width: 800; height: 600; property rect place; property int taps: 0; property int others: 0\n"
                      " TapHandler { onTapped: w.others++ }\n"
                      " Rectangle { x: w.place.x + w.place.width / 4 - 10; y: w.place.y + w.place.height / 4 - 10\n"
                      "  width: 20; height: 20; TapHandler { gesturePolicy: TapHandler.WithinBounds; onTapped: w.taps++ } } }",
                      QUrl());
    std::unique_ptr<QObject> root(component.create());
    auto *window = qobject_cast<QQuickWindow *>(root.get());
    QVERIFY2(window, qPrintable(component.errorString()));
    window->setProperty("place", place);
    window->show();
    QVERIFY(QTest::qWaitForWindowExposed(window));

    std::unique_ptr<QPointingDevice> device(QTest::createTouchDevice());
    const QPoint at(qRound(panel.x() * 800), qRound(panel.y() * 600));
    PanelTouch touch;
    touch.setProperty("place", place);
    touch.setProperty("turns", turns);
    touch.setTarget(window);
    for (int i = 1; i <= 2; ++i) {
        QTest::touchEvent(window, device.get()).press(0, at, window);
        QTest::touchEvent(window, device.get()).release(0, at, window);
        QTRY_COMPARE(window->property("taps").toInt(), i);
    }
    // A second finger, while the first is still down: both count.
    QTest::touchEvent(window, device.get()).press(0, at, window);
    QTest::touchEvent(window, device.get()).stationary(0).press(1, at, window);
    QTest::touchEvent(window, device.get()).release(0, at, window).stationary(1);
    QTest::touchEvent(window, device.get()).release(1, at, window);
    QTRY_COMPARE(window->property("taps").toInt(), 4);
    // A mouse is where it is.
    QTest::mouseClick(window, Qt::LeftButton, {}, {5, 5});
    QTRY_COMPARE(window->property("others").toInt(), 1);
    QCOMPARE(window->property("taps").toInt(), 4);
}

QTEST_MAIN(TestPanelTouch)
#include "tst_paneltouch.moc"
