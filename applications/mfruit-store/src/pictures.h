// The pictures of an app, for its page: screenshots, from the server of the
// archive that has the app, asked for only when the page is opened.
//
// The catalogue has their addresses, but as they were on the day it was made.
// Debian's stays the same for as long as a release lives, and its server
// (https://appstream.debian.org) puts every picture into another folder when
// it works through the release again: in December 2026 none of the 728 apps'
// addresses led anywhere. So the server is asked where they are now: it has an
// index with the folder of each app, and lists what is in one.
//
// Everything that came is kept in ~/.cache/mfruit-store. A folder's name
// comes from what is in it, so a picture and a listing are asked for once;
// the index is asked for once a day, and is not sent again while it is the
// same. Without the internet, what was seen is shown.
//
// When something is not there an app has no pictures, and the log says why.
#pragma once

#include <QByteArray>
#include <QHash>
#include <QList>
#include <QObject>
#include <QQmlNetworkAccessManagerFactory>
#include <QString>
#include <QVariantMap>
#include <QtQmlIntegration>

#include <functional>

class QNetworkAccessManager;

// Which server an app's pictures are on, and which part of the archive the
// app is in: "https://appstream.debian.org/media/trixie" and "main".
struct PictureSource
{
    QString media;
    QString section;

    // From a picture's address and the catalogue's origin, such as
    // "debian-trixie-main". Empty when the address is not like that.
    static PictureSource of(const QString &url, const QString &origin);
};

struct StorePicture
{
    QString url;
    // As the server counts them, from 1.
    int number = 0;
    int width = 0;
    int height = 0;
};

// How the views get pictures from the internet, and PictureFinder what it
// asks: with what came kept, and not asked for again.
class PictureNetwork : public QQmlNetworkAccessManagerFactory
{
public:
    // For the engine, on the thread that reads pictures.
    QNetworkAccessManager *create(QObject *parent) override { return manager(u"pictures", parent); }

    // One that keeps what comes in this folder of the cache.
    static QNetworkAccessManager *manager(QStringView name, QObject *parent);

    // For tests: who answers instead, and where it is kept.
    static inline std::function<QNetworkAccessManager *(QObject *)> standIn;
    static inline QString folder;
    // How long the index is not asked for again.
    static inline int indexSeconds = 24 * 3600;
};

// Asks the server which pictures an app has.
class PictureFinder : public QObject
{
    Q_OBJECT

public:
    using Then = std::function<void(const QList<StorePicture> &)>;

    // The one there is.
    static PictureFinder *one();
    // In the order the server has them; none when there are none, or it does
    // not say. then is not called once context is gone.
    void find(const PictureSource &source, const QString &appId, QObject *context, const Then &then);

    // The folder of each app, by its ID, from the server's compressed file.
    static QHash<QString, QString> readIndex(const QByteArray &file);
    // One of each picture in a folder's listing, in the size for a page.
    static QList<StorePicture> readListing(const QByteArray &html, const QString &folder);
    // As the archives call this computer's, such as "arm64".
    static QString architecture();

    // For tests: as if the program had just started.
    static void forget();

private:
    explicit PictureFinder(QObject *parent);
    void index(const QString &url, const std::function<void(const QHash<QString, QString> &)> &then);
    void list(const QString &folder, QObject *context, const Then &then);
    // Nothing when there is none, or more than most bytes.
    void get(const QString &url, qint64 most, const std::function<void(const QByteArray &)> &then);

    QNetworkAccessManager *m_network;
    // By their addresses. The folders in a release's file are few hundred
    // kilobytes, and the next page needs them too.
    QHash<QString, QHash<QString, QString>> m_indexes;
};

// In QML: AppPictures { app: page.app }.
class AppPictures : public QObject
{
    Q_OBJECT
    QML_ELEMENT

    // Of AppList.app().
    Q_PROPERTY(QVariantMap app READ app WRITE setApp NOTIFY appChanged)
    // It is still asking which there are.
    Q_PROPERTY(bool looking READ looking NOTIFY changed)
    // {url, width, height, caption}, once they are known.
    Q_PROPERTY(QVariantList list READ list NOTIFY changed)

public:
    using QObject::QObject;

    QVariantMap app() const { return m_app; }
    void setApp(const QVariantMap &app);
    bool looking() const { return m_looking; }
    QVariantList list() const { return m_list; }

Q_SIGNALS:
    void appChanged();
    void changed();

private:
    QVariantMap m_app;
    bool m_looking = false;
    QVariantList m_list;
};
