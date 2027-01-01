#include "appcatalogue.h"

#include "logging.h"
#include "pictures.h"
#include "searchtext.h"

#include <QCollator>
#include <QCryptographicHash>
#include <QDataStream>
#include <QDateTime>
#include <QDir>
#include <QElapsedTimer>
#include <QFileInfo>
#include <QLocale>
#include <QSaveFile>
#include <QStandardPaths>
#include <QXmlStreamReader>

#include <algorithm>

// GLib has members called signals and slots.
#undef signals
#undef slots
#include <appstream.h>

using namespace Qt::StringLiterals;

void StoreApp::index()
{
    nameWords = SearchText::words(name);
    nameCompact = SearchText::compact(name);
    keywordWords.clear();
    for (const QString &keyword : std::as_const(keywords))
        keywordWords << SearchText::words(keyword);
    summaryWords = SearchText::words(summary);
}

// For the list that is kept. Outside the namespace, where QList finds them.
static QDataStream &operator<<(QDataStream &stream, const StoreApp &app)
{
    return stream << app.id << app.package << app.name << app.summary << app.description << app.developer
                  << app.desktopId << app.iconName << app.iconFile << app.keywords << app.nameWords << app.nameCompact
                  << app.keywordWords << app.summaryWords << app.categories << app.media << app.section << app.captions;
}

static QDataStream &operator>>(QDataStream &stream, StoreApp &app)
{
    return stream >> app.id >> app.package >> app.name >> app.summary >> app.description >> app.developer
           >> app.desktopId >> app.iconName >> app.iconFile >> app.keywords >> app.nameWords >> app.nameCompact
           >> app.keywordWords >> app.summaryWords >> app.categories >> app.media >> app.section >> app.captions;
}

namespace {

// For tests: instead of the system's folders.
QString ownFolder;

QString string(const char *text)
{
    return QString::fromUtf8(text);
}

StoreApp appOf(AsComponent *component)
{
    StoreApp app;
    app.id = string(as_component_get_id(component));
    if (char **packages = as_component_get_pkgnames(component))
        app.package = string(packages[0]);
    app.name = string(as_component_get_name(component)).simplified();
    app.summary = string(as_component_get_summary(component)).simplified();
    app.description = string(as_component_get_description(component));
    if (AsDeveloper *developer = as_component_get_developer(component))
        app.developer = string(as_developer_get_name(developer)).simplified();
    if (app.developer.isEmpty())
        app.developer = string(as_component_get_project_group(component));
    if (AsLaunchable *launchable = as_component_get_launchable(component, AS_LAUNCHABLE_KIND_DESKTOP_ID)) {
        const GPtrArray *entries = as_launchable_get_entries(launchable);
        if (entries != nullptr && entries->len > 0)
            app.desktopId = string(static_cast<const char *>(g_ptr_array_index(entries, 0)));
    }
    if (AsIcon *icon = as_component_get_icon_stock(component))
        app.iconName = string(as_icon_get_name(icon));
    // Drawn at 44 and 96 pixels: the larger one when there is one.
    for (const guint size : {128u, 64u}) {
        AsIcon *icon = as_component_get_icon_by_size(component, size, size);
        const QString file = icon != nullptr ? string(as_icon_get_filename(icon)) : QString();
        if (!file.isEmpty() && QFileInfo::exists(file)) {
            app.iconFile = file;
            break;
        }
    }
    if (GPtrArray *keywords = as_component_get_keywords(component)) {
        for (guint i = 0; i < keywords->len; ++i)
            app.keywords << string(static_cast<const char *>(g_ptr_array_index(keywords, i)));
    }
    for (const StoreCategory &category : AppCatalogue::categories()) {
        if (std::any_of(category.has.cbegin(), category.has.cend(), [component](const QString &name) {
                return as_component_has_category(component, name.toUtf8().constData());
            }))
            app.categories << category.id;
    }
    if (GPtrArray *screenshots = as_component_get_screenshots_all(component)) {
        for (guint i = 0; i < screenshots->len; ++i) {
            auto *screenshot = static_cast<AsScreenshot *>(g_ptr_array_index(screenshots, i));
            app.captions << string(as_screenshot_get_caption(screenshot)).simplified();
            const GPtrArray *images = as_screenshot_get_images_all(screenshot);
            if (!app.media.isEmpty() || images == nullptr || images->len == 0)
                continue;
            auto *image = static_cast<AsImage *>(g_ptr_array_index(images, 0));
            const PictureSource source =
                PictureSource::of(string(as_image_get_url(image)), string(as_component_get_origin(component)));
            app.media = source.media;
            app.section = source.section;
        }
        if (app.media.isEmpty())
            app.captions.clear();
    }
    return app;
}

bool lastWasKept = false;

// What the file begins with; another number for another layout of StoreApp.
constexpr quint32 keptMark = 0x6d465303;

// What the list is made from: the catalogue's files, the folders of its
// icons, and the language.
QByteArray fingerprint()
{
    QCryptographicHash hash(QCryptographicHash::Sha256);
    const auto add = [&hash](const QFileInfo &file) {
        hash.addData(file.filePath().toUtf8());
        hash.addData(file.canonicalFilePath().toUtf8());
        hash.addData(QByteArray::number(file.lastModified().toMSecsSinceEpoch()) + ' '
                     + QByteArray::number(file.isDir() ? 0 : file.size()) + '\n');
    };
    const QStringList roots = ownFolder.isEmpty()
                                  ? QStringList{u"/usr/share/swcatalog"_s, u"/var/lib/swcatalog"_s,
                                                u"/var/cache/swcatalog"_s}
                                  : QStringList{ownFolder};
    for (const QString &root : roots) {
        for (const QString &part : {u"/yaml"_s, u"/xml"_s}) {
            const QFileInfoList files = QDir(root + part).entryInfoList(QDir::Files, QDir::Name);
            for (const QFileInfo &file : files)
                add(file);
        }
        // icons/<archive>/<size>
        const QFileInfoList archives =
            QDir(root + u"/icons"_s).entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name);
        for (const QFileInfo &archive : archives) {
            add(archive);
            const QFileInfoList sizes =
                QDir(archive.filePath()).entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name);
            for (const QFileInfo &size : sizes)
                add(size);
        }
    }
    for (const char *name : {"LANGUAGE", "LC_ALL", "LC_MESSAGES", "LANG"})
        hash.addData(qgetenv(name) + '\n');
    hash.addData(QLocale().collation().name().toUtf8());
    return hash.result();
}

QList<StoreApp> kept(const QByteArray &made)
{
    QFile file(AppCatalogue::keptFile());
    if (!file.open(QIODevice::ReadOnly))
        return {};
    const QByteArray all = file.readAll();
    QDataStream stream(all);
    stream.setVersion(QDataStream::Qt_6_8);
    quint32 mark = 0;
    QByteArray from;
    quint32 length = 0;
    stream >> mark >> from >> length;
    // The whole of it is there: a power cut can leave less.
    if (stream.status() != QDataStream::Ok || mark != keptMark || from != made
        || stream.device()->bytesAvailable() != length)
        return {};
    QList<StoreApp> apps;
    stream >> apps;
    return stream.status() == QDataStream::Ok ? apps : QList<StoreApp>();
}

void keep(const QList<StoreApp> &apps, const QByteArray &made)
{
    QByteArray list;
    QDataStream inner(&list, QIODevice::WriteOnly);
    inner.setVersion(QDataStream::Qt_6_8);
    inner << apps;
    const QString path = AppCatalogue::keptFile();
    QDir().mkpath(QFileInfo(path).path());
    QSaveFile file(path);
    if (file.open(QIODevice::WriteOnly)) {
        QDataStream stream(&file);
        stream.setVersion(QDataStream::Qt_6_8);
        stream << keptMark << made << quint32(list.size());
        stream.writeRawData(list.constData(), int(list.size()));
        if (file.commit())
            return;
    }
    // It is made again next time.
    qCDebug(lcStore).noquote() << "the list cannot be kept:" << file.errorString();
}

} // namespace

namespace AppCatalogue {

const QList<StoreCategory> &categories()
{
    static const QList<StoreCategory> all{
        // Only MFruitApps puts apps in this one.
        {u"mfruit"_s, u"By mFruit"_s, {}},
        {u"games"_s, u"Games"_s, {u"Game"_s}},
        {u"graphics"_s, u"Graphics & Photos"_s, {u"Graphics"_s}},
        {u"media"_s, u"Music & Video"_s, {u"AudioVideo"_s, u"Audio"_s, u"Video"_s}},
        {u"office"_s, u"Office"_s, {u"Office"_s}},
        {u"coding"_s, u"Coding"_s, {u"Development"_s}},
        {u"internet"_s, u"Internet"_s, {u"Network"_s}},
        {u"education"_s, u"Education"_s, {u"Education"_s}},
        {u"science"_s, u"Science"_s, {u"Science"_s}},
        {u"tools"_s, u"Tools"_s, {u"Utility"_s}},
        {u"system"_s, u"System"_s, {u"System"_s, u"Settings"_s}},
    };
    return all;
}

bool wasKept()
{
    return lastWasKept;
}

QString keptFile()
{
    return QStandardPaths::writableLocation(QStandardPaths::GenericCacheLocation) + u"/mfruit-store/catalogue"_s;
}

void setFolder(const QString &folder)
{
    ownFolder = folder;
}

bool hasIcons()
{
    const QDir folder(ownFolder.isEmpty() ? u"/var/lib/swcatalog/icons"_s : ownFolder + u"/icons"_s);
    return !folder.entryList(QDir::Dirs | QDir::NoDotAndDotDot).isEmpty();
}

QList<StoreApp> read()
{
    QElapsedTimer timer;
    timer.start();
    // Before reading: what changes meanwhile is news next time.
    const QByteArray made = fingerprint();
    if (const QList<StoreApp> apps = kept(made); !apps.isEmpty()) {
        lastWasKept = true;
        qCDebug(lcStore) << "catalogue:" << apps.size() << "apps in" << timer.elapsed() << "ms, kept";
        return apps;
    }
    lastWasKept = false;
    g_autoptr(AsPool) pool = as_pool_new();
    if (ownFolder.isEmpty()) {
        as_pool_set_flags(pool, AS_POOL_FLAG_LOAD_OS_CATALOG);
    } else {
        as_pool_set_flags(pool, AS_POOL_FLAG_NONE);
        as_pool_add_extra_data_location(pool, ownFolder.toUtf8().constData(), AS_FORMAT_STYLE_CATALOG);
    }
    g_autoptr(GError) error = nullptr;
    // Some of it can be wrong and the rest be there all the same.
    if (!as_pool_load(pool, nullptr, &error))
        qCWarning(lcStore) << "catalogue:" << (error != nullptr ? error->message : "cannot be read");

    QList<StoreApp> apps;
    g_autoptr(AsComponentBox) box = as_pool_get_components_by_kind(pool, AS_COMPONENT_KIND_DESKTOP_APP);
    const guint count = box != nullptr ? as_component_box_get_size(box) : 0;
    apps.reserve(count);
    for (guint i = 0; i < count; ++i) {
        StoreApp app = appOf(as_component_box_index_safe(box, i));
        if (app.package.isEmpty() || app.name.isEmpty())
            continue;
        app.index();
        apps << app;
    }
    sort(&apps);
    qCDebug(lcStore) << "catalogue:" << apps.size() << "apps in" << timer.elapsed() << "ms";
    if (!apps.isEmpty())
        keep(apps, made);
    return apps;
}

void sort(QList<StoreApp> *apps)
{
    // "C", where no language was chosen, would put every accented letter
    // after Z: English order there.
    const QLocale language = QLocale().collation();
    QCollator collator(language.language() == QLocale::C ? QLocale(QLocale::English) : language);
    collator.setCaseSensitivity(Qt::CaseInsensitive);
    std::stable_sort(apps->begin(), apps->end(), [&collator](const StoreApp &a, const StoreApp &b) {
        return collator.compare(a.name, b.name) < 0;
    });
}

QString text(const QString &markup)
{
    QStringList paragraphs;
    QString words;
    bool inList = false;
    const auto end = [&](const QString &before, const QString &between) {
        const QString line = words.simplified();
        words.clear();
        if (line.isEmpty())
            return;
        // The items of a list stand under each other.
        if (inList && !paragraphs.isEmpty() && !between.isEmpty())
            paragraphs.last() += between + before + line;
        else
            paragraphs << before + line;
    };
    QXmlStreamReader reader(u"<d>"_s + markup + u"</d>"_s);
    bool firstItem = false;
    while (!reader.atEnd()) {
        switch (reader.readNext()) {
        case QXmlStreamReader::StartElement:
            if (reader.name() == u"p"_s) {
                end({}, {});
            } else if (reader.name() == u"ul"_s || reader.name() == u"ol"_s) {
                end({}, {});
                inList = true;
                firstItem = true;
            }
            break;
        case QXmlStreamReader::EndElement:
            if (reader.name() == u"p"_s) {
                end({}, {});
            } else if (reader.name() == u"li"_s) {
                end(u"\u2022 "_s, firstItem ? QString() : u"\n"_s);
                firstItem = false;
            } else if (reader.name() == u"ul"_s || reader.name() == u"ol"_s) {
                inList = false;
            }
            break;
        case QXmlStreamReader::Characters:
            words += reader.text();
            break;
        default:
            break;
        }
    }
    // Text without markup, or markup that stops halfway.
    end({}, {});
    return paragraphs.join(u"\n\n"_s);
}

} // namespace AppCatalogue
