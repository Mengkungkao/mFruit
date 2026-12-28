#include "applist.h"

#include "iconprovider.h"
#include "searchtext.h"

#include <algorithm>

using namespace Qt::StringLiterals;

namespace {
bool begins(const QStringList &words, const QString &part)
{
    return std::any_of(words.cbegin(), words.cend(), [&part](const QString &word) { return word.startsWith(part); });
}
} // namespace

AppList::AppList(QObject *parent)
    : QAbstractListModel(parent)
{
}

void AppList::setApps(const QList<StoreApp> &apps)
{
    const int before = rowCount();
    beginResetModel();
    m_apps = apps;
    m_byId.clear();
    for (int i = 0; i < m_apps.size(); ++i)
        m_byId.insert(m_apps.at(i).id, i);
    m_rows = found();
    endResetModel();
    Q_EMIT totalChanged();
    if (rowCount() != before)
        Q_EMIT countChanged();
}

void AppList::setInstalled(const QSet<QString> &packages)
{
    const QSet<QString> old = m_installed;
    QList<int> changed;
    for (int i = 0; i < m_apps.size(); ++i) {
        const QString &package = m_apps.at(i).package;
        if (old.contains(package) != packages.contains(package))
            changed << i;
    }
    // One or a few, after an installation: the list stays where it was
    // scrolled to. The first time, everything is new.
    constexpr int few = 50;
    if (searching() || changed.size() > few) {
        m_installed = packages;
        if (!searching())
            rebuild();
        else if (!m_rows.isEmpty())
            Q_EMIT dataChanged(index(0), index(rowCount() - 1), {InstalledRole, IconRole});
        return;
    }
    for (const int app : std::as_const(changed)) {
        const int from = int(m_rows.indexOf(app));
        beginRemoveRows({}, from, from);
        m_rows.removeAt(from);
        endRemoveRows();
    }
    m_installed = packages;
    for (const int app : std::as_const(changed)) {
        const auto place = std::lower_bound(m_rows.cbegin(), m_rows.cend(), app,
                                            [this](int a, int b) { return before(a, b); });
        const int to = int(place - m_rows.cbegin());
        beginInsertRows({}, to, to);
        m_rows.insert(to, app);
        endInsertRows();
    }
}

void AppList::setQuery(const QString &query)
{
    if (query == m_query)
        return;
    const bool same = query.simplified() == m_query.simplified();
    m_query = query;
    if (!same)
        rebuild();
    Q_EMIT queryChanged();
}

void AppList::rebuild()
{
    const int before = rowCount();
    beginResetModel();
    m_rows = found();
    endResetModel();
    if (rowCount() != before)
        Q_EMIT countChanged();
}

bool AppList::before(int a, int b) const
{
    const bool first = m_installed.contains(m_apps.at(a).package);
    const bool second = m_installed.contains(m_apps.at(b).package);
    return first != second ? first : a < b;
}

int AppList::rank(const StoreApp &app, const QStringList &words, const QString &whole) const
{
    if (app.nameCompact == whole)
        return 0;
    if (app.nameCompact.startsWith(whole))
        return 1;
    int worst = 0;
    for (const QString &word : words) {
        // Inside a name only from three letters: "a" is in nearly all.
        const int found = begins(app.nameWords, word)                               ? 2
                          : word.size() >= 3 && app.nameCompact.contains(word)      ? 3
                          : begins(app.keywordWords, word)                          ? 4
                          : begins(app.summaryWords, word)                          ? 5
                                                                                    : -1;
        if (found < 0)
            return -1;
        worst = std::max(worst, found);
    }
    return worst;
}

QList<int> AppList::found() const
{
    QList<int> rows;
    if (!searching()) {
        rows.reserve(m_apps.size());
        for (int i = 0; i < m_apps.size(); ++i)
            rows << i;
        std::sort(rows.begin(), rows.end(), [this](int a, int b) { return before(a, b); });
        return rows;
    }
    const QStringList words = SearchText::words(m_query);
    if (words.isEmpty())
        return rows;
    const QString whole = SearchText::compact(m_query);
    QList<std::pair<int, int>> ranked;
    for (int i = 0; i < m_apps.size(); ++i) {
        const int place = rank(m_apps.at(i), words, whole);
        if (place >= 0)
            ranked << std::pair(place, i);
    }
    std::sort(ranked.begin(), ranked.end());
    for (const auto &app : std::as_const(ranked))
        rows << app.second;
    return rows;
}

int AppList::rowCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : int(m_rows.size());
}

QUrl AppList::icon(const StoreApp &app) const
{
    // The icon theme's own, as the home screen shows it; then the one from
    // the archive.
    if (IconProvider::has(app.iconName))
        return IconProvider::url(app.iconName);
    return app.iconFile.isEmpty() ? QUrl() : IconProvider::url(app.iconFile);
}

QVariant AppList::data(const QModelIndex &index, int role) const
{
    if (!checkIndex(index, CheckIndexOption::IndexIsValid))
        return {};
    const StoreApp &app = m_apps.at(m_rows.at(index.row()));
    switch (role) {
    case AppIdRole:
        return app.id;
    case Qt::DisplayRole:
    case NameRole:
        return app.name;
    case SummaryRole:
        return app.summary;
    case IconRole:
        return icon(app);
    case InstalledRole:
        return m_installed.contains(app.package);
    case SectionRole:
        return searching() ? QString() : m_installed.contains(app.package) ? u"Installed"_s : u"More Apps"_s;
    case OriginRole:
        return app.origin;
    default:
        return {};
    }
}

QHash<int, QByteArray> AppList::roleNames() const
{
    return {{AppIdRole, "appId"},         {NameRole, "name"},          {SummaryRole, "summary"},
            {IconRole, "icon"},           {InstalledRole, "installed"}, {SectionRole, "section"},
            {OriginRole, "origin"}};
}

QString AppList::idAt(int row) const
{
    return row >= 0 && row < m_rows.size() ? m_apps.at(m_rows.at(row)).id : QString();
}

int AppList::indexOf(const QString &id) const
{
    return m_byId.value(id, -1);
}

QString AppList::find(const QString &word) const
{
    if (word.isEmpty())
        return {};
    if (m_byId.contains(word))
        return word;
    const QString desktop = word + u".desktop"_s;
    if (m_byId.contains(desktop))
        return desktop;
    for (const auto matches : {+[](const StoreApp &app, const QString &w) { return app.desktopId == w; },
                               +[](const StoreApp &app, const QString &w) { return app.desktopId == w + u".desktop"_s; },
                               +[](const StoreApp &app, const QString &w) { return app.package == w; }}) {
        for (const StoreApp &app : m_apps) {
            if (matches(app, word))
                return app.id;
        }
    }
    return {};
}

QVariantMap AppList::app(const QString &id) const
{
    const int at = indexOf(id);
    if (at < 0)
        return {};
    const StoreApp &app = m_apps.at(at);
    return {{u"id"_s, app.id},
            {u"package"_s, app.package},
            {u"name"_s, app.name},
            {u"summary"_s, app.summary},
            {u"description"_s, app.origin.isEmpty() ? AppCatalogue::text(app.description) : app.description},
            {u"developer"_s, app.developer},
            {u"desktopId"_s, app.desktopId},
            {u"icon"_s, icon(app)},
            {u"origin"_s, app.origin}};
}
