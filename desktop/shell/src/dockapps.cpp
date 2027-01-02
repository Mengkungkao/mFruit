#include "dockapps.h"
#include "apps.h"
#include "logging.h"
#include "appunits.h"
#include "pinned.h"
#include "windows.h"

#include <QJSEngine>
#include <QTimer>

#include <algorithm>

using namespace Qt::StringLiterals;

DockApps::DockApps(QObject *parent)
    : QAbstractListModel(parent)
    , m_units(new AppUnits(this))
{
    m_pinned = Pinned::instance()->apps();
    connect(Pinned::instance(), &Pinned::changed, this, [this] {
        m_pinned = Pinned::instance()->apps();
        Q_EMIT pinnedChanged();
        rebuild();
    });
    connect(m_units, &AppUnits::found, this, &DockApps::terminable);
    connect(m_units, &AppUnits::failed, this, [this](const QString &id, const QString &why) {
        const DesktopEntry *e = Apps::instance()->find(id);
        Q_EMIT terminateFailed(e ? e->name : id, why);
    });
    Windows *windows = Windows::instance();
    connect(windows, &QAbstractItemModel::rowsInserted, this, &DockApps::rebuild);
    connect(windows, &QAbstractItemModel::rowsRemoved, this, &DockApps::rebuild);
    connect(windows, &QAbstractItemModel::dataChanged, this, &DockApps::rebuild);
    connect(windows, &QAbstractItemModel::modelReset, this, &DockApps::rebuild);
    connect(Apps::instance(), &Apps::changed, this, &DockApps::rebuild);
    m_showRunning = m_choices.runningApps();
    connect(&m_choices, &DeskChoices::changed, this, [this] {
        if (m_choices.runningApps() == m_showRunning)
            return;
        m_showRunning = m_choices.runningApps();
        rebuild();
    });
    rebuild();
}

DockApps *DockApps::create(QQmlEngine *, QJSEngine *)
{
    static DockApps *dock = new DockApps(Windows::instance());
    QJSEngine::setObjectOwnership(dock, QJSEngine::CppOwnership);
    return dock;
}

void DockApps::rebuild()
{
    Apps *apps = Apps::instance();
    Windows *windows = Windows::instance();

    QList<Item> items;
    QHash<QString, qsizetype> byKey;
    for (const QString &id : std::as_const(m_pinned)) {
        const DesktopEntry *e = apps->find(id);
        if (!e || byKey.contains(id))
            continue;
        Item item;
        item.key = item.desktopId = id;
        item.name = e->name;
        item.icon = e->icon;
        item.pinned = true;
        byKey.insert(id, items.size());
        items.append(item);
    }
    for (int row = 0; row < windows->rowCount(); ++row) {
        const auto &w = windows->state(row);
        const QString id = apps->idForAppId(w.appId);
        const QString key = id.isEmpty() ? u"appid:"_s + w.appId : id;
        auto it = byKey.constFind(key);
        // One that is not kept in the dock, when those are not wanted.
        if (it == byKey.cend() && !m_showRunning)
            continue;
        if (it == byKey.cend()) {
            Item item;
            item.key = key;
            item.desktopId = id;
            if (const DesktopEntry *e = id.isEmpty() ? nullptr : apps->find(id)) {
                item.name = e->name;
                item.icon = e->icon;
            } else {
                item.name = w.appId.isEmpty() ? w.title : w.appId;
                item.icon = w.appId;
            }
            it = byKey.insert(key, items.size());
            items.append(item);
        }
        Item &item = items[*it];
        item.windows.append(row);
        item.active = item.active || w.activated;
    }
    for (qsizetype i = 0; i < items.size(); ++i)
        items[i].firstUnpinned = !items[i].pinned && (i == 0 || items[i - 1].pinned);

    // An app that was starting has a window now.
    for (Item &item : items) {
        if (!item.windows.isEmpty())
            m_launching.remove(item.key);
        item.launching = m_launching.contains(item.key);
    }

    // Say which rows went, moved, came and changed, so the dock keeps its
    // icons: they slide, and one that is being dragged stays.
    const qsizetype before = m_items.size();
    const auto find = [](const QList<Item> &list, const QString &key, qsizetype from) -> qsizetype {
        for (qsizetype i = from; i < list.size(); ++i)
            if (list.at(i).key == key)
                return i;
        return -1;
    };
    for (qsizetype i = m_items.size() - 1; i >= 0; --i) {
        if (find(items, m_items.at(i).key, 0) >= 0)
            continue;
        beginRemoveRows({}, int(i), int(i));
        m_items.removeAt(i);
        endRemoveRows();
    }
    for (qsizetype i = 0; i < items.size(); ++i) {
        const qsizetype at = find(m_items, items.at(i).key, i);
        if (at < 0) {
            beginInsertRows({}, int(i), int(i));
            m_items.insert(i, items.at(i));
            endInsertRows();
        } else if (at != i) {
            beginMoveRows({}, int(at), int(at), {}, int(i));
            m_items.move(at, i);
            endMoveRows();
        }
    }
    for (qsizetype i = 0; i < items.size(); ++i) {
        if (items.at(i) == m_items.at(i))
            continue;
        m_items[i] = items.at(i);
        Q_EMIT dataChanged(index(int(i)), index(int(i)));
    }
    if (m_items.size() != before)
        Q_EMIT countChanged();
    ++m_revision;
    Q_EMIT revisionChanged();

    if (lcDock().isDebugEnabled()) {
        QStringList list;
        for (const Item &item : std::as_const(m_items)) {
            QStringList flags;
            if (item.pinned)
                flags << u"pinned"_s;
            if (!item.windows.isEmpty())
                flags << u"running"_s << QString::number(item.windows.size()) + u" window(s)"_s;
            if (item.active)
                flags << u"active"_s;
            if (item.launching)
                flags << u"launching"_s;
            list << item.key + u" ["_s + flags.join(u' ') + u']';
        }
        qCDebug(lcDock).noquote() << "dock:" << list.join(u", "_s);
    }
}

int DockApps::rowCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : int(m_items.size());
}

QVariant DockApps::data(const QModelIndex &index, int role) const
{
    if (!checkIndex(index, CheckIndexOption::IndexIsValid | CheckIndexOption::ParentIsInvalid))
        return {};
    const Item &item = m_items.at(index.row());
    switch (role) {
    case KeyRole: return item.key;
    case DesktopIdRole: return item.desktopId;
    case Qt::DisplayRole:
    case NameRole: return item.name;
    case IconRole: return item.icon;
    case PinnedRole: return item.pinned;
    case RunningRole: return !item.windows.isEmpty();
    case WindowCountRole: return int(item.windows.size());
    case ActiveRole: return item.active;
    case LaunchingRole: return item.launching;
    case FirstUnpinnedRole: return item.firstUnpinned;
    default: return {};
    }
}

QHash<int, QByteArray> DockApps::roleNames() const
{
    return {
        {KeyRole, "key"},
        {DesktopIdRole, "desktopId"},
        {NameRole, "name"},
        {IconRole, "iconName"},
        {PinnedRole, "pinned"},
        {RunningRole, "running"},
        {WindowCountRole, "windowCount"},
        {ActiveRole, "active"},
        {LaunchingRole, "launching"},
        {FirstUnpinnedRole, "firstUnpinned"},
    };
}

void DockApps::activate(int row)
{
    if (row < 0 || row >= m_items.size())
        return;
    const Item &item = m_items.at(row);
    Windows *windows = Windows::instance();
    if (item.windows.isEmpty()) {
        if (item.desktopId.isEmpty() || item.launching)
            return;
        if (!Apps::instance()->launch(item.desktopId))
            return;
        const QString key = item.key;
        m_launching.insert(key);
        rebuild();
        QTimer::singleShot(10000, this, [this, key] {
            if (m_launching.remove(key))
                rebuild();
        });
        return;
    }
    // Which of its windows has focus: then the next one, else the newest.
    qsizetype focused = -1;
    for (qsizetype i = 0; i < item.windows.size(); ++i)
        if (windows->state(item.windows.at(i)).activated)
            focused = i;
    const int target = focused < 0 ? item.windows.last() : item.windows.at((focused + 1) % item.windows.size());
    windows->activate(target);
}

int DockApps::rowOf(const QString &key) const
{
    for (qsizetype i = 0; i < m_items.size(); ++i)
        if (m_items.at(i).key == key)
            return int(i);
    return -1;
}

QVariantMap DockApps::describe(const QString &key) const
{
    QString name, desktopId;
    bool pinned = false;
    QVariantList windows;
    if (const int row = rowOf(key); row >= 0) {
        const Item &item = m_items.at(row);
        name = item.name;
        desktopId = item.desktopId;
        pinned = item.pinned;
        for (const int w : item.windows) {
            const auto &s = Windows::instance()->state(w);
            windows << QVariantMap{
                {u"id"_s, Windows::instance()->idOf(w)}, {u"title"_s, s.title},         {u"active"_s, s.activated},
                {u"minimized"_s, s.minimized},           {u"maximized"_s, s.maximized},
            };
        }
    } else if (const DesktopEntry *e = Apps::instance()->find(key)) {
        // On the home screen only.
        name = e->name;
        desktopId = e->id;
    } else {
        return {};
    }
    return {
        {u"key"_s, key},       {u"name"_s, name},       {u"desktopId"_s, desktopId},
        {u"pinned"_s, pinned}, {u"windows"_s, windows},
    };
}

void DockApps::open(const QString &key)
{
    if (const int row = rowOf(key); row >= 0)
        activate(row);
    else
        Apps::instance()->launch(key);
}

void DockApps::pin(const QString &desktopId)
{
    if (Apps::instance()->find(desktopId))
        Pinned::instance()->add(desktopId);
}

void DockApps::unpin(const QString &desktopId)
{
    Pinned::instance()->remove(desktopId);
}

bool DockApps::place(const QString &desktopId, int position)
{
    if (position < 0 || !Apps::instance()->find(desktopId))
        return false;
    QStringList others;
    for (const Item &item : std::as_const(m_items))
        if (item.pinned && item.key != desktopId)
            others << item.key;
    Pinned::instance()->put(desktopId, others.value(position));
    return true;
}

void DockApps::minimize(const QString &key)
{
    for (const int id : windowIds(key))
        Windows::instance()->minimizeWindow(id);
}

void DockApps::setFullScreen(const QString &key, bool full)
{
    // The one used last.
    Windows *windows = Windows::instance();
    const int row = rowOf(key);
    if (row < 0 || m_items.at(row).windows.isEmpty())
        return;
    const QList<int> &rows = m_items.at(row).windows;
    const int id = windows->idOf(*std::max_element(rows.cbegin(), rows.cend(), [windows](int a, int b) {
        return windows->recentOf(a) < windows->recentOf(b);
    }));
    windows->setFullScreen(id, full);
    windows->activateWindow(id);
}

void DockApps::quit(const QString &key)
{
    for (const int id : windowIds(key))
        Windows::instance()->closeWindow(id);
}

void DockApps::askTerminable(const QString &desktopId)
{
    if (!desktopId.isEmpty())
        m_units->find(desktopId);
}

void DockApps::terminate(const QString &desktopId)
{
    m_units->end(desktopId);
}

QList<int> DockApps::windowIds(const QString &key) const
{
    QList<int> ids;
    if (const int row = rowOf(key); row >= 0)
        for (const int w : m_items.at(row).windows)
            ids << Windows::instance()->idOf(w);
    return ids;
}
