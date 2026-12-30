// The pictures of an app: where Debian's server has them now, which of them
// are shown, and that they are kept.
#include "pictures.h"
#include "testcatalogue.h"
#include "testpictures.h"

#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QSignalSpy>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTest>

using namespace Qt::StringLiterals;

namespace {

// A small web server, as Debian's: what it has, and what was asked of it.
class Server : public QTcpServer
{
public:
    QHash<QString, QByteArray> files;
    QStringList asked;

    Server()
    {
        listen(QHostAddress::LocalHost);
        connect(this, &QTcpServer::newConnection, this, [this] {
            QTcpSocket *socket = nextPendingConnection();
            connect(socket, &QTcpSocket::disconnected, socket, &QObject::deleteLater);
            connect(socket, &QTcpSocket::readyRead, socket, [this, socket] {
                const QByteArray request = socket->readAll();
                const QString path = QString::fromLatin1(request.split(' ').value(1));
                const bool there = files.contains(path);
                const bool same = there && request.toLower().contains("if-modified-since:");
                asked << path + (same ? u" unchanged"_s : QString());
                const QByteArray body = there && !same ? files.value(path) : QByteArray();
                socket->write((same    ? QByteArray("HTTP/1.1 304 Not Modified\r\n")
                               : there ? QByteArray("HTTP/1.1 200 OK\r\n")
                                       : QByteArray("HTTP/1.1 404 Not Found\r\n"))
                              + (path.endsWith(u'/') ? "" : "Last-Modified: Sat, 21 Nov 2026 14:11:54 GMT\r\n")
                              + "Content-Type: " + (path.endsWith(u'/') ? "text/html" : "application/x-gzip")
                              + "\r\nConnection: close\r\nContent-Length: " + QByteArray::number(body.size())
                              + "\r\n\r\n" + body);
                socket->disconnectFromHost();
            });
        });
    }
    QString address() const { return u"http://127.0.0.1:%1"_s.arg(serverPort()); }
};

} // namespace

class TestPictureFinding : public QObject
{
    Q_OBJECT

    static QVariantMap vlc()
    {
        return {{u"id"_s, u"org.videolan.vlc"_s},
                {u"media"_s, u"https://example.org/media/test"_s},
                {u"section"_s, u"main"_s},
                {u"captions"_s, QStringList{u"A film"_s, QString(), u"A song"_s}}};
    }
    static QStringList names(const AppPictures &pictures)
    {
        QStringList names;
        const QVariantList list = pictures.list();
        for (const QVariant &one : list)
            names << one.toMap().value(u"url"_s).toString().section(u'/', -1);
        return names;
    }

private Q_SLOTS:
    void initTestCase() { TestCatalogue::isolate(); }
    void init() { TestPictures::add(); }

    void sources_data()
    {
        QTest::addColumn<QString>("url");
        QTest::addColumn<QString>("origin");
        QTest::addColumn<QString>("media");
        QTest::addColumn<QString>("section");
        const QString krita = u"/org/kde/krita/7e82/screenshots/image-1_orig.png"_s;
        const QString debian = u"https://appstream.debian.org/media/trixie"_s;
        QTest::newRow("Debian") << debian + krita << u"debian-trixie-main"_s << debian << u"main"_s;
        QTest::newRow("a section of more words")
            << debian + krita << u"debian-trixie-non-free-firmware"_s << debian << u"non-free-firmware"_s;
        QTest::newRow("another suite") << debian + krita << u"debian-sid-main"_s << QString() << QString();
        QTest::newRow("not encrypted")
            << u"http://example.org/media/trixie"_s + krita << u"debian-trixie-main"_s << QString() << QString();
        QTest::newRow("the project's own")
            << u"https://krita.org/images/one.png"_s << u"debian-trixie-main"_s << QString() << QString();
        QTest::newRow("none") << QString() << u"debian-trixie-main"_s << QString() << QString();
    }
    void sources()
    {
        QFETCH(QString, url);
        QFETCH(QString, origin);
        QTEST(PictureSource::of(url, origin).media, "media");
        QTEST(PictureSource::of(url, origin).section, "section");
    }

    // The addresses in the catalogue are those of the day it was made. The
    // server says where the pictures are now, and which there are.
    void finds()
    {
        AppPictures pictures;
        QSignalSpy changed(&pictures, &AppPictures::changed);
        QVERIFY(!pictures.looking());
        pictures.setApp(vlc());
        QVERIFY(pictures.looking());
        QVERIFY(pictures.list().isEmpty());
        QTRY_COMPARE(pictures.list().size(), 3);
        QVERIFY(!pictures.looking());
        QCOMPARE(changed.count(), 2);
        // The one that fits a page best, not the largest.
        QCOMPARE(names(pictures), (QStringList{u"image-1_752x423@1.png"_s, u"image-2_752x564@1.png"_s,
                                               u"image-3_624x1100@1.png"_s}));
        const QVariantMap first = pictures.list().first().toMap();
        QCOMPARE(first.value(u"url"_s).toString(),
                 u"https://example.org/media/test/org/videolan/vlc/n3w/screenshots/image-1_752x423@1.png"_s);
        QCOMPARE(first.value(u"width"_s).toInt(), 752);
        QCOMPARE(first.value(u"height"_s).toInt(), 423);
        QCOMPARE(first.value(u"caption"_s).toString(), u"A film"_s);
        QCOMPARE(pictures.list().at(1).toMap().value(u"caption"_s).toString(), QString());
        const QString index = u"data/test/main/CID-Index-%1.json.gz"_s.arg(PictureFinder::architecture());
        const QString folder = u"media/test/org/videolan/vlc/n3w/screenshots/"_s;
        QCOMPARE(TestPictures::asked(), (QStringList{index, folder}));

        // The same app again: nothing changes. Another page asks for no index.
        pictures.setApp(vlc());
        QCOMPARE(changed.count(), 2);
        AppPictures again;
        again.setApp(vlc());
        QTRY_COMPARE(again.list().size(), 3);
        QCOMPARE(TestPictures::asked(), QStringList{folder});
    }

    void none_data()
    {
        QTest::addColumn<QString>("id");
        QTest::addColumn<QString>("media");
        QTest::addColumn<int>("requests");
        const QString media = u"https://example.org/media/test"_s;
        QTest::newRow("an app without") << u"org.example.Zither"_s << QString() << 0;
        QTest::newRow("not on the server") << u"org.example.Zither"_s << media << 1;
        QTest::newRow("no server") << u"org.videolan.vlc"_s << u"https://example.com/media/test"_s << 1;
    }
    void none()
    {
        QFETCH(QString, id);
        QFETCH(QString, media);
        QFETCH(int, requests);
        AppPictures pictures;
        pictures.setApp({{u"id"_s, id}, {u"media"_s, media}, {u"section"_s, u"main"_s}});
        QCOMPARE(pictures.looking(), requests > 0);
        QTRY_VERIFY(!pictures.looking());
        QTest::qWait(50);
        QVERIFY(pictures.list().isEmpty());
        QCOMPARE(TestPictures::asked().size(), requests);
    }

    // The page was left before the answer.
    void leftMeanwhile()
    {
        {
            AppPictures pictures;
            pictures.setApp(vlc());
        }
        QTest::qWait(100);
        QCOMPARE(TestPictures::asked().size(), 1);
    }

    void readsTheIndex_data()
    {
        QTest::addColumn<QByteArray>("file");
        QTest::addColumn<QString>("folder");
        const QString id = u"org.videolan.vlc"_s;
        const auto row = [](const char *name, const QString &json, const QString &folder) {
            QTest::newRow(name) << TestPictures::index(json) << folder;
        };
        row("there", u"{\"a\": \"b\", \"org.videolan.vlc\": \"o/vlc/4e96~+_.a\"}"_s, u"o/vlc/4e96~+_.a"_s);
        row("out of the folder", u"{\"org.videolan.vlc\": \"o/../../../etc\"}"_s, QString());
        row("another host", u"{\"org.videolan.vlc\": \"//example.com/vlc\"}"_s, QString());
        row("not a name", u"{\"org.videolan.vlc\": 7}"_s, QString());
        row("not an index", u"[1, 2]"_s, QString());
        QTest::newRow("not compressed") << QByteArray("{\"org.videolan.vlc\": \"o/vlc/4e96\"}") << QString();
        QTest::newRow("half") << TestPictures::index(u"{\"org.videolan.vlc\": \"o/vlc/4e96\"}"_s).first(20) << QString();
        QTest::newRow("empty") << QByteArray() << QString();
        // A small file that would fill the memory.
        row("too much", u"{\"org.videolan.vlc\": \"o/vlc/4e96\"}"_s + QString(40'000'000, u' '), QString());
    }
    void readsTheIndex()
    {
        QFETCH(QByteArray, file);
        QTEST(PictureFinder::readIndex(file).value(u"org.videolan.vlc"_s), "folder");
    }

    void readsAListing()
    {
        const QStringList files{u"image-10_752x1335@1.png"_s, u"image-10_224x398@1.png"_s, u"image-2_1248x702@1.png"_s,
                                u"image-2_224x126@1.png"_s, u"image-2_624x351@1.png"_s, u"image-2_752x423@1.png"_s,
                                u"image-1_1248x702@2.png"_s, u"image-3_orig.png"_s, u"image-4_224x184@1.nosuch"_s,
                                u"image-5_9999x9999@1.png"_s, u"../image-6_752x423@1.png"_s, u"image-7_0x0.png"_s,
                                u"image-8_112x63.png"_s, u"image-8_224x126.png"_s, u"movie-1.webm"_s};
        const QList<StorePicture> found = PictureFinder::readListing(TestPictures::listing(files), u"https://a/b/"_s);
        QStringList urls;
        for (const StorePicture &one : found)
            urls << one.url;
        // In the order of their numbers; the smallest that is large enough, or
        // the largest that there is; and only what can be shown.
        QCOMPARE(urls, (QStringList{u"https://a/b/image-2_624x351@1.png"_s, u"https://a/b/image-8_224x126.png"_s,
                                    u"https://a/b/image-10_224x398@1.png"_s}));
        QCOMPARE(found.first().number, 2);
        QVERIFY(PictureFinder::readListing("", u"https://a/b/"_s).isEmpty());
        // Not a whole gallery.
        QStringList many;
        for (int i = 1; i <= 25; ++i)
            many << u"image-%1_624x351@1.png"_s.arg(i);
        QCOMPARE(PictureFinder::readListing(TestPictures::listing(many), u"https://a/b/"_s).size(), 10);
    }

    // What was seen is there again without the internet, and what cannot
    // change is asked for once.
    void keeps()
    {
        PictureNetwork::standIn = {};
        PictureNetwork::folder = TestCatalogue::path() + u"/kept"_s;
        QVariantMap app = vlc();
        const QString index = u"/data/test/main/CID-Index-%1.json.gz"_s.arg(PictureFinder::architecture());
        const QString folder = u"/media/test/org/videolan/vlc/n3w/screenshots/"_s;
        {
            Server server;
            QVERIFY(server.isListening());
            server.files = {{index, TestPictures::index(u"{\"org.videolan.vlc\": \"org/videolan/vlc/n3w\"}"_s)},
                            {folder, TestPictures::listing({u"image-1_752x423@1.png"_s})},
                            {folder + u"image-1_752x423@1.png"_s, "the picture"}};
            app[u"media"_s] = server.address() + u"/media/test"_s;
            for (int run = 0; run < 3; ++run) {
                // As a program that is started again: the second time a day
                // later, when what the first one kept is old, and then soon.
                PictureNetwork::indexSeconds = run == 0 ? -1 : 3600;
                PictureFinder::forget();
                AppPictures pictures;
                pictures.setApp(app);
                QTRY_COMPARE(pictures.list().size(), 1);
                // As the views get it.
                QObject owner;
                QNetworkAccessManager *views = PictureNetwork().create(&owner);
                QNetworkReply *reply =
                    views->get(QNetworkRequest(QUrl(pictures.list().first().toMap().value(u"url"_s).toString())));
                QTRY_VERIFY(reply->isFinished());
                QCOMPARE(reply->readAll(), QByteArray("the picture"));
                const QStringList everything{index, folder, folder + u"image-1_752x423@1.png"_s};
                QCOMPARE(server.asked, run == 0   ? everything
                                       : run == 1 ? QStringList{index + u" unchanged"_s}
                                                  : QStringList());
                server.asked.clear();
            }
        }
        PictureFinder::forget();
        AppPictures pictures;
        pictures.setApp(app);
        QTRY_COMPARE(pictures.list().size(), 1);
    }
};

QTEST_GUILESS_MAIN(TestPictureFinding)

#include "tst_pictures.moc"
