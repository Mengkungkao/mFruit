#include "testpictures.h"

#include "pictures.h"
#include "testcatalogue.h"

#include <QColor>
#include <QDir>
#include <QFile>
#include <QImage>
#include <QMutex>
#include <QNetworkAccessManager>
#include <QNetworkReply>

// GLib has members called signals and slots.
#undef signals
#undef slots
#include <gio/gio.h>

using namespace Qt::StringLiterals;

namespace {
// The views ask on another thread.
QMutex mutex;
QStringList requests;

QString web()
{
    return TestCatalogue::path() + u"/web/"_s;
}

class Folder : public QNetworkAccessManager
{
public:
    using QNetworkAccessManager::QNetworkAccessManager;

protected:
    QNetworkReply *createRequest(Operation operation, const QNetworkRequest &request, QIODevice *data) override
    {
        const QUrl url = request.url();
        QString path = url.path().mid(1);
        // Nothing is kept here, and that alone is no request.
        if (request.attribute(QNetworkRequest::CacheLoadControlAttribute).toInt() != QNetworkRequest::AlwaysCache) {
            const QMutexLocker lock(&mutex);
            requests << path;
        }
        if (url.scheme() != u"https"_s || url.host() != u"example.org"_s)
            path = u"nowhere"_s;
        if (path.endsWith(u'/'))
            path += u"index.html"_s;
        return QNetworkAccessManager::createRequest(operation, QNetworkRequest(QUrl::fromLocalFile(web() + path)),
                                                    data);
    }
};

void put(const QString &path, const QByteArray &content)
{
    QDir().mkpath(QFileInfo(web() + path).path());
    QFile file(web() + path);
    if (file.open(QIODevice::WriteOnly))
        file.write(content);
}

void paint(const QString &path, const QSize &size, const QColor &color)
{
    QImage picture(size, QImage::Format_RGB32);
    picture.fill(color);
    picture.save(web() + path);
}
} // namespace

namespace TestPictures {

QByteArray index(const QString &json)
{
    g_autoptr(GOutputStream) memory = g_memory_output_stream_new_resizable();
    g_autoptr(GZlibCompressor) gzip = g_zlib_compressor_new(G_ZLIB_COMPRESSOR_FORMAT_GZIP, -1);
    g_autoptr(GOutputStream) stream = g_converter_output_stream_new(memory, G_CONVERTER(gzip));
    const QByteArray text = json.toUtf8();
    g_output_stream_write_all(stream, text.constData(), gsize(text.size()), nullptr, nullptr, nullptr);
    g_output_stream_close(stream, nullptr, nullptr);
    auto *bytes = G_MEMORY_OUTPUT_STREAM(memory);
    return QByteArray(static_cast<const char *>(g_memory_output_stream_get_data(bytes)),
                      qsizetype(g_memory_output_stream_get_data_size(bytes)));
}

QByteArray listing(const QStringList &files)
{
    QString html = u"<html><body><h1>Index of /media</h1><table>\n"
                   "<tr><th><a href=\"?C=N;O=D\">Name</a></th></tr>\n"
                   "<tr><td><a href=\"/media/\">Parent Directory</a></td></tr>\n"_s;
    for (const QString &file : files)
        html += u"<tr><td><a href=\"%1\">%1</a></td><td> 44K</td></tr>\n"_s.arg(file);
    return (html + u"</table></body></html>\n"_s).toUtf8();
}

void add(bool broken, const QString &name)
{
    takeAway();
    PictureNetwork::standIn = [](QObject *parent) { return new Folder(parent); };
    put(u"data/test/main/CID-Index-%1.json.gz"_s.arg(PictureFinder::architecture()),
        index(u"{\"org.videolan.vlc\": \"org/videolan/vlc/%1\"}"_s.arg(name)));
    const QString folder = u"media/test/org/videolan/vlc/%1/screenshots/"_s.arg(name);
    put(folder + u"index.html"_s,
        listing({u"image-1_224x126@1.png"_s, u"image-1_752x423@1.png"_s, u"image-1_1248x702@1.png"_s,
                 u"image-1_orig.png"_s, u"image-2_224x168@1.png"_s, u"image-2_752x564@1.png"_s,
                 u"image-3_624x1100@1.png"_s}));
    paint(folder + u"image-1_752x423@1.png"_s, {752, 423}, QColor(30, 90, 200));
    paint(folder + u"image-2_752x564@1.png"_s, {752, 564}, QColor(200, 60, 30));
    paint(folder + u"image-3_624x1100@1.png"_s, {624, 1100}, QColor(20, 140, 60));
    if (broken)
        put(folder + u"image-1_752x423@1.png"_s, "not a picture");
}

void takeAway()
{
    PictureNetwork::standIn = [](QObject *parent) { return new Folder(parent); };
    QDir(web()).removeRecursively();
    PictureFinder::forget();
    asked();
}

QStringList asked()
{
    const QMutexLocker lock(&mutex);
    return std::exchange(requests, {});
}

} // namespace TestPictures
