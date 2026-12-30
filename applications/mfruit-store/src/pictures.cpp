#include "pictures.h"

#include "logging.h"

#include <QCoreApplication>
#include <QDateTime>
#include <QImageReader>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkAccessManager>
#include <QNetworkDiskCache>
#include <QNetworkReply>
#include <QPointer>
#include <QRegularExpression>
#include <QStandardPaths>
#include <QSysInfo>
#include <QUrl>

#include <algorithm>
#include <map>

// GLib has members called signals and slots.
#undef signals
#undef slots
#include <gio/gio.h>

using namespace Qt::StringLiterals;

namespace {

// What is kept, in bytes; the oldest goes first.
constexpr qint64 keptBytes = 50'000'000;
// More than any of them is: Debian's index has 90 kilobytes, and 210 once it
// is not compressed.
constexpr qint64 mostIndex = 4'000'000;
constexpr qsizetype mostText = 32'000'000;
constexpr qint64 mostListing = 1'000'000;
constexpr int patienceMs = 20'000;

// The one file there whose content changes: a folder's name comes from what is
// in it.
const QString indexName = u".json.gz"_s;

// A page draws them 320 high at most. The server has each of them in several
// sizes, 224, 624, 752 and 1248 wide.
constexpr int enoughWidth = 624;
constexpr int enoughHeight = 320;
constexpr qsizetype mostPictures = 10;

QByteArray gunzip(const QByteArray &file)
{
    if (file.isEmpty())
        return {};
    g_autoptr(GZlibDecompressor) gzip = g_zlib_decompressor_new(G_ZLIB_COMPRESSOR_FORMAT_GZIP);
    QByteArray text;
    QByteArray part(64 * 1024, Qt::Uninitialized);
    gsize at = 0;
    while (text.size() <= mostText) {
        gsize read = 0;
        gsize written = 0;
        g_autoptr(GError) error = nullptr;
        const GConverterResult result =
            g_converter_convert(G_CONVERTER(gzip), file.constData() + at, gsize(file.size()) - at, part.data(),
                                gsize(part.size()), G_CONVERTER_INPUT_AT_END, &read, &written, &error);
        if (result == G_CONVERTER_ERROR)
            return {};
        at += read;
        text.append(part.constData(), qsizetype(written));
        if (result == G_CONVERTER_FINISHED)
            return text;
    }
    return {};
}

// Qt asks again for what a server gave no date for, unless it is told one.
class Folder : public QNetworkDiskCache
{
public:
    using QNetworkDiskCache::QNetworkDiskCache;

    QIODevice *prepare(const QNetworkCacheMetaData &data) override
    {
        QNetworkCacheMetaData dated(data);
        const bool changes = data.url().path().endsWith(indexName);
        dated.setExpirationDate(
            QDateTime::currentDateTimeUtc().addSecs(changes ? PictureNetwork::indexSeconds : 365 * 24 * 3600));
        return QNetworkDiskCache::prepare(dated);
    }
};

// The managers of the views and of PictureFinder.
class Keeping : public QNetworkAccessManager
{
public:
    using QNetworkAccessManager::QNetworkAccessManager;

protected:
    QNetworkReply *createRequest(Operation operation, const QNetworkRequest &request, QIODevice *data) override
    {
        QNetworkRequest once(request);
        // Debian's server ends an HTTP/2 connection after some requests, and
        // Qt gives up those that were just sent. It repeats them with 1.1.
        once.setAttribute(QNetworkRequest::Http2AllowedAttribute, false);
        once.setTransferTimeout(patienceMs);
        return QNetworkAccessManager::createRequest(operation, once, data);
    }
};

} // namespace

PictureSource PictureSource::of(const QString &url, const QString &origin)
{
    static const QRegularExpression address(u"^(https://[^/?#]+/(?:[^?#]*/)?media/([^/?#]+))/"_s);
    const QRegularExpressionMatch match = address.match(url);
    if (!match.hasMatch())
        return {};
    // "debian-trixie-non-free" is trixie's non-free.
    const QString mark = u'-' + match.captured(2) + u'-';
    const QString whole = u'-' + origin;
    const qsizetype at = whole.indexOf(mark);
    const QString section = at < 0 ? QString() : whole.mid(at + mark.size());
    return section.isEmpty() ? PictureSource() : PictureSource{match.captured(1), section};
}

QNetworkAccessManager *PictureNetwork::manager(QStringView name, QObject *parent)
{
    if (standIn)
        return standIn(parent);
    auto *manager = new Keeping(parent);
    auto *cache = new Folder(manager);
    const QString root = folder.isEmpty() ? QStandardPaths::writableLocation(QStandardPaths::GenericCacheLocation)
                                                + u"/mfruit-store"_s
                                          : folder;
    cache->setCacheDirectory(root + u'/' + name.toString());
    cache->setMaximumCacheSize(keptBytes);
    manager->setCache(cache);
    return manager;
}

static QPointer<PictureFinder> theFinder;

PictureFinder *PictureFinder::one()
{
    if (!theFinder)
        theFinder = new PictureFinder(QCoreApplication::instance());
    return theFinder;
}

void PictureFinder::forget()
{
    delete theFinder;
}

PictureFinder::PictureFinder(QObject *parent)
    : QObject(parent)
    , m_network(PictureNetwork::manager(u"picture-lists", this))
{
}

QString PictureFinder::architecture()
{
    const QString cpu = QSysInfo::buildCpuArchitecture();
    return cpu == u"x86_64"_s ? u"amd64"_s : cpu == u"arm"_s ? u"armhf"_s : cpu;
}

void PictureFinder::get(const QString &url, qint64 most, const std::function<void(const QByteArray &)> &then)
{
    const auto ask = [this, url, most](QNetworkRequest::CacheLoadControl how) {
        QNetworkRequest request{QUrl(url)};
        request.setAttribute(QNetworkRequest::CacheLoadControlAttribute, how);
        QNetworkReply *reply = m_network->get(request);
        connect(reply, &QNetworkReply::downloadProgress, reply, [reply, most](qint64 received) {
            if (received > most)
                reply->abort();
        });
        connect(reply, &QNetworkReply::finished, reply, &QObject::deleteLater);
        return reply;
    };
    QNetworkReply *reply = ask(QNetworkRequest::PreferNetwork);
    connect(reply, &QNetworkReply::finished, this, [this, url, reply, ask, then] {
        if (reply->error() == QNetworkReply::NoError) {
            const QByteArray content = reply->readAll();
            // Qt leaves the old date on what the server says is the same.
            if (QAbstractNetworkCache *cache = m_network->cache()) {
                const QNetworkCacheMetaData kept = cache->metaData(reply->url());
                if (kept.isValid() && kept.expirationDate() < QDateTime::currentDateTimeUtc())
                    cache->updateMetaData(kept);
            }
            then(content);
            return;
        }
        qCDebug(lcStore).noquote() << "pictures:" << url << reply->errorString();
        // Without the internet, as it was the last time.
        QNetworkReply *kept = ask(QNetworkRequest::AlwaysCache);
        connect(kept, &QNetworkReply::finished, this, [kept, then] {
            then(kept->error() == QNetworkReply::NoError ? kept->readAll() : QByteArray());
        });
    });
}

void PictureFinder::index(const QString &url, const std::function<void(const QHash<QString, QString> &)> &then)
{
    if (const auto known = m_indexes.constFind(url); known != m_indexes.constEnd()) {
        then(*known);
        return;
    }
    get(url, mostIndex, [this, url, then](const QByteArray &file) {
        const QHash<QString, QString> folders = readIndex(file);
        // What did not come may do so for the next page.
        if (!folders.isEmpty())
            m_indexes.insert(url, folders);
        then(folders);
    });
}

void PictureFinder::find(const PictureSource &source, const QString &appId, QObject *context, const Then &then)
{
    // As https://appstream.debian.org/data/trixie/main/CID-Index-arm64.json.gz
    // stands beside https://appstream.debian.org/media/trixie.
    const qsizetype at = source.media.lastIndexOf(u"/media/"_s);
    if (at < 0 || source.section.isEmpty()) {
        then({});
        return;
    }
    const QString url = source.media.first(at) + u"/data/"_s + source.media.mid(at + 7) + u'/' + source.section
                        + u"/CID-Index-"_s + architecture() + u".json.gz"_s;
    index(url, [this, source, appId, context = QPointer(context), then](const QHash<QString, QString> &folders) {
        if (!context)
            return;
        const QString folder = folders.value(appId);
        if (folder.isEmpty()) {
            qCDebug(lcStore).noquote() << "pictures:" << appId << "is not on the server";
            then({});
            return;
        }
        list(source.media + u'/' + folder + u"/screenshots/"_s, context, then);
    });
}

void PictureFinder::list(const QString &folder, QObject *context, const Then &then)
{
    get(folder, mostListing, [folder, context = QPointer(context), then](const QByteArray &html) {
        if (context)
            then(readListing(html, folder));
    });
}

QHash<QString, QString> PictureFinder::readIndex(const QByteArray &file)
{
    // The names become part of an address on the same server: nothing in them
    // leads out of its folder.
    static const QRegularExpression folder(u"^[\\w.~+-]+(?:/[\\w.~+-]+)*$"_s);
    QHash<QString, QString> folders;
    const QJsonObject all = QJsonDocument::fromJson(gunzip(file)).object();
    folders.reserve(all.size());
    for (auto it = all.begin(); it != all.end(); ++it) {
        const QString path = it.value().toString();
        if (folder.match(path).hasMatch() && !(u'/' + path + u'/').contains(u"/../"_s))
            folders.insert(it.key(), path);
    }
    return folders;
}

QList<StorePicture> PictureFinder::readListing(const QByteArray &html, const QString &folder)
{
    // "image-1_752x423@1.png": which one, how large, and for which screens.
    static const QRegularExpression link(u"href=\"(image-(\\d{1,4})_(\\d{1,5})x(\\d{1,5})(?:@1)?\\.(\\w+))\""_s);
    const auto enough = [](const StorePicture &one) { return one.width >= enoughWidth || one.height >= enoughHeight; };
    const QList<QByteArray> formats = QImageReader::supportedImageFormats();
    // By their numbers.
    std::map<int, StorePicture> best;
    QRegularExpressionMatchIterator links = link.globalMatch(QString::fromUtf8(html));
    while (links.hasNext()) {
        const QRegularExpressionMatch match = links.next();
        const StorePicture one{folder + match.captured(1), match.captured(2).toInt(), match.captured(3).toInt(),
                               match.captured(4).toInt()};
        if (one.width < 1 || one.height < 1 || one.width > 4096 || one.height > 4096
            || !formats.contains(match.captured(5).toLower().toLatin1()))
            continue;
        const auto [it, first] = best.try_emplace(one.number, one);
        StorePicture &other = it->second;
        // The smallest that is large enough, or the largest.
        if (!first && (enough(other) ? enough(one) && one.width < other.width : one.width > other.width))
            other = one;
    }
    QList<StorePicture> pictures;
    for (const auto &[number, one] : best) {
        if (pictures.size() < mostPictures)
            pictures << one;
    }
    return pictures;
}

void AppPictures::setApp(const QVariantMap &app)
{
    // The page's app is told again when its list is read again.
    const auto same = [this, &app](const QString &key) { return m_app.value(key) == app.value(key); };
    const bool known = same(u"id"_s) && same(u"media"_s) && same(u"section"_s);
    if (app == m_app)
        return;
    m_app = app;
    Q_EMIT appChanged();
    if (known)
        return;
    const QString id = app.value(u"id"_s).toString();
    const PictureSource source{app.value(u"media"_s).toString(), app.value(u"section"_s).toString()};
    m_looking = !source.media.isEmpty();
    m_list.clear();
    Q_EMIT changed();
    if (!m_looking)
        return;
    PictureFinder::one()->find(source, id, this, [this, id](const QList<StorePicture> &pictures) {
        // Another app's by now.
        if (id != m_app.value(u"id"_s).toString())
            return;
        qCDebug(lcStore).noquote() << "pictures:" << id << pictures.size();
        const QStringList captions = m_app.value(u"captions"_s).toStringList();
        for (const StorePicture &one : pictures) {
            m_list << QVariantMap{{u"url"_s, one.url},
                                  {u"width"_s, one.width},
                                  {u"height"_s, one.height},
                                  {u"caption"_s, captions.value(one.number - 1)}};
        }
        m_looking = false;
        Q_EMIT changed();
    });
}
