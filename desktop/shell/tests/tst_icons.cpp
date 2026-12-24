// App icons as tiles (icontile.h): full bleed, or a figure on a plate.

#include "icontile.h"

#include <QImage>
#include <QPainter>
#include <QTest>

#include <functional>

using namespace icontile;

namespace {

// A picture of side pixels: transparent, with a shape filled in colour.
QImage drawn(int side, const std::function<void(QPainter &)> &shape)
{
    QImage picture(side, side, QImage::Format_ARGB32_Premultiplied);
    picture.fill(Qt::transparent);
    QPainter painter(&picture);
    painter.setRenderHint(QPainter::Antialiasing);
    painter.setPen(Qt::NoPen);
    painter.setBrush(QColor(0x2f, 0x74, 0xe8));
    shape(painter);
    return picture;
}

// A rounded square from edge to edge, as mFruit's and most new icons are.
QImage roundedSquare(int side)
{
    return drawn(side, [side](QPainter &p) { p.drawRoundedRect(QRectF(0, 0, side, side), side * 0.22, side * 0.22); });
}

// A round logo with room around it, as many Linux apps have.
QImage roundLogo(int side)
{
    return drawn(side, [side](QPainter &p) { p.drawEllipse(QRectF(side * 0.08, side * 0.08, side * 0.84, side * 0.84)); });
}

bool near(QColor a, QColor b)
{
    return qAbs(a.red() - b.red()) <= 3 && qAbs(a.green() - b.green()) <= 3 && qAbs(a.blue() - b.blue()) <= 3
        && qAbs(a.alpha() - b.alpha()) <= 3;
}

} // namespace

class TestIcons : public QObject
{
    Q_OBJECT

private slots:
    void fullBleed_data()
    {
        QTest::addColumn<QImage>("picture");
        QTest::addColumn<bool>("bleeds");
        QImage opaque(48, 48, QImage::Format_RGB32);
        opaque.fill(Qt::red);
        QTest::newRow("no alpha") << opaque << true;
        QImage solid(48, 48, QImage::Format_ARGB32);
        solid.fill(Qt::red);
        QTest::newRow("opaque, with alpha") << solid << true;
        QTest::newRow("rounded square") << roundedSquare(128) << true;
        QTest::newRow("rounded square, small") << roundedSquare(16) << true;
        QTest::newRow("round logo") << roundLogo(128) << false;
        // As Chromium's: a circle that touches the sides.
        QTest::newRow("round logo to the edges")
            << drawn(128, [](QPainter &p) { p.drawEllipse(QRectF(0, 0, 128, 128)); }) << false;
        QTest::newRow("round logo to the edges, small")
            << drawn(24, [](QPainter &p) { p.drawEllipse(QRectF(0, 0, 24, 24)); }) << false;
        QTest::newRow("very rounded square")
            << drawn(128, [](QPainter &p) { p.drawRoundedRect(QRectF(0, 0, 128, 128), 128 * 0.38, 128 * 0.38); }) << true;
        QTest::newRow("square with a margin")
            << drawn(128, [](QPainter &p) { p.drawRect(QRectF(16, 16, 96, 96)); }) << false;
        QTest::newRow("a sheet of paper")
            << drawn(128, [](QPainter &p) { p.drawRect(QRectF(24, 4, 80, 120)); }) << false;
        QTest::newRow("nothing") << drawn(64, [](QPainter &) {}) << false;
        QTest::newRow("null") << QImage() << false;
    }
    void fullBleed()
    {
        QFETCH(QImage, picture);
        QFETCH(bool, bleeds);
        QCOMPARE(icontile::fullBleed(picture), bleeds);
    }

    // A full-bleed icon fills the tile, whatever the size it came in.
    void fills_data()
    {
        QTest::addColumn<int>("from");
        QTest::addColumn<int>("side");
        QTest::newRow("down") << 256 << 120;
        QTest::newRow("same") << 120 << 120;
        QTest::newRow("up") << 32 << 120;
    }
    void fills()
    {
        QFETCH(int, from);
        QFETCH(int, side);
        const QImage out = tile(roundedSquare(from), side);
        QCOMPARE(out.size(), QSize(side, side));
        const QColor blue(0x2f, 0x74, 0xe8);
        // The middle of each side is the icon's colour, right to the edge.
        for (const QPoint &p : {QPoint(side / 2, 0), QPoint(side / 2, side - 1), QPoint(0, side / 2),
                                QPoint(side - 1, side / 2), QPoint(side / 2, side / 2)})
            QVERIFY2(near(out.pixelColor(p), blue), qPrintable(out.pixelColor(p).name(QColor::HexArgb)));
        // The corners stay clear: no plate behind a rounded icon.
        QCOMPARE(out.pixelColor(0, 0).alpha(), 0);
    }

    // A figure of another shape sits in the middle of a light plate.
    void plate()
    {
        const int side = 120;
        const QImage out = tile(roundLogo(256), side);
        QCOMPARE(out.size(), QSize(side, side));
        // The plate covers the tile: light at the top, a little greyer at
        // the bottom.
        QVERIFY(near(out.pixelColor(0, 0), plateTop));
        QVERIFY(near(out.pixelColor(side - 1, 0), plateTop));
        QVERIFY(near(out.pixelColor(0, side - 1), plateBottom));
        // The logo is whole, in the middle, smaller than the tile: its own
        // margin plus the plate's.
        const QColor blue(0x2f, 0x74, 0xe8);
        QVERIFY(near(out.pixelColor(side / 2, side / 2), blue));
        const int logoEdge = qRound(side * (1 - inset) / 2 + side * inset * 0.08);
        QVERIFY(near(out.pixelColor(side / 2, logoEdge + 2), blue));
        QVERIFY(!near(out.pixelColor(side / 2, logoEdge - 3), blue));
        QCOMPARE(out.pixelColor(side / 2, logoEdge - 3).alpha(), 255);
        QVERIFY(near(out.pixelColor(side / 2, side - 1 - logoEdge - 2), blue));
    }

    // A narrow figure keeps its shape on the plate.
    void keepsShape()
    {
        const QImage page = drawn(128, [](QPainter &p) { p.drawRect(QRectF(32, 0, 64, 128)); });
        const QImage out = tile(page, 100);
        const QColor blue(0x2f, 0x74, 0xe8);
        // 74 tall, 37 wide, in the middle.
        QVERIFY(near(out.pixelColor(50, 14), blue));
        QVERIFY(near(out.pixelColor(50, 85), blue));
        QVERIFY(near(out.pixelColor(33, 50), blue));
        QVERIFY(!near(out.pixelColor(29, 50), blue));
        QVERIFY(!near(out.pixelColor(50, 10), blue));
    }

    void nothing()
    {
        const QImage out = tile(QImage(), 64);
        QCOMPARE(out.size(), QSize(64, 64));
        QCOMPARE(out.pixelColor(32, 32).alpha(), 0);
        QVERIFY(tile(roundLogo(32), 0).isNull());
    }
};

QTEST_GUILESS_MAIN(TestIcons)
#include "tst_icons.moc"
