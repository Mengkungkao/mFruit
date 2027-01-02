#include "homelayout.h"
#include "apps.h"
#include "logging.h"
#include "pinned.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJSEngine>
#include <QJsonDocument>
#include <QSaveFile>
#include <QSet>
#include <QStandardPaths>

using namespace Qt::StringLiterals;

namespace {

const QString appPrefix = u"app:"_s;

// The freedesktop.org main categories, and what a folder of such apps is
// called.
struct MainCategory
{
    const char *category;
    const char *name;
};
constexpr MainCategory mainCategories[] = {
    {"AudioVideo", QT_TRANSLATE_NOOP("HomeLayout", "Sound & Video")},
    {"Audio", QT_TRANSLATE_NOOP("HomeLayout", "Sound & Video")},
    {"Video", QT_TRANSLATE_NOOP("HomeLayout", "Sound & Video")},
    {"Development", QT_TRANSLATE_NOOP("HomeLayout", "Programming")},
    {"Education", QT_TRANSLATE_NOOP("HomeLayout", "Education")},
    {"Game", QT_TRANSLATE_NOOP("HomeLayout", "Games")},
    {"Graphics", QT_TRANSLATE_NOOP("HomeLayout", "Graphics")},
    {"Network", QT_TRANSLATE_NOOP("HomeLayout", "Internet")},
    {"Office", QT_TRANSLATE_NOOP("HomeLayout", "Office")},
    {"Science", QT_TRANSLATE_NOOP("HomeLayout", "Science")},
    {"Settings", QT_TRANSLATE_NOOP("HomeLayout", "Settings")},
    {"System", QT_TRANSLATE_NOOP("HomeLayout", "System")},
    {"Utility", QT_TRANSLATE_NOOP("HomeLayout", "Utilities")},
};

const MainCategory *mainCategory(const QString &category)
{
    for (const MainCategory &m : mainCategories)
        if (category == QLatin1StringView(m.category))
            return &m;
    return nullptr;
}

QJsonObject readJson(const QString &path)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        qCWarning(lcHome) << "cannot read" << path << "-" << file.errorString();
        return {};
    }
    QJsonParseError error;
    const QJsonDocument doc = QJsonDocument::fromJson(file.readAll(), &error);
    if (!doc.isObject()) {
        qCWarning(lcHome) << path << "is not a JSON object:" << error.errorString();
        return {};
    }
    return doc.object();
}

QStringList categoriesOf(const QString &desktopId)
{
    const DesktopEntry *e = Apps::instance()->find(desktopId);
    return e ? e->categories : QStringList();
}

} // namespace

HomeLayout::HomeLayout(QObject *parent)
    : QAbstractListModel(parent)
{
    connect(Apps::instance(), &Apps::changed, this, &HomeLayout::refresh);
    // An app added to the dock leaves the home screen, and comes back to its
    // place, or after the others, when it is taken out.
    connect(Pinned::instance(), &Pinned::changed, this, [this] {
        m_pinned = Pinned::instance()->apps();
        refresh();
    });
    reload();
}

HomeLayout *HomeLayout::instance()
{
    static HomeLayout *layout = new HomeLayout(QCoreApplication::instance());
    return layout;
}

HomeLayout *HomeLayout::create(QQmlEngine *, QJSEngine *)
{
    HomeLayout *layout = instance();
    QJSEngine::setObjectOwnership(layout, QJSEngine::CppOwnership);
    return layout;
}

QString HomeLayout::savedPath()
{
    return QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation) + u"/mfruitos/home.json"_s;
}

QString HomeLayout::folderName(const QStringList &categories, const QStringList &others)
{
    // What both have in common, then what the first is, then nothing.
    for (const QString &c : categories)
        if (const MainCategory *m = mainCategory(c); m && others.contains(c))
            return QCoreApplication::translate("HomeLayout", m->name);
    for (const QString &c : categories)
        if (const MainCategory *m = mainCategory(c))
            return QCoreApplication::translate("HomeLayout", m->name);
    return QCoreApplication::translate("HomeLayout", "Folder");
}

void HomeLayout::reload()
{
    m_pinned = Pinned::instance()->apps();
    m_rules = {};
    m_defaultPages = {};
    m_items.clear();
    m_pages.clear();
    m_nextFolder = 1;
    m_changing = false;

    // The default layout: the first home.json in $XDG_CONFIG_DIRS.
    const QString saved = savedPath();
    const QStringList found = QStandardPaths::locateAll(QStandardPaths::GenericConfigLocation, u"mfruitos/home.json"_s);
    for (const QString &path : found) {
        if (path == saved)
            continue;
        const QJsonObject defaults = readJson(path);
        m_rules = defaults.value(u"folders"_s).toArray();
        m_defaultPages = defaults.value(u"pages"_s).toArray();
        break;
    }

    // The person's own.
    bool customised = false;
    if (QFileInfo::exists(saved)) {
        const QJsonObject own = readJson(saved);
        if (own.value(u"pages"_s).isArray()) {
            readPages(own.value(u"pages"_s).toArray());
            customised = true;
            qCDebug(lcHome) << "home: read" << saved;
        } else {
            // Left as it is until the person changes the layout.
            qCWarning(lcHome) << saved << "has no pages: the default layout is used";
        }
    }
    setCustomised(customised);
    refresh();
}

void HomeLayout::readPages(const QJsonArray &pages)
{
    QSet<QString> placed;
    for (const auto &item : std::as_const(m_items)) {
        if (item.folder)
            placed.unite(QSet<QString>(item.apps.cbegin(), item.apps.cend()));
        else
            placed.insert(item.desktopId);
    }
    for (const QJsonValue &page : pages) {
        QStringList keys;
        for (const QJsonValue &value : page.toArray()) {
            if (value.isString()) {
                const QString id = value.toString();
                if (id.isEmpty() || placed.contains(id))
                    continue;
                placed.insert(id);
                Item item;
                item.key = appPrefix + id;
                item.desktopId = id;
                m_items.insert(item.key, item);
                keys << item.key;
            } else if (value.isObject()) {
                const QJsonObject folder = value.toObject();
                Item item;
                item.folder = true;
                item.key = newFolderKey();
                item.name = folder.value(u"folder"_s).toString().trimmed();
                if (item.name.isEmpty())
                    item.name = QCoreApplication::translate("HomeLayout", "Folder");
                for (const QJsonValue &app : folder.value(u"apps"_s).toArray()) {
                    const QString id = app.toString();
                    if (id.isEmpty() || placed.contains(id))
                        continue;
                    placed.insert(id);
                    item.apps << id;
                }
                if (item.apps.isEmpty())
                    continue;
                m_items.insert(item.key, item);
                keys << item.key;
            }
        }
        if (!keys.isEmpty())
            m_pages << keys;
    }
}

void HomeLayout::buildDefault()
{
    m_items.clear();
    m_pages.clear();
    m_nextFolder = 1;
    readPages(m_defaultPages);

    QSet<QString> placed;
    for (const auto &item : std::as_const(m_items)) {
        if (item.folder)
            placed.unite(QSet<QString>(item.apps.cbegin(), item.apps.cend()));
        else
            placed.insert(item.desktopId);
    }
    // The other apps by name, then the folders of the rules, which gather
    // the apps of their categories: an app goes in the first that has one
    // of its categories.
    QList<Item> folders;
    QList<QStringList> gathers;
    for (const QJsonValue &value : std::as_const(m_rules)) {
        const QJsonObject rule = value.toObject();
        Item folder;
        folder.folder = true;
        folder.name = rule.value(u"name"_s).toString().trimmed();
        QStringList categories;
        for (const QJsonValue &c : rule.value(u"categories"_s).toArray())
            categories << c.toString();
        if (folder.name.isEmpty() || categories.isEmpty())
            continue;
        folders << folder;
        gathers << categories;
    }
    QStringList loose;
    for (const DesktopEntry *e : Apps::instance()->shown()) {
        if (placed.contains(e->id) || m_pinned.contains(e->id))
            continue;
        qsizetype into = -1;
        for (qsizetype i = 0; i < folders.size() && into < 0; ++i)
            for (const QString &c : std::as_const(gathers.at(i)))
                if (e->categories.contains(c)) {
                    into = i;
                    break;
                }
        if (into >= 0)
            folders[into].apps << e->id;
        else
            loose << e->id;
    }
    for (const QString &id : std::as_const(loose)) {
        Item item;
        item.key = appPrefix + id;
        item.desktopId = id;
        m_items.insert(item.key, item);
        append(item.key);
    }
    for (Item &folder : folders) {
        if (folder.apps.isEmpty())
            continue;
        folder.key = newFolderKey();
        m_items.insert(folder.key, folder);
        append(folder.key);
    }
}

void HomeLayout::placeNewApps()
{
    QSet<QString> placed;
    for (const auto &item : std::as_const(m_items)) {
        if (item.folder)
            placed.unite(QSet<QString>(item.apps.cbegin(), item.apps.cend()));
        else
            placed.insert(item.desktopId);
    }
    for (const DesktopEntry *e : Apps::instance()->shown()) {
        if (placed.contains(e->id) || m_pinned.contains(e->id))
            continue;
        Item item;
        item.key = appPrefix + e->id;
        item.desktopId = e->id;
        m_items.insert(item.key, item);
        append(item.key);
        qCDebug(lcHome) << "home: new app" << e->id;
    }
}

void HomeLayout::append(const QString &key)
{
    if (m_pages.isEmpty() || shownCount(m_pages.last()) >= m_capacity)
        m_pages.append(QStringList());
    m_pages.last().append(key);
}

QString HomeLayout::newFolderKey()
{
    QString key;
    do {
        key = u"folder:"_s + QString::number(m_nextFolder++);
    } while (m_items.contains(key));
    return key;
}

bool HomeLayout::appShows(const QString &desktopId) const
{
    const DesktopEntry *e = Apps::instance()->find(desktopId);
    return e && !e->noDisplay && !m_pinned.contains(desktopId);
}

QStringList HomeLayout::shownApps(const Item &folder) const
{
    QStringList ids;
    for (const QString &id : folder.apps)
        if (appShows(id))
            ids << id;
    return ids;
}

bool HomeLayout::shows(const QString &key) const
{
    const auto it = m_items.constFind(key);
    if (it == m_items.cend())
        return false;
    if (it->folder)
        return !shownApps(*it).isEmpty();
    return appShows(it->desktopId);
}

int HomeLayout::shownCount(const QStringList &page) const
{
    int n = 0;
    for (const QString &key : page)
        n += shows(key) ? 1 : 0;
    return n;
}

void HomeLayout::refresh()
{
    if (m_customised)
        placeNewApps();
    else
        buildDefault();
    if (!m_changing)
        dropEmptyPages();
    overflow(0);
    publish();
}

void HomeLayout::dropEmptyPages()
{
    // A page with nothing that shows goes; what it keeps of apps that are
    // not installed moves to the page before (or after, for the first).
    for (qsizetype p = m_pages.size() - 1; p >= 0; --p) {
        if (shownCount(m_pages.at(p)) > 0)
            continue;
        const QStringList kept = m_pages.takeAt(p);
        if (kept.isEmpty())
            continue;
        if (p > 0)
            m_pages[p - 1] << kept;
        else if (!m_pages.isEmpty())
            m_pages[0] = kept + m_pages.at(0);
        else
            m_pages << kept;
    }
}

void HomeLayout::overflow(int from)
{
    for (qsizetype p = std::max(0, from); p < m_pages.size(); ++p) {
        while (shownCount(m_pages.at(p)) > m_capacity) {
            QStringList &page = m_pages[p];
            qsizetype last = page.size() - 1;
            while (last >= 0 && !shows(page.at(last)))
                --last;
            const QStringList moved = page.mid(last);
            page.resize(last);
            if (p + 1 == m_pages.size())
                m_pages.append(QStringList());
            m_pages[p + 1] = moved + m_pages.at(p + 1);
        }
    }
}

void HomeLayout::publish()
{
    Apps *apps = Apps::instance();
    QHash<QString, Shown> shown;
    QStringList order;
    for (qsizetype p = 0; p < m_pages.size(); ++p) {
        int slot = 0;
        for (const QString &key : m_pages.at(p)) {
            if (!shows(key))
                continue;
            const Item &item = m_items[key];
            Shown s;
            s.page = int(p);
            s.slot = slot++;
            if (item.folder) {
                s.name = item.name;
                for (const QString &id : shownApps(item)) {
                    const DesktopEntry *e = apps->find(id);
                    s.apps << QVariantMap{{u"desktopId"_s, id}, {u"name"_s, e->name}, {u"iconName"_s, e->icon}};
                }
            } else {
                const DesktopEntry *e = apps->find(item.desktopId);
                s.name = e->name;
                s.icon = e->icon;
            }
            shown.insert(key, s);
            order << key;
        }
    }

    bool changed = false;
    // Rows that go, from the end.
    for (qsizetype row = m_rows.size() - 1; row >= 0; --row) {
        if (shown.contains(m_rows.at(row)))
            continue;
        beginRemoveRows({}, int(row), int(row));
        m_shown.remove(m_rows.takeAt(row));
        endRemoveRows();
        changed = true;
    }
    // Rows that stay, and changed.
    for (qsizetype row = 0; row < m_rows.size(); ++row) {
        const QString &key = m_rows.at(row);
        if (m_shown.value(key) == shown.value(key))
            continue;
        m_shown.insert(key, shown.value(key));
        Q_EMIT dataChanged(index(int(row)), index(int(row)));
        changed = true;
    }
    // Rows that come, in the order of the pages.
    QStringList added;
    for (const QString &key : std::as_const(order))
        if (!m_shown.contains(key))
            added << key;
    if (!added.isEmpty()) {
        beginInsertRows({}, int(m_rows.size()), int(m_rows.size() + added.size() - 1));
        for (const QString &key : std::as_const(added)) {
            m_rows << key;
            m_shown.insert(key, shown.value(key));
        }
        endInsertRows();
        Q_EMIT countChanged();
        changed = true;
    } else if (changed) {
        Q_EMIT countChanged();
    }
    if (pageCount() != m_publishedPages) {
        m_publishedPages = pageCount();
        Q_EMIT pageCountChanged();
    }
    if (changed)
        qCDebug(lcHome).noquote() << "home:" << describe();
}

int HomeLayout::rowCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : int(m_rows.size());
}

QVariant HomeLayout::data(const QModelIndex &index, int role) const
{
    if (!checkIndex(index, CheckIndexOption::IndexIsValid | CheckIndexOption::ParentIsInvalid))
        return {};
    const QString &key = m_rows.at(index.row());
    const Item item = m_items.value(key);
    const Shown s = m_shown.value(key);
    switch (role) {
    case KeyRole: return key;
    case FolderRole: return item.folder;
    case DesktopIdRole: return item.desktopId;
    case Qt::DisplayRole:
    case NameRole: return s.name;
    case IconRole: return s.icon;
    case PageRole: return s.page;
    case SlotRole: return s.slot;
    case AppsRole: return s.apps;
    default: return {};
    }
}

QHash<int, QByteArray> HomeLayout::roleNames() const
{
    return {
        {KeyRole, "key"},
        {FolderRole, "folder"},
        {DesktopIdRole, "desktopId"},
        {NameRole, "name"},
        {IconRole, "iconName"},
        {PageRole, "page"},
        {SlotRole, "slot"},
        {AppsRole, "apps"},
    };
}

void HomeLayout::fit(QObject *home, int capacity)
{
    if (!m_homes.contains(home)) {
        connect(home, &QObject::destroyed, this, [this, home] {
            m_homes.remove(home);
            fitAll();
        });
    }
    m_homes[home] = capacity;
    fitAll();
}

void HomeLayout::fitAll()
{
    int least = 0;
    for (const int its : std::as_const(m_homes)) {
        if (its > 0 && (least == 0 || its < least))
            least = its;
    }
    if (least > 0)
        setCapacity(least);
}

void HomeLayout::setCapacity(int capacity)
{
    capacity = std::max(1, capacity);
    if (capacity == m_capacity)
        return;
    m_capacity = capacity;
    Q_EMIT capacityChanged();
    // The person's pages afresh: what a smaller screen moved to the next page
    // is back where they put it once there is room again.
    if (m_customised && !m_changing && QFileInfo::exists(savedPath()))
        reload();
    else
        refresh();
}

void HomeLayout::setCustomised(bool customised)
{
    if (customised == m_customised)
        return;
    m_customised = customised;
    Q_EMIT customisedChanged();
}

int HomeLayout::itemCount(int page) const
{
    if (page < 0 || page >= m_pages.size())
        return 0;
    return shownCount(m_pages.at(page));
}

QString HomeLayout::keyAt(int page, int slot) const
{
    if (page < 0 || page >= m_pages.size() || slot < 0)
        return {};
    int n = 0;
    for (const QString &key : m_pages.at(page)) {
        if (!shows(key))
            continue;
        if (n++ == slot)
            return key;
    }
    return {};
}

bool HomeLayout::isFolder(const QString &key) const
{
    const auto it = m_items.constFind(key);
    return it != m_items.cend() && it->folder;
}

int HomeLayout::pageOf(const QString &key) const
{
    return locate(key).first;
}

std::pair<int, int> HomeLayout::locate(const QString &key) const
{
    for (qsizetype p = 0; p < m_pages.size(); ++p)
        if (const qsizetype i = m_pages.at(p).indexOf(key); i >= 0)
            return {int(p), int(i)};
    return {-1, -1};
}

void HomeLayout::insert(int page, const QString &key, int slot)
{
    page = std::clamp(page, 0, int(m_pages.size()));
    if (page == m_pages.size())
        m_pages.append(QStringList());
    QStringList &keys = m_pages[page];
    // Before the item now in that slot, or at the end.
    int n = 0;
    for (qsizetype i = 0; i < keys.size() && slot >= 0; ++i) {
        if (!shows(keys.at(i)))
            continue;
        if (n++ == slot) {
            keys.insert(i, key);
            overflow(page);
            return;
        }
    }
    keys.append(key);
    overflow(page);
}

void HomeLayout::beginChange()
{
    m_changing = true;
    setCustomised(true);
}

void HomeLayout::move(const QString &key, int page, int slot)
{
    if (!m_shown.contains(key))
        return;
    beginChange();
    const auto [p, i] = locate(key);
    m_pages[p].removeAt(i);
    insert(page, key, slot);
    publish();
}

QString HomeLayout::makeFolder(const QString &key, const QString &ontoKey)
{
    if (key == ontoKey || !m_shown.contains(key) || !m_shown.contains(ontoKey) || isFolder(key) || isFolder(ontoKey))
        return {};
    beginChange();
    const Item onto = m_items.take(ontoKey);
    const Item dropped = m_items.take(key);
    Item folder;
    folder.folder = true;
    folder.key = newFolderKey();
    folder.apps = {onto.desktopId, dropped.desktopId};
    folder.name = folderName(categoriesOf(onto.desktopId), categoriesOf(dropped.desktopId));
    m_items.insert(folder.key, folder);
    const auto [p, i] = locate(ontoKey);
    m_pages[p][i] = folder.key;
    const auto [q, j] = locate(key);
    m_pages[q].removeAt(j);
    publish();
    qCDebug(lcHome).noquote() << "home: made folder" << folder.name;
    return folder.key;
}

bool HomeLayout::addToFolder(const QString &key, const QString &folderKey)
{
    if (!m_shown.contains(key) || isFolder(key) || !isFolder(folderKey))
        return false;
    beginChange();
    const QString id = m_items.take(key).desktopId;
    m_items[folderKey].apps << id;
    const auto [p, i] = locate(key);
    m_pages[p].removeAt(i);
    publish();
    return true;
}

void HomeLayout::moveInFolder(const QString &folderKey, int from, int to)
{
    if (!isFolder(folderKey))
        return;
    Item &folder = m_items[folderKey];
    QStringList ids = shownApps(folder);
    if (from < 0 || from >= ids.size() || to < 0 || to >= ids.size() || from == to)
        return;
    beginChange();
    ids.move(from, to);
    // The apps that do not show keep their places at the end.
    for (const QString &id : std::as_const(folder.apps))
        if (!ids.contains(id))
            ids << id;
    folder.apps = ids;
    publish();
}

QString HomeLayout::takeOutOfFolder(const QString &folderKey, const QString &desktopId, int page, int slot)
{
    if (!isFolder(folderKey) || !m_items[folderKey].apps.contains(desktopId) || !appShows(desktopId))
        return {};
    beginChange();
    Item &folder = m_items[folderKey];
    folder.apps.removeAll(desktopId);
    if (folder.apps.isEmpty()) {
        const auto [p, i] = locate(folderKey);
        m_pages[p].removeAt(i);
        m_items.remove(folderKey);
    }
    Item app;
    app.key = appPrefix + desktopId;
    app.desktopId = desktopId;
    m_items.insert(app.key, app);
    insert(page, app.key, slot);
    publish();
    return app.key;
}

QString HomeLayout::takeFromDock(const QString &desktopId, int page, int slot)
{
    const DesktopEntry *e = Apps::instance()->find(desktopId);
    if (!e || e->noDisplay)
        return {};
    beginChange();
    // It comes back to where it was, or after the others; then it moves.
    Pinned::instance()->remove(desktopId);
    for (const Item &item : std::as_const(m_items)) {
        if (item.folder && item.apps.contains(desktopId)) {
            const QString folder = item.key;
            return takeOutOfFolder(folder, desktopId, page, slot);
        }
    }
    move(appPrefix + desktopId, page, slot);
    return appPrefix + desktopId;
}

void HomeLayout::renameFolder(const QString &folderKey, const QString &name)
{
    const QString trimmed = name.simplified();
    if (!isFolder(folderKey) || trimmed.isEmpty() || m_items[folderKey].name == trimmed)
        return;
    beginChange();
    m_items[folderKey].name = trimmed;
    publish();
}

void HomeLayout::commit()
{
    m_changing = false;
    dropEmptyPages();
    publish();
    if (m_customised)
        save();
}

void HomeLayout::reset()
{
    if (QFile::exists(savedPath()) && !QFile::remove(savedPath()))
        qCWarning(lcHome) << "cannot remove" << savedPath();
    reload();
}

QJsonObject HomeLayout::toJson() const
{
    QJsonArray pages;
    for (const QStringList &keys : m_pages) {
        QJsonArray page;
        for (const QString &key : keys) {
            const Item &item = m_items[key];
            if (item.folder)
                page.append(QJsonObject{{u"folder"_s, item.name}, {u"apps"_s, QJsonArray::fromStringList(item.apps)}});
            else
                page.append(item.desktopId);
        }
        pages.append(page);
    }
    return {{u"version"_s, 1}, {u"pages"_s, pages}};
}

void HomeLayout::save()
{
    const QString path = savedPath();
    QDir().mkpath(QFileInfo(path).absolutePath());
    // Written in full to a new file, flushed to the card, then put in place:
    // a Raspberry Pi switched off meanwhile keeps the old layout or the new,
    // never half of one.
    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly)) {
        qCWarning(lcHome) << "cannot save the home screen in" << path << "-" << file.errorString();
        return;
    }
    file.write(QJsonDocument(toJson()).toJson(QJsonDocument::Indented));
    if (!file.commit()) {
        qCWarning(lcHome) << "cannot save the home screen in" << path << "-" << file.errorString();
        return;
    }
    qCDebug(lcHome) << "home: saved" << path;
}

QString HomeLayout::describe() const
{
    QStringList pages;
    for (qsizetype p = 0; p < m_pages.size(); ++p) {
        QStringList names;
        for (const QString &key : m_pages.at(p)) {
            const auto it = m_shown.constFind(key);
            if (it == m_shown.cend())
                continue;
            if (m_items.value(key).folder) {
                QStringList apps;
                for (const QVariant &app : it->apps)
                    apps << app.toMap().value(u"name"_s).toString();
                names << it->name + u'{' + apps.join(u", "_s) + u'}';
            } else {
                names << it->name;
            }
        }
        pages << u'[' + names.join(u", "_s) + u']';
    }
    return pages.isEmpty() ? u"[]"_s : pages.join(u' ');
}
