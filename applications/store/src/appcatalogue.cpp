#include "appcatalogue.h"

#include "logging.h"
#include "searchtext.h"

#include <QCollator>
#include <QDir>
#include <QElapsedTimer>
#include <QFileInfo>
#include <QLocale>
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
    return app;
}

} // namespace

namespace AppCatalogue {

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
    // By name as the language has it. "C", where none was chosen, would put
    // every accented letter after Z: English order there.
    const QLocale language = QLocale().collation();
    QCollator collator(language.language() == QLocale::C ? QLocale(QLocale::English) : language);
    collator.setCaseSensitivity(Qt::CaseInsensitive);
    std::stable_sort(apps.begin(), apps.end(), [&collator](const StoreApp &a, const StoreApp &b) {
        return collator.compare(a.name, b.name) < 0;
    });
    qCDebug(lcStore) << "catalogue:" << apps.size() << "apps in" << timer.elapsed() << "ms";
    return apps;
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
