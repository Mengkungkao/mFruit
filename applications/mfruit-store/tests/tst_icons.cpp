// The icons for the lists: a tile of the size asked for, and, when asked for
// with a shape, one that is a squircle already.
#include "fileicons.h"
#include "iconprovider.h"
#include "testcatalogue.h"

#include <QImage>
#include <QTemporaryDir>
#include <QTest>

using namespace Qt::StringLiterals;

class TestIcons : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void initTestCase()
    {
        TestCatalogue::isolate();
        QImage picture(64, 64, QImage::Format_RGB32);
        picture.fill(QColor(0x30, 0x80, 0x40));
        QVERIFY(picture.save(m_file));
    }

    void plain()
    {
        const QImage tile = ask(m_file);
        QCOMPARE(tile.size(), QSize(112, 112));
        QCOMPARE(tile.pixelColor(0, 0).alpha(), 255);
        QCOMPARE(tile.pixelColor(0, 0), tile.pixelColor(56, 56));
    }

    void shaped_data()
    {
        QTest::addColumn<QString>("shape");
        QTest::addColumn<bool>("darker");
        QTest::newRow("light") << u"light"_s << true;
        QTest::newRow("dark") << u"dark"_s << false;
    }

    void shaped()
    {
        QFETCH(QString, shape);
        QFETCH(bool, darker);
        const QImage plain = ask(m_file);
        const QImage tile = ask(m_file + u"?shape="_s + shape);
        QCOMPARE(tile.size(), QSize(112, 112));
        // Nothing in the corners; the picture in the middle, and, along a
        // side, a line two pixels wide that sets it off.
        for (const QPoint &corner : {QPoint(0, 0), QPoint(111, 0), QPoint(0, 111), QPoint(111, 111), QPoint(5, 5)})
            QCOMPARE(tile.pixelColor(corner).alpha(), 0);
        QCOMPARE(tile.pixelColor(56, 56), plain.pixelColor(56, 56));
        QCOMPARE(tile.pixelColor(56, 6), plain.pixelColor(56, 6));
        const int inside = tile.pixelColor(56, 56).green();
        for (const QPoint &side : {QPoint(56, 1), QPoint(56, 110), QPoint(1, 56), QPoint(110, 56)}) {
            const QColor edge = tile.pixelColor(side);
            QCOMPARE(edge.alpha(), 255);
            QVERIFY2(darker ? edge.green() < inside - 8 : edge.green() > inside + 8, qPrintable(edge.name()));
        }
        // As continuous as Squircle.qml: its corner's middle is where that of
        // a rounded rectangle with a radius of 0.2237 of the side is.
        const double r = 0.2237 * 112;
        const int middle = qRound(r * (1 - M_SQRT1_2));
        QCOMPARE(tile.pixelColor(middle - 2, middle - 2).alpha(), 0);
        QCOMPARE(tile.pixelColor(middle + 2, middle + 2).alpha(), 255);
    }

    void drawing()
    {
        // 16 pixels wide, it says, and it fills the tile.
        QFile file(m_folder.filePath(u"icon.svg"_s));
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.write("<svg xmlns='http://www.w3.org/2000/svg' viewBox='0 0 16 16'>"
                   "<rect width='16' height='16' fill='#308040'/></svg>");
        file.close();
        const QImage tile = ask(file.fileName());
        QCOMPARE(tile.size(), QSize(112, 112));
        for (const QPoint &point : {QPoint(56, 56), QPoint(3, 56), QPoint(108, 108)})
            QCOMPARE(tile.pixelColor(point), QColor(0x30, 0x80, 0x40));
    }

    void missing()
    {
        QVERIFY(ask(u"/nonexistent/icon.png?shape=light"_s).isNull());
    }

    // The icon theme's icons too, for apps that are installed.
    void themed()
    {
        IconProvider icons;
        QSize size;
        const QImage plain = icons.requestPixmap(m_file, &size, QSize(112, 112)).toImage();
        QCOMPARE(plain.pixelColor(0, 0).alpha(), 255);
        const QImage tile = icons.requestPixmap(m_file + u"?shape=light"_s, &size, QSize(112, 112)).toImage();
        QCOMPARE(size, QSize(112, 112));
        QCOMPARE(tile.pixelColor(0, 0).alpha(), 0);
        QCOMPARE(tile.pixelColor(56, 56).alpha(), 255);
    }

private:
    QImage ask(const QString &id)
    {
        QSize size;
        return FileIcons().requestImage(id, &size, QSize(112, 112));
    }

    QTemporaryDir m_folder;
    const QString m_file = m_folder.filePath(u"icon.png"_s);
};

QTEST_MAIN(TestIcons)
#include "tst_icons.moc"
