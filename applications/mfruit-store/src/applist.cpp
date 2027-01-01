#include "applist.h"

#include "fileicons.h"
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
    m_themed.clear();
    m_byId.clear();
    m_packages.clear();
    for (int i = 0; i < m_apps.size(); ++i) {
        m_byId.insert(m_apps.at(i).id, i);
        m_packages.insert(m_apps.at(i).package);
    }
    m_rows = found();
    endResetModel();
    Q_EMIT totalChanged();
    Q_EMIT appsChanged({}, {});
    if (rowCount() != before)
        Q_EMIT countChanged();
}

void AppList::setInstalled(const QSet<QString> &packages)
{
    if (packages == m_installed)
        return;
    QList<int> changed;
    for (int i = 0; i < m_apps.size(); ++i) {
        const QString &package = m_apps.at(i).package;
        if (m_installed.contains(package) != packages.contains(package))
            changed << i;
    }
    m_installed = packages;
    // An app brings its icon.
    m_themed.clear();
    if (listsChanges())
        move(changed);
    else if (!changed.isEmpty() && !m_rows.isEmpty())
        Q_EMIT dataChanged(index(0), index(rowCount() - 1), {InstalledRole, IconRole});
    if (!changed.isEmpty())
        Q_EMIT appsChanged({}, {InstalledRole, UpdateRole, IconRole});
}

void AppList::setUpdates(const QSet<QString> &packages)
{
    if (packages == m_updates)
        return;
    QList<int> changed;
    for (int i = 0; i < m_apps.size(); ++i) {
        const QString &package = m_apps.at(i).package;
        if (m_updates.contains(package) != packages.contains(package))
            changed << i;
    }
    m_updates = packages;
    if (listsChanges())
        move(changed);
    if (!m_rows.isEmpty())
        Q_EMIT dataChanged(index(0), index(rowCount() - 1), {UpdateRole});
    if (!changed.isEmpty())
        Q_EMIT appsChanged({}, {UpdateRole});
}

void AppList::move(const QList<int> &apps)
{
    // One or a few, after an installation: the list stays where it was
    // scrolled to. The first time, everything is new.
    constexpr int few = 50;
    if (apps.size() > few) {
        rebuild();
        return;
    }
    const int before = rowCount();
    for (const int app : apps) {
        const int at = int(std::lower_bound(m_rows.cbegin(), m_rows.cend(), app) - m_rows.cbegin());
        const bool there = at < m_rows.size() && m_rows.at(at) == app;
        const bool wanted = passes(m_apps.at(app));
        if (wanted && !there) {
            beginInsertRows({}, at, at);
            m_rows.insert(at, app);
            endInsertRows();
        } else if (!wanted && there) {
            beginRemoveRows({}, at, at);
            m_rows.removeAt(at);
            endRemoveRows();
        }
    }
    if (rowCount() != before)
        Q_EMIT countChanged();
}

void AppList::setDoing(const QString &package, const Doing &doing)
{
    // The ring moves by whole percents.
    Doing next = doing;
    if (next.progress >= 0)
        next.progress = qRound(next.progress * 100) / 100.0;
    if (next == m_doing.value(package))
        return;
    if (next == Doing())
        m_doing.remove(package);
    else
        m_doing[package] = next;
    tell(package, {ActivityRole, ProgressRole, CancellableRole});
}

void AppList::tell(const QString &package, const QList<int> &roles)
{
    for (int row = 0; row < m_rows.size(); ++row) {
        if (m_apps.at(m_rows.at(row)).package == package)
            Q_EMIT dataChanged(index(row), index(row), roles);
    }
    Q_EMIT appsChanged(package, roles);
}

void AppList::setFilter(const QString &filter)
{
    if (filter == m_filter)
        return;
    m_filter = filter;
    if (!searching())
        rebuild();
    Q_EMIT filterChanged();
}

QVariantList AppList::categories() const
{
    QHash<QString, int> counts;
    for (const StoreApp &app : m_apps) {
        for (const QString &id : app.categories)
            ++counts[id];
    }
    QVariantList list;
    for (const StoreCategory &category : AppCatalogue::categories()) {
        if (const int count = counts.value(category.id))
            list << QVariantMap{{u"id"_s, category.id}, {u"name"_s, category.name}, {u"count"_s, count}};
    }
    return list;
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
    const QList<int> rows = found();
    const qsizetype before = m_rows.size();
    const qsizetype both = std::min(before, rows.size());
    // The rows that are there show other apps, and the list keeps their items;
    // after a reset it would make every one on the screen again.
    if (before > both) {
        beginRemoveRows({}, int(both), int(before) - 1);
        m_rows.resize(both);
        endRemoveRows();
    }
    qsizetype first = 0;
    while (first < both && m_rows.at(first) == rows.at(first))
        ++first;
    qsizetype last = both;
    while (last > first && m_rows.at(last - 1) == rows.at(last - 1))
        --last;
    if (first < last) {
        std::copy(rows.cbegin() + first, rows.cbegin() + last, m_rows.begin() + first);
        Q_EMIT dataChanged(index(int(first)), index(int(last) - 1));
    }
    if (rows.size() > both) {
        beginInsertRows({}, int(both), int(rows.size()) - 1);
        m_rows = rows;
        endInsertRows();
    }
    if (rows.size() != before)
        Q_EMIT countChanged();
}

bool AppList::passes(const StoreApp &app) const
{
    const bool installed = m_installed.contains(app.package);
    return m_filter.isEmpty() || (m_filter == "installed"_L1 ? installed
                                  : m_filter == "updates"_L1 ? installed && m_updates.contains(app.package)
                                                             : app.categories.contains(m_filter));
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
        for (int i = 0; i < m_apps.size(); ++i) {
            if (passes(m_apps.at(i)))
                rows << i;
        }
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
    if (!app.iconName.isEmpty()) {
        auto known = m_themed.constFind(app.iconName);
        if (known == m_themed.constEnd())
            known = m_themed.insert(app.iconName, IconProvider::has(app.iconName));
        if (*known)
            return IconProvider::url(app.iconName);
    }
    return app.iconFile.isEmpty() ? QUrl() : FileIcons::url(app.iconFile);
}

QVariant AppList::data(const QModelIndex &index, int role) const
{
    if (!checkIndex(index, CheckIndexOption::IndexIsValid))
        return {};
    return valueAt(m_rows.at(index.row()), role);
}

QVariant AppList::value(const QString &id, int role) const
{
    const int at = indexOf(id);
    return at < 0 ? QVariant() : valueAt(at, role);
}

QString AppList::packageOf(const QString &id) const
{
    const int at = indexOf(id);
    return at < 0 ? QString() : m_apps.at(at).package;
}

QVariant AppList::valueAt(int place, int role) const
{
    const StoreApp &app = m_apps.at(place);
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
    case UpdateRole:
        return m_updates.contains(app.package) && m_installed.contains(app.package);
    case OpensRole:
        // Pi-Apps says what opens only once the app is there.
        return !app.desktopId.isEmpty() || !app.origin.isEmpty();
    case ActivityRole:
        return m_doing.value(app.package).activity;
    case ProgressRole:
        return m_doing.value(app.package).progress;
    case CancellableRole:
        return m_doing.value(app.package).cancellable;
    case OriginRole:
        return app.origin;
    default:
        return {};
    }
}

QHash<int, QByteArray> AppList::roleNames() const
{
    return {{AppIdRole, "appId"},         {NameRole, "name"},          {SummaryRole, "summary"},
            {IconRole, "icon"},           {InstalledRole, "installed"},
            {UpdateRole, "update"},       {OpensRole, "opens"},        {ActivityRole, "activity"},
            {ProgressRole, "progress"},   {CancellableRole, "cancellable"},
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
    const QList<StoreCategory> &all = AppCatalogue::categories();
    const auto category = std::find_if(all.cbegin(), all.cend(), [&app](const StoreCategory &one) {
        // What it is for says more than who made it.
        return one.id != "mfruit"_L1 && app.categories.contains(one.id);
    });
    return {{u"id"_s, app.id},
            {u"package"_s, app.package},
            {u"name"_s, app.name},
            {u"summary"_s, app.summary},
            {u"description"_s, app.origin.isEmpty() ? AppCatalogue::text(app.description) : app.description},
            {u"developer"_s, app.developer},
            {u"category"_s, category == all.cend() ? QString() : category->name},
            {u"desktopId"_s, app.desktopId},
            {u"icon"_s, icon(app)},
            {u"origin"_s, app.origin},
            {u"uses"_s, app.uses},
            {u"media"_s, app.media},
            {u"section"_s, app.section},
            {u"captions"_s, app.captions}};
}
