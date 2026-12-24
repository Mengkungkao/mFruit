#include "search.h"

#include "logging.h"

#include <algorithm>

using namespace Qt::StringLiterals;

namespace SearchText {

QString fold(const QString &text)
{
    const QString decomposed = text.normalized(QString::NormalizationForm_KD);
    QString folded;
    folded.reserve(decomposed.size());
    for (const QChar c : decomposed) {
        if (c.isMark())
            continue;
        folded.append(c);
    }
    return folded.toCaseFolded();
}

QStringList words(const QString &text)
{
    QStringList list;
    QString word;
    for (const QChar c : fold(text)) {
        if (c.isLetterOrNumber()) {
            word.append(c);
        } else if (!word.isEmpty()) {
            list.append(word);
            word.clear();
        }
    }
    if (!word.isEmpty())
        list.append(word);
    return list;
}

QString compact(const QString &text)
{
    return words(text).join(QString());
}

} // namespace SearchText

namespace {

// The words, and the letters alone, of a title or of each keyword.
struct Field
{
    QStringList words;
    QStringList compacts;

    explicit Field(const QStringList &texts)
    {
        for (const QString &text : texts) {
            words.append(SearchText::words(text));
            compacts.append(SearchText::compact(text));
        }
    }

    bool hasWord(const QString &token) const
    {
        return std::any_of(words.cbegin(), words.cend(), [&](const QString &w) { return w == token; });
    }
    bool beginsWord(const QString &token) const
    {
        return std::any_of(words.cbegin(), words.cend(), [&](const QString &w) { return w.startsWith(token); });
    }
    bool contains(const QString &token) const
    {
        return std::any_of(compacts.cbegin(), compacts.cend(), [&](const QString &c) { return c.contains(token); });
    }
    bool isWhole(const QString &query) const
    {
        return std::any_of(compacts.cbegin(), compacts.cend(), [&](const QString &c) { return c == query; });
    }
    bool begins(const QString &query) const
    {
        return std::any_of(compacts.cbegin(), compacts.cend(), [&](const QString &c) { return c.startsWith(query); });
    }
};

// How well a title with keywords, on a page called context, matches the
// words typed; 0 if it does not.
int score(const QString &title, const QStringList &keywords, const QString &context, const QStringList &tokens,
          const QString &whole)
{
    const Field titleField({title});
    const Field keywordField(keywords);
    const Field contextField(context.isEmpty() ? QStringList() : QStringList{context});
    int total = 0;
    bool own = false;
    for (const QString &token : tokens) {
        // Inside a word only from three letters: "i" would find nearly all.
        const bool inside = token.size() >= 3;
        if (titleField.hasWord(token))
            total += 40;
        else if (titleField.beginsWord(token))
            total += 30;
        else if (inside && titleField.contains(token))
            total += 15;
        else if (keywordField.hasWord(token))
            total += 12;
        else if (keywordField.beginsWord(token))
            total += 10;
        else if (inside && keywordField.contains(token))
            total += 5;
        else if (contextField.beginsWord(token)) {
            total += 2;
            continue;
        } else {
            return 0;
        }
        own = true;
    }
    if (!own)
        return 0;
    if (titleField.isWhole(whole))
        total += 1000;
    else if (titleField.begins(whole))
        total += 500;
    else if (keywordField.isWhole(whole))
        total += 200;
    else if (keywordField.begins(whole))
        total += 100;
    return total;
}

} // namespace

QList<SearchResult> searchCatalog(const QList<CatalogPage> &catalog, const QString &query)
{
    const QStringList tokens = SearchText::words(query);
    if (tokens.isEmpty())
        return {};
    const QString whole = tokens.join(QString());
    QList<SearchResult> results;
    for (const CatalogPage &page : catalog) {
        if (const int s = score(page.title, page.keywords, QString(), tokens, whole))
            results.append({page.id, QString(), page.title, QString(), page.glyph, page.tint, s});
        for (const CatalogItem &item : page.items) {
            if (const int s = score(item.title, item.keywords, page.title, tokens, whole))
                results.append({page.id, item.id, item.title, page.title, page.glyph, page.tint, s});
        }
    }
    std::stable_sort(results.begin(), results.end(),
                     [](const SearchResult &a, const SearchResult &b) { return a.score > b.score; });
    return results;
}

SettingsSearch::SettingsSearch(QObject *parent)
    : QAbstractListModel(parent)
{
}

void SettingsSearch::setCatalog(Catalog *catalog)
{
    if (catalog == m_catalog)
        return;
    if (m_catalog)
        disconnect(m_catalog, nullptr, this, nullptr);
    m_catalog = catalog;
    if (m_catalog)
        connect(m_catalog, &Catalog::loaded, this, &SettingsSearch::update);
    Q_EMIT catalogChanged();
    update();
}

void SettingsSearch::setQuery(const QString &query)
{
    if (query == m_query)
        return;
    m_query = query;
    Q_EMIT queryChanged();
    update();
}

void SettingsSearch::update()
{
    const int before = m_results.size();
    beginResetModel();
    m_results = m_catalog ? searchCatalog(m_catalog->pages(), m_query) : QList<SearchResult>();
    endResetModel();
    if (m_results.size() != before)
        Q_EMIT countChanged();
    if (active()) {
        QStringList found;
        for (const SearchResult &r : std::as_const(m_results))
            found.append(r.item.isEmpty() ? r.page : r.page + u'/' + r.item);
        qCDebug(lcSettings, "search \"%s\": %lld found: %s", qPrintable(m_query.trimmed()),
                static_cast<long long>(m_results.size()), qPrintable(found.join(u' ')));
    }
}

int SettingsSearch::rowCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : static_cast<int>(m_results.size());
}

QVariant SettingsSearch::data(const QModelIndex &index, int role) const
{
    if (!checkIndex(index, CheckIndexOption::IndexIsValid | CheckIndexOption::ParentIsInvalid))
        return {};
    const SearchResult &r = m_results.at(index.row());
    switch (role) {
    case PageRole:
        return r.page;
    case ItemRole:
        return r.item;
    case Qt::DisplayRole:
    case TitleRole:
        return r.title;
    case SubtitleRole:
        return r.subtitle;
    case GlyphRole:
        return r.glyph;
    case TintRole:
        return r.tint;
    }
    return {};
}

QHash<int, QByteArray> SettingsSearch::roleNames() const
{
    return {{PageRole, "page"},         {ItemRole, "item"},   {TitleRole, "title"},
            {SubtitleRole, "subtitle"}, {GlyphRole, "glyph"}, {TintRole, "tint"}};
}

QVariantMap SettingsSearch::get(int row) const
{
    QVariantMap map;
    if (row < 0 || row >= m_results.size())
        return map;
    const QHash<int, QByteArray> roles = roleNames();
    for (auto it = roles.cbegin(); it != roles.cend(); ++it)
        map.insert(QString::fromLatin1(it.value()), data(index(row), it.key()));
    return map;
}
