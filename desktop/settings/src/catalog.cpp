#include "catalog.h"

#include "logging.h"

#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <QSet>

#include <algorithm>

using namespace Qt::StringLiterals;

namespace {

// The hues of the MFruit module (Theme.color) a page's icon can take.
const QStringList tints = {u"red"_s,  u"orange"_s, u"yellow"_s, u"green"_s,  u"mint"_s,  u"teal"_s, u"cyan"_s,
                           u"blue"_s, u"indigo"_s, u"purple"_s, u"pink"_s,   u"brown"_s, u"gray"_s};

QStringList strings(const QJsonValue &value)
{
    QStringList list;
    for (const QJsonValue &v : value.toArray())
        list.append(v.toString());
    return list;
}

bool validId(const QString &id)
{
    static const QRegularExpression pattern(u"^[a-z0-9]+(-[a-z0-9]+)*$"_s);
    return pattern.match(id).hasMatch();
}

QVariantMap toMap(const CatalogPage &page)
{
    QVariantList items;
    for (const CatalogItem &item : page.items)
        items.append(QVariantMap{{u"id"_s, item.id}, {u"title"_s, item.title}, {u"keywords"_s, item.keywords}});
    return {{u"id"_s, page.id},           {u"title"_s, page.title},     {u"glyph"_s, page.glyph},
            {u"tint"_s, page.tint},       {u"summary"_s, page.summary}, {u"keywords"_s, page.keywords},
            {u"items"_s, items},          {u"section"_s, page.section}, {u"parent"_s, page.parent}};
}

} // namespace

const CatalogItem *CatalogPage::item(const QString &id) const
{
    for (const CatalogItem &i : items) {
        if (i.id == id)
            return &i;
    }
    return nullptr;
}

Catalog::Catalog(QObject *parent)
    : QObject(parent)
{
    load();
}

void Catalog::setSource(const QString &source)
{
    if (source == m_source)
        return;
    m_source = source;
    load();
}

void Catalog::load()
{
    m_pages.clear();
    m_error.clear();
    QFile file(m_source);
    if (!file.open(QIODevice::ReadOnly))
        m_error = u"cannot read %1: %2"_s.arg(m_source, file.errorString());
    else if (!parse(file.readAll(), m_pages, m_error))
        m_error = u"%1: %2"_s.arg(m_source, m_error);
    if (!m_error.isEmpty()) {
        m_pages.clear();
        qCWarning(lcSettings, "%s", qPrintable(m_error));
    }
    Q_EMIT loaded();
}

bool Catalog::parse(const QByteArray &json, QList<CatalogPage> &pages, QString &error)
{
    QJsonParseError parseError;
    const QJsonDocument document = QJsonDocument::fromJson(json, &parseError);
    if (document.isNull()) {
        error = parseError.errorString();
        return false;
    }
    pages.clear();
    int section = 0;
    for (const QJsonValue &sectionValue : document.object().value("sections"_L1).toArray()) {
        const QJsonArray pageValues = sectionValue.toObject().value("pages"_L1).toArray();
        if (pageValues.isEmpty()) {
            error = u"group %1 has no pages"_s.arg(section + 1);
            return false;
        }
        for (const QJsonValue &pageValue : pageValues) {
            if (!parsePage(pageValue.toObject(), section, QString(), pages, error))
                return false;
        }
        ++section;
    }
    if (pages.isEmpty()) {
        error = u"there are no pages"_s;
        return false;
    }
    return true;
}

// Adds a page, and after it those inside it.
bool Catalog::parsePage(const QJsonObject &object, int section, const QString &parent, QList<CatalogPage> &pages,
                        QString &error)
{
    CatalogPage page;
    page.id = object.value("id"_L1).toString();
    page.title = object.value("title"_L1).toString();
    page.glyph = object.value("glyph"_L1).toString();
    page.tint = object.value("tint"_L1).toString();
    page.summary = object.value("summary"_L1).toString();
    page.keywords = strings(object.value("keywords"_L1));
    page.hidden = object.value("hidden"_L1).toBool();
    page.section = section;
    page.parent = parent;
    if (!validId(page.id)) {
        error = u"'%1' is not a page ID: use lower-case letters, digits and hyphens"_s.arg(page.id);
        return false;
    }
    if (std::any_of(pages.cbegin(), pages.cend(), [&](const CatalogPage &other) { return other.id == page.id; })) {
        error = u"two pages are called '%1'"_s.arg(page.id);
        return false;
    }
    if (page.title.isEmpty() || page.glyph.isEmpty() || page.summary.isEmpty()) {
        error = u"page '%1' needs a title, a glyph and a summary"_s.arg(page.id);
        return false;
    }
    if (!tints.contains(page.tint)) {
        error = u"page '%1': '%2' is not a hue of the MFruit module"_s.arg(page.id, page.tint);
        return false;
    }
    QSet<QString> itemIds;
    for (const QJsonValue &itemValue : object.value("items"_L1).toArray()) {
        const QJsonObject itemObject = itemValue.toObject();
        CatalogItem item{itemObject.value("id"_L1).toString(), itemObject.value("title"_L1).toString(),
                         strings(itemObject.value("keywords"_L1))};
        if (!validId(item.id) || item.title.isEmpty()) {
            error = u"page '%1': every setting needs an ID and a title"_s.arg(page.id);
            return false;
        }
        if (itemIds.contains(item.id)) {
            error = u"page '%1' has two settings called '%2'"_s.arg(page.id, item.id);
            return false;
        }
        itemIds.insert(item.id);
        page.items.append(item);
    }
    const QJsonArray inside = object.value("pages"_L1).toArray();
    if (!parent.isEmpty() && !inside.isEmpty()) {
        error = u"page '%1' is inside another: it cannot have pages of its own"_s.arg(page.id);
        return false;
    }
    pages.append(page);
    return std::all_of(inside.cbegin(), inside.cend(), [&](const QJsonValue &value) {
        return parsePage(value.toObject(), section, page.id, pages, error);
    });
}

QVariantList Catalog::sections() const
{
    QVariantList sections;
    QVariantList current;
    int section = 0;
    for (const CatalogPage &page : m_pages) {
        if (!page.parent.isEmpty() || page.hidden)
            continue;
        if (page.section != section && !current.isEmpty()) {
            sections.append(QVariantMap{{u"pages"_s, current}});
            current.clear();
        }
        section = page.section;
        current.append(toMap(page));
    }
    if (!current.isEmpty())
        sections.append(QVariantMap{{u"pages"_s, current}});
    return sections;
}

QVariantList Catalog::pagesIn(const QString &parent) const
{
    QVariantList inside;
    for (const CatalogPage &page : m_pages) {
        if (!parent.isEmpty() && page.parent == parent)
            inside.append(toMap(page));
    }
    return inside;
}

QStringList Catalog::pageIds() const
{
    QStringList ids;
    for (const CatalogPage &page : m_pages)
        ids.append(page.id);
    return ids;
}

const CatalogPage *Catalog::find(const QString &id) const
{
    for (const CatalogPage &page : m_pages) {
        if (page.id == id)
            return &page;
    }
    return nullptr;
}

QVariantMap Catalog::page(const QString &id) const
{
    const CatalogPage *found = find(id);
    return found ? toMap(*found) : QVariantMap();
}

bool Catalog::hasItem(const QString &page, const QString &item) const
{
    const CatalogPage *found = find(page);
    return found && found->item(item);
}
